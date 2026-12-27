// 首选项（【方案】§4.5/§4.6、【分配】§3.11/§3.13；ISO 库与下载页 2026-12-27 重设计）：
// 分类：常规（语言三档 / 主题模式 / 危险操作确认 / 启动行为 / 自动续装）/
// 显示（显示后端与外部程序 / 自动打开显示）/
// ISO 库与下载（扫描目录列表 / 起始位置 / 下载目录与预取加速；路径全部经 deepin 文件管理器选择，修改即时生效）/
// 存储（默认存储池）/ 关于（版本/许可/主页）。
// 语言切换即时生效：I18n.setLanguage → AppConfig 存 ui/language → retranslate。
// 其余设置经 Settings（SettingsController）读写 AppConfig/DConfig；每个子页独立 ScrollView。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

D.DialogWindow {
    id: root
    objectName: "preferencesDialog"
    visible: false
    title: qsTr("首选项")
    width: Math.min(780, Math.max(560, Screen.width - 48))
    height: Math.min(600, Math.max(420, Screen.height - 48))
    minimumWidth: 560
    minimumHeight: 420
    modality: Qt.ApplicationModal

    property string category: "general"
    property bool viewerInstallAvailable: (typeof ViewerInstall !== "undefined" && ViewerInstall) ? true : false
    property bool viewerMissing: (Settings && Settings.consoleBackend === "external")
                                 && viewerInstallAvailable && !ViewerInstall.installed
    property string viewerStatusKey: viewerInstallAvailable ? ViewerInstall.statusKey : ""
    property string viewerStatusDetail: viewerInstallAvailable ? ViewerInstall.statusDetail : ""
    // ISO 库与下载：等待 deepin 文件管理器返回的目录用途（addScan / replaceScan / startDir / downloadDir）
    property string pendingDirPick: ""
    property int pendingReplaceIndex: -1
    readonly property var effectiveScanDirs: (typeof Settings !== "undefined" && Settings) ? Settings.isoScanDirs : []
    readonly property var scanStatusList: (typeof IsoCtl !== "undefined" && IsoCtl && IsoCtl.scanDirStatus) ? IsoCtl.scanDirStatus : []
    readonly property var quickScanDirs: (typeof Settings !== "undefined" && Settings) ? Settings.isoQuickDirs : []
    readonly property string scanSummaryText: {
        // 显式读取响应式属性，保证目录/镜像数变化时摘要同步刷新。
        var list = root.effectiveScanDirs || []
        var _statusCount = root.scanStatusList ? root.scanStatusList.length : 0
        var available = 0
        var missing = 0
        for (var i = 0; i < list.length; ++i) {
            var st = root.scanStatusFor(list[i])
            if (!st)
                continue
            if (st.exists)
                available++
            else
                missing++
        }
        var isoCount = (typeof IsoCtl !== "undefined" && IsoCtl) ? IsoCtl.entryCount : 0
        if (missing > 0)
            return qsTr("%1 个可用 · %2 个不存在 · %3 个 ISO").arg(available).arg(missing).arg(isoCount)
        return qsTr("%1 个目录 · %2 个 ISO").arg(list.length).arg(isoCount)
    }

    function open(section) {
        category = section || "general";
        refreshViewerInstall();
        visible = true;
    }
    function refreshViewerInstall() {
        if (root.viewerInstallAvailable)
            ViewerInstall.check(Settings ? Settings.viewerProgram : "");
    }
    function viewerStatusText() {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        switch (root.viewerStatusKey) {
        case "missing":     return qsTr("未检测到 virt-viewer，请安装后再使用外部显示后端。");
        case "installed":   return qsTr("virt-viewer 已安装，可直接选择外部显示后端。");
        case "resolving":   return qsTr("正在解析 virt-viewer 安装包…");
        case "installing":  return qsTr("正在安装 virt-viewer…");
        case "apt":         return qsTr("正在通过系统包管理器安装 virt-viewer…");
        case "done":        return qsTr("virt-viewer 安装完成，可切换到外部显示后端。");
        case "cancelled":   return qsTr("已取消安装 virt-viewer。");
        case "busy":        return qsTr("包事务忙，请稍后重试。");
        case "unavailable": return qsTr("无法自动安装：PackageKit 与特权助手均不可用。");
        case "failed":      return qsTr("安装失败：%1").arg(root.viewerStatusDetail);
        default:            return "";
        }
    }
    function pageFor(key) {
        switch (key) {
        case "display": return displayPage
        case "iso":     return isoPage
        case "storage": return storagePage
        case "about":   return aboutPage
        default:        return generalPage
        }
    }

    /* ============================================================
       ISO 库与下载：路径选择辅助（全部经 deepin 文件管理器目录模式）
       ============================================================ */
    function showToast(message, kind) {
        if (!message)
            return
        prefToast.show(String(message), kind || "success")
    }
    function dirShort(path) {
        var s = String(path || "")
        if (s === "/home/Nano")
            return "主目录"
        return s.replace(/^\/home\/[^\/]+/, "~")
    }
    function scanStatusFor(path) {
        if (typeof IsoCtl === "undefined" || !IsoCtl || !IsoCtl.scanDirStatus)
            return null
        var list = IsoCtl.scanDirStatus
        for (var i = 0; i < list.length; ++i) {
            if (String(list[i].path || "") === String(path || ""))
                return list[i]
        }
        return null
    }
    function scanSuffix(path) {
        var st = root.scanStatusFor(path)
        if (!st)
            return ""
        return st.exists ? qsTr("（%1 个 ISO）").arg(st.isoCount) : qsTr("（目录不存在）")
    }
    function quickDirLabel(key) {
        if (key === "downloads")
            return qsTr("下载")
        if (key === "desktop")
            return qsTr("桌面")
        return String(key || "")
    }
    function startDirDisplay() {
        if (typeof Settings === "undefined" || !Settings)
            return ""
        return Settings.isoDirectory !== "" ? Settings.isoDirectory : qsTr("默认（主目录）")
    }
    function startDirConfigured() {
        return (typeof Settings !== "undefined" && Settings && Settings.isoDirectory !== "")
    }
    function downloadDirDisplay() {
        if (typeof Settings === "undefined" || !Settings)
            return ""
        return Settings.downloadDir !== "" ? Settings.downloadDir : qsTr("未设置（使用默认缓存目录）")
    }
    function downloadDirConfigured() {
        return (typeof Settings !== "undefined" && Settings && Settings.downloadDir !== "")
    }
    function pickDirectory(purpose, title, startPath, replaceIndex) {
        if (typeof ConfigCtl === "undefined" || !ConfigCtl) {
            root.showToast(qsTr("配置控制器不可用。"), "danger")
            return
        }
        root.pendingDirPick = purpose
        root.pendingReplaceIndex = (replaceIndex === undefined) ? -1 : replaceIndex
        ConfigCtl.browseDirectory(title, String(startPath || ""))
    }
    function applyScanDirs(list) {
        if (typeof Settings === "undefined" || !Settings)
            return false
        var ok = Settings.applyIsoScanDirs(list)
        if (!ok) {
            root.showToast(qsTr("保存失败：配置后端不可用或只读，设置未生效。"), "danger")
            return false
        }
        if (typeof IsoCtl !== "undefined" && IsoCtl)
            IsoCtl.refresh()
        return true
    }
    function handlePickedDirectory(path) {
        var purpose = root.pendingDirPick
        var replaceIndex = root.pendingReplaceIndex
        root.pendingDirPick = ""
        root.pendingReplaceIndex = -1
        if (purpose === "")
            return
        var target = String(path || "")
        if (target === "")
            return
        if (purpose === "startDir") {
            var okStart = Settings ? Settings.applyIsoDirectory(target) : false
            if (okStart)
                root.showToast(qsTr("已更新起始位置：%1（仅影响浏览起点，不入库）").arg(root.dirShort(target)))
            else
                root.showToast(qsTr("保存失败：配置后端不可用或只读，设置未生效。"), "danger")
            return
        }
        if (purpose === "downloadDir") {
            var okDl = Settings ? Settings.applyDownloadDir(target) : false
            if (okDl)
                root.showToast(qsTr("已更新下载目录：%1").arg(root.dirShort(target)))
            else
                root.showToast(qsTr("保存失败：配置后端不可用或只读，设置未生效。"), "danger")
            return
        }
        if (purpose !== "addScan" && purpose !== "replaceScan")
            return
        var current = (typeof Settings !== "undefined" && Settings) ? Settings.isoScanDirs : []
        var list = []
        for (var i = 0; i < current.length; ++i)
            list.push(String(current[i]))
        if (purpose === "addScan") {
            if (list.indexOf(target) >= 0) {
                root.showToast(qsTr("该目录已在扫描列表中。"), "warning")
                return
            }
            list.push(target)
            if (root.applyScanDirs(list))
                root.showToast(qsTr("已添加扫描目录：%1%2").arg(root.dirShort(target)).arg(root.scanSuffix(target)))
        } else {
            if (replaceIndex < 0 || replaceIndex >= list.length)
                return
            if (list[replaceIndex] === target)
                return
            if (list.indexOf(target) >= 0) {
                root.showToast(qsTr("该目录已在扫描列表中。"), "warning")
                return
            }
            list[replaceIndex] = target
            if (root.applyScanDirs(list))
                root.showToast(qsTr("已更换扫描目录：%1%2").arg(root.dirShort(target)).arg(root.scanSuffix(target)))
        }
    }
    function removeScanDirAt(index) {
        var current = (typeof Settings !== "undefined" && Settings) ? Settings.isoScanDirs : []
        if (index < 0 || index >= current.length)
            return
        var removed = String(current[index])
        var list = []
        for (var i = 0; i < current.length; ++i) {
            if (i !== index)
                list.push(String(current[i]))
        }
        if (root.applyScanDirs(list))
            root.showToast(qsTr("已移除扫描目录：%1").arg(root.dirShort(removed)))
    }
    function addQuickScanDir(item) {
        if (!item || item.added)
            return
        var target = String(item.path || "")
        if (target === "")
            return
        var current = (typeof Settings !== "undefined" && Settings) ? Settings.isoScanDirs : []
        var list = []
        for (var i = 0; i < current.length; ++i)
            list.push(String(current[i]))
        if (list.indexOf(target) >= 0)
            return
        list.push(target)
        if (root.applyScanDirs(list))
            root.showToast(qsTr("已添加扫描目录：%1%2").arg(root.dirShort(target)).arg(root.scanSuffix(target)))
    }
    function resetIsoStartDir() {
        var ok = Settings ? Settings.applyIsoDirectory("") : false
        if (ok)
            root.showToast(qsTr("起始位置已恢复默认（主目录）"))
        else
            root.showToast(qsTr("保存失败：配置后端不可用或只读，设置未生效。"), "danger")
    }
    function resetDownloadDir() {
        var ok = Settings ? Settings.applyDownloadDir("") : false
        if (ok)
            root.showToast(qsTr("下载目录已恢复默认缓存目录"))
        else
            root.showToast(qsTr("保存失败：配置后端不可用或只读，设置未生效。"), "danger")
    }
    function startDirForPicker() {
        if (typeof Settings === "undefined" || !Settings)
            return ""
        return Settings.isoDirectory !== "" ? Settings.isoDirectory : Settings.isoStartDir()
    }
    function downloadDirForPicker() {
        if (typeof Settings === "undefined" || !Settings)
            return ""
        return Settings.downloadDir !== "" ? Settings.downloadDir : ""
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // 左：类别列表（208px surface + 右边框，图标 + 标题 + 小字说明）
            Rectangle {
                Layout.preferredWidth: 208
                Layout.minimumWidth: 168
                Layout.maximumWidth: 208
                Layout.fillHeight: true
                color: Tokens.surface
                Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Tokens.border }
                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 8
                    clip: true
                    contentWidth: availableWidth
                    ColumnLayout {
                        width: parent.width
                        spacing: 2
                        Repeater {
                            model: root.navItems
                            delegate: NavItem {
                                objectName: "prefCat_" + modelData.key
                                Layout.fillWidth: true
                                text: modelData.label
                                subtitle: modelData.subtitle || ""
                                iconName: modelData.icon || "info"
                                checked: root.category === modelData.key
                                onClicked: root.category = modelData.key
                            }
                        }
                    }
                }
            }

            // 右：设置页内容（每页自带独立 ScrollView）
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: 22
                Layout.rightMargin: 22
                Layout.topMargin: 14
                Layout.bottomMargin: 10
                spacing: 8

                // 配置后端不可用时给出提示（与 1.4.1 设置页口径一致）。
                Banner {
                    objectName: "prefBackendWarning"
                    Layout.fillWidth: true
                    visible: (typeof Settings !== "undefined" && Settings) ? !Settings.available : false
                    kind: "warning"
                    message: qsTr("配置后端不可用，此处修改不会保存。")
                }

                Loader {
                    objectName: "prefPageLoader"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    sourceComponent: root.pageFor(root.category)
                }
            }
        }

        // 底部栏
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 48
            color: Tokens.chrome
            Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Tokens.border }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 15
                anchors.rightMargin: 15
                spacing: 8
                Text {
                    Layout.fillWidth: true
                    text: qsTr("设置修改会立即保存")
                    color: Tokens.textTertiary
                    font.pixelSize: Tokens.fontSmall
                }
                D.Button {
                    objectName: "prefClose"
                    text: qsTr("关闭")
                    // 阶段 4：关闭是次要操作，不再误设为主按钮高亮（页内「保存…」仍是主按钮）。
                    highlighted: false
                    height: Tokens.controlHeightSm
                    leftPadding: 16; rightPadding: 16
                    onClicked: root.visible = false
                }
            }
        }
    }

    // 数组字面量由绑定重建：显式读取 I18n.languageMode，retranslate() 后保证整组重求值。
    readonly property var navItems: {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        return [
            { key: "general", label: qsTr("常规"),       subtitle: qsTr("语言、主题、确认与启动"), icon: "info" },
            { key: "display", label: qsTr("显示"),       subtitle: qsTr("显示后端与外部程序"),   icon: "monitor" },
            { key: "iso",     label: qsTr("ISO 库与下载"), subtitle: qsTr("扫描目录、浏览起点与下载"), icon: "disc" },
            { key: "storage", label: qsTr("存储"),       subtitle: qsTr("默认存储池"),           icon: "disk" },
            { key: "about",   label: qsTr("关于"),       subtitle: qsTr("版本与许可证"),         icon: "info" }
        ];
    }
    readonly property var languageItems: {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        return [
            { key: "system", label: qsTr("跟随系统") },
            { key: "zh_CN",  label: qsTr("简体中文") },
            { key: "en_US",  label: qsTr("English") }
        ];
    }

    // ---- 子页组件（各自独立 ScrollView；挂在隐藏 Item 内，D.DialogWindow content 不接受非可视对象） ----
    Item {
        visible: false
        width: 0
        height: 0

    Component {
        id: generalPage
        ScrollView {
            id: pageGeneral
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                width: pageGeneral.availableWidth
                spacing: Tokens.spacing(3)
                PageHeader { title: qsTr("常规"); subtitle: "" }

                SectionTitle { text: qsTr("语言") }
                FieldRow {
                    label: qsTr("界面语言")
                    help: qsTr("切换后立即生效，无需重启应用。")
                    RowLayout {
                        Repeater {
                            model: root.languageItems
                            delegate: D.Button {
                                objectName: "lang_" + modelData.key
                                solid: true
                                text: modelData.label
                                checked: I18n ? I18n.languageMode === modelData.key : false
                                onClicked: if (I18n) I18n.setLanguage(modelData.key)
                            }
                        }
                    }
                }

                SectionTitle { text: qsTr("主题") }
                FieldRow {
                    label: qsTr("主题模式")
                    help: qsTr("默认跟随桌面亮/暗主题；也可强制使用亮色或暗色。")
                    RowLayout {
                        spacing: Tokens.spacing(2)
                        D.Button {
                            objectName: "prefThemeSystem"
                            solid: true
                            text: qsTr("跟随系统")
                            checked: Settings ? Settings.themeMode === "system" : true
                            onClicked: {
                                var ok = Settings ? Settings.applyThemeMode("system") : false
                                themeStatus.text = ok ? qsTr("主题模式已保存。")
                                                      : qsTr("保存失败：配置后端不可用或只读，设置未生效。")
                            }
                        }
                        D.Button {
                            objectName: "prefThemeLight"
                            solid: true
                            text: qsTr("亮色")
                            checked: Settings ? Settings.themeMode === "light" : false
                            onClicked: {
                                var ok = Settings ? Settings.applyThemeMode("light") : false
                                themeStatus.text = ok ? qsTr("主题模式已保存。")
                                                      : qsTr("保存失败：配置后端不可用或只读，设置未生效。")
                            }
                        }
                        D.Button {
                            objectName: "prefThemeDark"
                            solid: true
                            text: qsTr("暗色")
                            checked: Settings ? Settings.themeMode === "dark" : false
                            onClicked: {
                                var ok = Settings ? Settings.applyThemeMode("dark") : false
                                themeStatus.text = ok ? qsTr("主题模式已保存。")
                                                      : qsTr("保存失败：配置后端不可用或只读，设置未生效。")
                            }
                        }
                    }
                }
                Text {
                    id: themeStatus
                    objectName: "prefThemeStatus"
                    Layout.fillWidth: true
                    visible: text !== ""
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                }

                SectionTitle { text: qsTr("电源") }
                FieldRow {
                    label: qsTr("危险操作确认")
                    D.Switch {
                        objectName: "prefConfirmForceOff"
                        text: qsTr("强制关机、强制重启、放弃保存状态前需二次确认")
                        checked: Settings ? Settings.confirmForceOff : true
                        onCheckedChanged: if (Settings) Settings.confirmForceOff = checked
                    }
                }

                SectionTitle { text: qsTr("行为") }
                FieldRow {
                    label: qsTr("启动行为")
                    help: qsTr("恢复上次会话会重新打开上次的 VM 标签与工具标签（已不存在的 VM 自动跳过）。")
                    RowLayout {
                        spacing: Tokens.spacing(2)
                        D.Button {
                            objectName: "prefStartupHome"
                            solid: true
                            text: qsTr("总是显示主页")
                            checked: Settings ? Settings.startupBehavior === "home" : true
                            onClicked: {
                                var ok = Settings ? Settings.applyStartupBehavior("home") : false
                                startupStatus.text = ok ? qsTr("启动行为已保存。")
                                                        : qsTr("保存失败：配置后端不可用或只读，设置未生效。")
                            }
                        }
                        D.Button {
                            objectName: "prefStartupRestore"
                            solid: true
                            text: qsTr("恢复上次会话")
                            checked: Settings ? Settings.startupBehavior === "restore" : false
                            onClicked: {
                                var ok = Settings ? Settings.applyStartupBehavior("restore") : false
                                startupStatus.text = ok ? qsTr("启动行为已保存。")
                                                        : qsTr("保存失败：配置后端不可用或只读，设置未生效。")
                            }
                        }
                    }
                }
                Text {
                    id: startupStatus
                    objectName: "prefStartupStatus"
                    Layout.fillWidth: true
                    visible: text !== ""
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                }
                FieldRow {
                    label: qsTr("自动续装")
                    D.Switch {
                        objectName: "prefAutoResumeSetup"
                        text: qsTr("重启系统后自动续装环境")
                        checked: Settings ? Settings.autoResumeSetup : true
                        onCheckedChanged: if (Settings) Settings.autoResumeSetup = checked
                    }
                }
            }
        }
    }

    Component {
        id: displayPage
        ScrollView {
            id: pageDisplay
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                width: pageDisplay.availableWidth
                spacing: Tokens.spacing(3)
                PageHeader {
                    title: qsTr("显示")
                    subtitle: qsTr("默认使用内置 SPICE 控制台；缺少 SPICE 组件时自动回退外部 virt-viewer。")
                }

                SectionTitle { text: qsTr("显示后端") }
                FormGrid {
                    FieldRow {
                        label: qsTr("控制台后端")
                        help: qsTr("选择内置 SPICE 控制台或外部 virt-viewer；缺少 SPICE 组件时自动回退外部。")
                        helpExpanded: true
                        RowLayout {
                            spacing: Tokens.spacing(2)
                            D.Button {
                                objectName: "prefBackendBuiltin"
                                solid: true
                                text: qsTr("内置控制台")
                                checked: Settings ? Settings.consoleBackend === "builtin" : true
                                onClicked: {
                                    var ok = Settings ? Settings.applyConsoleBackend("builtin") : false
                                    backendStatus.text = ok ? qsTr("显示后端已保存。")
                                                            : qsTr("保存失败：配置后端不可用或只读，设置未生效。")
                                }
                            }
                            D.Button {
                                objectName: "prefBackendExternal"
                                solid: true
                                text: qsTr("外部 virt-viewer")
                                checked: Settings ? Settings.consoleBackend === "external" : false
                                onClicked: {
                                    var ok = Settings ? Settings.applyConsoleBackend("external") : false
                                    backendStatus.text = ok ? qsTr("显示后端已保存。")
                                                            : qsTr("保存失败：配置后端不可用或只读，设置未生效。")
                                    root.refreshViewerInstall()
                                    if (root.viewerInstallAvailable && !ViewerInstall.installed)
                                        backendStatus.text += qsTr("（未检测到 virt-viewer，请在下方自动安装。）")
                                }
                            }
                        }
                    }
                    FieldRow {
                        label: qsTr("外部程序")
                        TextField {
                            id: viewerProgramField
                            objectName: "prefViewerProgram"
                            Accessible.name: qsTr("外部程序")
                            Layout.fillWidth: true
                            placeholderText: qsTr("留空则从 PATH 查找 virt-viewer")
                            text: Settings ? Settings.viewerProgram : ""
                            onEditingFinished: root.refreshViewerInstall()
                        }
                    }
                    FieldRow {
                        label: qsTr("操作")
                        D.Button {
                            objectName: "prefSaveViewerProgram"
                            text: qsTr("保存外部程序")
                            highlighted: true
                            onClicked: {
                                var ok = Settings ? Settings.applyViewerProgram(viewerProgramField.text) : false
                                backendStatus.text = ok ? qsTr("外部查看器路径已保存。")
                                                        : qsTr("保存失败：配置后端不可用或只读，设置未生效。")
                            }
                        }
                    }
                }
                Text {
                    id: backendStatus
                    objectName: "prefBackendStatus"
                    Layout.fillWidth: true
                    visible: text !== ""
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                }

                Rectangle {
                    objectName: "prefViewerInstallBanner"
                    Layout.fillWidth: true
                    Layout.preferredHeight: 56
                    visible: root.viewerMissing
                    radius: Tokens.radiusMd
                    color: Tokens.warningBg
                    border.color: Tokens.warning
                    border.width: 1
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Tokens.spacing(3)
                        anchors.rightMargin: Tokens.spacing(3)
                        spacing: Tokens.spacing(2)
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("未安装 virt-viewer，外部显示后端不可用。点击下方按钮自动安装。")
                            color: Tokens.warning
                            font.pixelSize: Tokens.fontSmall
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                        D.Button {
                            objectName: "prefInstallViewer"
                            text: qsTr("自动安装 virt-viewer")
                            highlighted: true
                            enabled: root.viewerInstallAvailable && !ViewerInstall.busy
                            onClicked: ViewerInstall.install(Settings ? Settings.viewerProgram : "")
                        }
                    }
                }
                Text {
                    objectName: "prefViewerInstallStatus"
                    Layout.fillWidth: true
                    visible: (Settings && Settings.consoleBackend === "external")
                             && root.viewerStatusText() !== ""
                    text: root.viewerStatusText()
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                }

                SectionTitle { text: qsTr("显示行为") }
                FieldRow {
                    label: qsTr("自动打开显示")
                    help: qsTr("开启后开机或创建虚拟机会自动打开对应的 VM 标签并显示内嵌控制台；外部 virt-viewer 仍从工具栏“外部显示”打开。")
                    D.Switch {
                        objectName: "prefAutoOpenViewer"
                        text: qsTr("创建或开机后自动打开显示")
                        checked: Settings ? Settings.autoOpenViewer : true
                        onCheckedChanged: if (Settings) Settings.autoOpenViewer = checked
                    }
                }
            }
        }
    }

    Component {
        id: isoPage
        ScrollView {
            id: pageIso
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                width: pageIso.availableWidth
                spacing: Tokens.spacing(3)

                PageHeader {
                    title: qsTr("ISO 库与下载")
                    subtitle: qsTr("管理镜像库的扫描目录、浏览本地 ISO 时的起始位置，以及下载缓存与预取加速。")
                    titleSize: Tokens.fontTitle
                    actions: [
                        Rectangle {
                            width: liveRow.implicitWidth + 18
                            height: 23
                            radius: height / 2
                            color: Tokens.surface
                            border.width: 1
                            border.color: Tokens.border
                            RowLayout {
                                id: liveRow
                                anchors.centerIn: parent
                                spacing: 4
                                Icon {
                                    name: "bolt"
                                    size: Tokens.iconXs
                                    color: Tokens.brand
                                    Accessible.ignored: true
                                }
                                Text {
                                    text: qsTr("修改即时生效")
                                    color: Tokens.textSecondary
                                    font.pixelSize: Tokens.fontCaption
                                    font.bold: true
                                }
                            }
                        }
                    ]
                }

                // ---- ① 镜像库扫描目录（唯一来源：所见即所扫） ----
                Rectangle {
                    objectName: "prefScanGroup"
                    Layout.fillWidth: true
                    implicitHeight: scanCol.implicitHeight + 26
                    radius: Tokens.radiusLg
                    color: Tokens.surface
                    border.width: 1
                    border.color: Tokens.border

                    ColumnLayout {
                        id: scanCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        anchors.topMargin: 13
                        spacing: 9

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: qsTr("镜像库扫描目录")
                                    color: Tokens.textPrimary
                                    font.pixelSize: Tokens.fontLabel
                                    font.bold: true
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: qsTr("镜像库会扫描下列目录第一层的 .iso 文件。添加、更换或移除后立即重新扫描。")
                                    color: Tokens.textSecondary
                                    font.pixelSize: Tokens.fontSmall
                                    wrapMode: Text.Wrap
                                }
                            }
                            Rectangle {
                                Layout.alignment: Qt.AlignTop
                                implicitWidth: summaryLabel.implicitWidth + 18
                                implicitHeight: 23
                                radius: height / 2
                                color: Tokens.surface2
                                border.width: 1
                                border.color: Tokens.border
                                Text {
                                    id: summaryLabel
                                    objectName: "prefScanSummary"
                                    anchors.centerIn: parent
                                    text: root.scanSummaryText
                                    color: Tokens.textSecondary
                                    font.pixelSize: Tokens.fontCaption
                                    font.bold: true
                                }
                            }
                        }

                        Rectangle {
                            objectName: "prefScanDirsEmpty"
                            visible: root.effectiveScanDirs.length === 0
                            Layout.fillWidth: true
                            implicitHeight: emptyScanText.implicitHeight + 26
                            radius: Tokens.radiusMd
                            color: Tokens.surface2
                            border.width: 1
                            border.color: Tokens.border
                            DashedBorder {
                                anchors.fill: parent
                                cornerRadius: parent.radius
                                color: Tokens.borderStrong
                            }
                            Text {
                                id: emptyScanText
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                text: qsTr("尚未添加扫描目录。添加后 ISO 镜像库会立即显示其中的 .iso 文件。")
                                color: Tokens.textSecondary
                                font.pixelSize: Tokens.fontSmall
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: root.effectiveScanDirs.length > 0
                            spacing: 6
                            Repeater {
                                model: root.effectiveScanDirs
                                delegate: ScanDirRow {
                                    objectName: "prefScanDirRow_" + index
                                    replaceObjectName: "prefScanDirReplace_" + index
                                    removeObjectName: "prefScanDirRemove_" + index
                                    path: String(modelData)
                                    statusKnown: root.scanStatusFor(modelData) !== null
                                    dirExists: {
                                        var st = root.scanStatusFor(modelData)
                                        return st ? st.exists !== false : true
                                    }
                                    isoCount: {
                                        var st = root.scanStatusFor(modelData)
                                        return st ? Number(st.isoCount || 0) : 0
                                    }
                                    actionsEnabled: root.pendingDirPick === ""
                                    onReplaceRequested: {
                                        var path = String(modelData)
                                        var st = root.scanStatusFor(path)
                                        var start = (st && st.exists === false) ? "" : path
                                        root.pickDirectory("replaceScan", qsTr("更换扫描目录"), start, index)
                                    }
                                    onRemoveRequested: root.removeScanDirAt(index)
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            D.Button {
                                objectName: "prefAddScanDir"
                                text: qsTr("添加扫描目录…")
                                iconName: "folder"
                                iconSize: Tokens.iconMd
                                highlighted: true
                                height: Tokens.controlHeightMd
                                leftPadding: 12
                                rightPadding: 12
                                enabled: root.pendingDirPick === ""
                                onClicked: root.pickDirectory("addScan", qsTr("添加扫描目录"), "")
                            }
                            Text {
                                visible: root.quickScanDirs.length > 0
                                text: qsTr("快捷添加")
                                color: Tokens.textTertiary
                                font.pixelSize: Tokens.fontCaption
                            }
                            Repeater {
                                model: root.quickScanDirs
                                delegate: D.Button {
                                    objectName: "prefQuickScan_" + String(modelData.key || "")
                                    text: root.quickDirLabel(String(modelData.key || ""))
                                    height: Tokens.controlHeightSm
                                    leftPadding: 8
                                    rightPadding: 8
                                    font.pixelSize: Tokens.fontSmall
                                    enabled: !modelData.added && root.pendingDirPick === ""
                                    onClicked: root.addQuickScanDir(modelData)
                                }
                            }
                            Item { Layout.fillWidth: true }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 5
                            Icon {
                                name: "info"
                                size: Tokens.iconSm
                                color: Tokens.textTertiary
                                Layout.alignment: Qt.AlignTop
                                Accessible.ignored: true
                            }
                            Text {
                                Layout.fillWidth: true
                                text: qsTr("点击「添加扫描目录…」会打开 deepin 文件管理器选择文件夹；无需手动输入路径，也不会有隐藏的默认目录。")
                                color: Tokens.textTertiary
                                font.pixelSize: Tokens.fontCaption
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }

                // ---- ② 浏览本地文件（仅影响文件选择窗口起点，不入库） ----
                Rectangle {
                    objectName: "prefBrowseGroup"
                    Layout.fillWidth: true
                    implicitHeight: localCol.implicitHeight + 26
                    radius: Tokens.radiusLg
                    color: Tokens.surface
                    border.width: 1
                    border.color: Tokens.border

                    ColumnLayout {
                        id: localCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        anchors.topMargin: 13
                        spacing: 8

                        Text {
                            text: qsTr("浏览本地文件")
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontLabel
                            font.bold: true
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("CD/DVD 页点击「浏览本地文件…」时，系统文件管理器默认打开的位置。")
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontSmall
                            wrapMode: Text.Wrap
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: Tokens.border
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 3
                                Text {
                                    text: qsTr("起始位置")
                                    color: Tokens.textPrimary
                                    font.pixelSize: Tokens.fontSmall
                                    font.bold: true
                                }
                                Text {
                                    objectName: "prefStartDirValue"
                                    Layout.fillWidth: true
                                    text: root.startDirDisplay()
                                    color: root.startDirConfigured() ? Tokens.textPrimary : Tokens.textSecondary
                                    font.pixelSize: Tokens.fontSmall
                                    font.bold: root.startDirConfigured()
                                    font.family: root.startDirConfigured() ? Tokens.monoFamily : Tokens.fontFamily
                                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: qsTr("只影响文件选择窗口打开时的文件夹，不会把这里面的镜像加入镜像库。")
                                    color: Tokens.textTertiary
                                    font.pixelSize: Tokens.fontCaption
                                    wrapMode: Text.Wrap
                                }
                            }
                            RowLayout {
                                Layout.alignment: Qt.AlignTop
                                spacing: 5
                                D.Button {
                                    objectName: "prefChangeStartDir"
                                    text: qsTr("更改…")
                                    height: Tokens.controlHeightSm
                                    leftPadding: 10
                                    rightPadding: 10
                                    enabled: root.pendingDirPick === ""
                                    onClicked: root.pickDirectory("startDir", qsTr("选择起始位置"), root.startDirForPicker())
                                }
                                D.Button {
                                    objectName: "prefResetStartDir"
                                    text: qsTr("恢复默认")
                                    flat: true
                                    height: Tokens.controlHeightSm
                                    leftPadding: 8
                                    rightPadding: 8
                                    enabled: root.startDirConfigured() && root.pendingDirPick === ""
                                    onClicked: root.resetIsoStartDir()
                                }
                            }
                        }
                    }
                }

                // ---- ③ 下载（目录选择 + 预取加速） ----
                Rectangle {
                    objectName: "prefDownloadGroup"
                    Layout.fillWidth: true
                    implicitHeight: dlCol.implicitHeight + 26
                    radius: Tokens.radiusLg
                    color: Tokens.surface
                    border.width: 1
                    border.color: Tokens.border

                    ColumnLayout {
                        id: dlCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        anchors.topMargin: 13
                        spacing: 8

                        Text {
                            text: qsTr("下载")
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontLabel
                            font.bold: true
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Windows 客户机工具盘等下载文件的保存位置与预取方式。")
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontSmall
                            wrapMode: Text.Wrap
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: Tokens.border
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 3
                                Text {
                                    text: qsTr("下载目录")
                                    color: Tokens.textPrimary
                                    font.pixelSize: Tokens.fontSmall
                                    font.bold: true
                                }
                                Text {
                                    objectName: "prefDownloadDirValue"
                                    Layout.fillWidth: true
                                    text: root.downloadDirDisplay()
                                    color: root.downloadDirConfigured() ? Tokens.textPrimary : Tokens.textSecondary
                                    font.pixelSize: Tokens.fontSmall
                                    font.bold: root.downloadDirConfigured()
                                    font.family: root.downloadDirConfigured() ? Tokens.monoFamily : Tokens.fontFamily
                                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: qsTr("留空时使用应用默认缓存目录；可选择任意本地文件夹。")
                                    color: Tokens.textTertiary
                                    font.pixelSize: Tokens.fontCaption
                                    wrapMode: Text.Wrap
                                }
                            }
                            RowLayout {
                                Layout.alignment: Qt.AlignTop
                                spacing: 5
                                D.Button {
                                    objectName: "prefChooseDownloadDir"
                                    text: qsTr("选择…")
                                    height: Tokens.controlHeightSm
                                    leftPadding: 10
                                    rightPadding: 10
                                    enabled: root.pendingDirPick === ""
                                    onClicked: root.pickDirectory("downloadDir", qsTr("选择下载目录"), root.downloadDirForPicker())
                                }
                                D.Button {
                                    objectName: "prefResetDownloadDir"
                                    text: qsTr("恢复默认")
                                    flat: true
                                    height: Tokens.controlHeightSm
                                    leftPadding: 8
                                    rightPadding: 8
                                    enabled: root.downloadDirConfigured() && root.pendingDirPick === ""
                                    onClicked: root.resetDownloadDir()
                                }
                            }
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: Tokens.border
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: qsTr("预取加速")
                                    color: Tokens.textPrimary
                                    font.pixelSize: Tokens.fontSmall
                                    font.bold: true
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: qsTr("安装或升级前用 aria2 预取软件包（会多一次系统授权）。")
                                    color: Tokens.textTertiary
                                    font.pixelSize: Tokens.fontCaption
                                    wrapMode: Text.Wrap
                                }
                            }
                            D.Switch {
                                id: prefAccelSwitch
                                objectName: "prefDownloadAccelerate"
                                Layout.fillWidth: false
                                Layout.preferredWidth: 34
                                Layout.alignment: Qt.AlignVCenter
                                checked: Settings ? Settings.downloadAccelerate : false
                                Accessible.name: qsTr("预取加速")
                                onCheckedChanged: if (Settings) Settings.downloadAccelerate = checked
                                onToggled: root.showToast(checked ? qsTr("已开启预取加速（会多一次系统授权）")
                                                                  : qsTr("已关闭预取加速"))
                            }
                        }
                    }
                }
            }
        }
    }

    Component {
        id: storagePage
        ScrollView {
            id: pageStorage
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                width: pageStorage.availableWidth
                spacing: Tokens.spacing(3)
                PageHeader {
                    title: qsTr("存储")
                    subtitle: qsTr("默认存储池用于新建虚拟机与 ISO 导入；不存在时回退 default 或首个可用池。")
                }

                FormGrid {
                    FieldRow {
                        label: qsTr("默认存储池")
                        TextField {
                            id: poolDefaultField
                            objectName: "prefPoolDefault"
                            Accessible.name: qsTr("默认存储池")
                            Layout.fillWidth: true
                            placeholderText: "default"
                            text: Settings ? Settings.poolDefault : "default"
                        }
                    }
                    FieldRow {
                        label: qsTr("操作")
                        RowLayout {
                            spacing: Tokens.spacing(2)
                            D.Button {
                                objectName: "prefSavePoolDefault"
                                text: qsTr("保存默认池")
                                highlighted: true
                                onClicked: {
                                    var ok = Settings ? Settings.applyPoolDefault(poolDefaultField.text) : false
                                    poolStatus.text = ok
                                            ? qsTr("默认存储池已保存。")
                                            : qsTr("保存失败：配置后端不可用或只读，设置未生效。")
                                }
                            }
                            Text {
                                id: poolStatus
                                objectName: "prefStorageStatus"
                                color: Tokens.textSecondary
                                font.pixelSize: Tokens.fontSmall
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                        }
                    }
                }
            }
        }
    }

    Component {
        id: aboutPage
        ScrollView {
            id: pageAbout
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                width: pageAbout.availableWidth
                spacing: Tokens.spacing(3)
                PageHeader { title: qsTr("关于"); subtitle: "" }

                FormGrid {
                    FieldRow {
                        label: qsTr("应用")
                        Text {
                            text: qsTr("KVM 助手")
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontLabel
                        }
                    }
                    FieldRow {
                        label: qsTr("版本")
                        Text {
                            objectName: "prefAboutVersion"
                            text: qsTr("版本 %1").arg(Qt.application.version || "—")
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontLabel
                        }
                    }
                    FieldRow {
                        label: qsTr("作者")
                        Text {
                            objectName: "prefAboutAuthor"
                            text: "Feelup"
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontLabel
                        }
                    }
                    FieldRow {
                        label: qsTr("许可证")
                        Text {
                            objectName: "prefAboutLicense"
                            text: "GPL-3.0-or-later"
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontLabel
                        }
                    }
                    FieldRow {
                        label: qsTr("主页")
                        Text {
                            objectName: "prefAboutHomepage"
                            text: "https://github.com/kvmassistant/kvm-assistant"
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontLabel
                            Layout.fillWidth: true
                            elide: Text.ElideMiddle
                        }
                    }
                }
            }
        }
    }
    }

    // ISO 库与下载页的操作反馈 Toast（浮在对话框底栏上方）
    OperationToast {
        id: prefToast
        objectName: "prefToast"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 64
        z: 150
    }

    // deepin 文件管理器目录选择回调（ConfigCtl.browseDirectory）
    Connections {
        target: (typeof ConfigCtl !== "undefined") ? ConfigCtl : null
        function onDirectoryDialogSelected(path) { root.handlePickedDirectory(path) }
        function onDirectoryDialogRejected() {
            root.pendingDirPick = ""
            root.pendingReplaceIndex = -1
        }
        function onDirectoryDialogFailed(message) {
            root.pendingDirPick = ""
            root.pendingReplaceIndex = -1
            root.showToast(message ? String(message) : qsTr("无法打开 deepin 文件管理器。"), "danger")
        }
    }

}
