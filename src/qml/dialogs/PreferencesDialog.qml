// 首选项（【方案】§4.5/§4.6、【分配】§3.11/§3.13）：
// 分类：常规（语言三档 / 主题模式 / 危险操作确认 / 启动行为 / 自动续装）/
// 显示（显示后端与外部程序 / 自动打开显示）/ ISO 与下载（起始目录 / 扫描目录 / 下载目录 / aria2 预取）/
// 存储（默认存储池）/ 关于（版本/许可/主页）。
// 语言切换即时生效：I18n.setLanguage → AppConfig 存 ui/language → retranslate。
// 其余设置经 Settings（SettingsController）读写 AppConfig/DConfig；每个子页独立 ScrollView。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../components"

D.DialogWindow {
    id: root
    objectName: "preferencesDialog"
    visible: false
    title: qsTr("首选项")
    width: 860; height: 480
    modality: Qt.ApplicationModal

    property string category: "general"

    function open() {
        category = "general";
        visible = true;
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

    RowLayout {
        anchors.fill: parent
        anchors.margins: Tokens.spacing(3)
        spacing: Tokens.spacing(3)

        // 左：类别树（全部可交互，无占位页）
        Column {
            Layout.preferredWidth: 140
            Layout.fillHeight: true
            Repeater {
                model: root.navItems
                delegate: D.Button {
                    objectName: "prefCat_" + modelData.key
                    text: modelData.label
                    flat: true
                    width: 140
                    checked: root.category === modelData.key
                    onClicked: root.category = modelData.key
                }
            }
        }

        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Tokens.surface3 }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Tokens.spacing(2)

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

    // 数组字面量由绑定重建：显式读取 I18n.languageMode，retranslate() 后保证整组重求值。
    readonly property var navItems: {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        return [
            { key: "general", label: qsTr("常规") },
            { key: "display", label: qsTr("显示") },
            { key: "iso",     label: qsTr("ISO 与下载") },
            { key: "storage", label: qsTr("存储") },
            { key: "about",   label: qsTr("关于") }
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
                    font.pixelSize: 12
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
                    font.pixelSize: 12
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
                    subtitle: qsTr("2.0.0 默认使用内置 SPICE 控制台；缺少 SPICE 组件时自动回退外部 virt-viewer。")
                }

                SectionTitle { text: qsTr("显示后端") }
                FormGrid {
                    FieldRow {
                        label: qsTr("控制台后端")
                        help: qsTr("选择内置 SPICE 控制台或外部 virt-viewer；缺少 SPICE 组件时自动回退外部。")
                        RowLayout {
                            spacing: Tokens.spacing(2)
                            D.Button {
                                objectName: "prefBackendBuiltin"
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
                                text: qsTr("外部 virt-viewer")
                                checked: Settings ? Settings.consoleBackend === "external" : false
                                onClicked: {
                                    var ok = Settings ? Settings.applyConsoleBackend("external") : false
                                    backendStatus.text = ok ? qsTr("显示后端已保存。")
                                                            : qsTr("保存失败：配置后端不可用或只读，设置未生效。")
                                }
                            }
                        }
                    }
                    FieldRow {
                        label: qsTr("外部程序")
                        TextField {
                            id: viewerProgramField
                            objectName: "prefViewerProgram"
                            Layout.fillWidth: true
                            placeholderText: qsTr("留空则从 PATH 查找 virt-viewer")
                            text: Settings ? Settings.viewerProgram : ""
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
                    font.pixelSize: 12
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
                    title: qsTr("ISO 与下载")
                    subtitle: qsTr("ISO 镜像库的扫描目录与下载加速；路径为空时使用默认目录。")
                }

                SectionTitle { text: qsTr("ISO 目录") }
                FormGrid {
                    FieldRow {
                        label: qsTr("起始目录")
                        TextField {
                            id: isoDirField
                            objectName: "prefIsoDirectory"
                            Layout.fillWidth: true
                            placeholderText: qsTr("未设置（使用主目录）")
                            text: Settings ? Settings.isoDirectory : ""
                        }
                    }
                    FieldRow {
                        label: qsTr("扫描目录")
                        help: qsTr("每行一个目录，例如 /home/user/ISO；保存时自动去空、去重并规范化。")
                        ScrollView {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 108
                            clip: true
                            TextArea {
                                id: isoScanDirsField
                                objectName: "prefIsoScanDirs"
                                text: Settings ? Settings.isoScanDirs.join("\n") : ""
                                placeholderText: qsTr("每行一个目录，例如 /home/user/ISO")
                                wrapMode: TextArea.Wrap
                            }
                        }
                    }
                    FieldRow {
                        label: qsTr("下载目录")
                        help: qsTr("Windows 客机工具盘等下载文件的保存目录；留空使用默认缓存目录。")
                        TextField {
                            id: downloadDirField
                            objectName: "prefDownloadDir"
                            Layout.fillWidth: true
                            placeholderText: qsTr("未设置（使用默认缓存目录）")
                            text: Settings ? Settings.downloadDir : ""
                        }
                    }
                    FieldRow {
                        label: qsTr("操作")
                        RowLayout {
                            spacing: Tokens.spacing(2)
                            D.Button {
                                objectName: "prefSaveIsoDirs"
                                text: qsTr("保存目录设置")
                                highlighted: true
                                onClicked: {
                                    var okDir = Settings ? Settings.applyIsoDirectory(isoDirField.text) : false
                                    var okScan = Settings ? Settings.applyIsoScanDirsText(isoScanDirsField.text) : false
                                    var okDown = Settings ? Settings.applyDownloadDir(downloadDirField.text) : false
                                    isoStatus.text = (okDir && okScan && okDown)
                                            ? qsTr("ISO 目录设置已保存。")
                                            : qsTr("保存失败：配置后端不可用或只读，设置未生效。")
                                }
                            }
                            Text {
                                id: isoStatus
                                objectName: "prefIsoStatus"
                                color: Tokens.textSecondary
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                        }
                    }
                }

                SectionTitle { text: qsTr("下载") }
                FieldRow {
                    label: qsTr("预取加速")
                    D.Switch {
                        objectName: "prefDownloadAccelerate"
                        text: qsTr("安装或升级前用 aria2 预取软件包（会多一次授权）")
                        checked: Settings ? Settings.downloadAccelerate : false
                        onCheckedChanged: if (Settings) Settings.downloadAccelerate = checked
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
                                font.pixelSize: 12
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
                            font.pixelSize: 13
                        }
                    }
                    FieldRow {
                        label: qsTr("版本")
                        Text {
                            objectName: "prefAboutVersion"
                            text: qsTr("版本 %1").arg(Qt.application.version || "—")
                            color: Tokens.textPrimary
                            font.pixelSize: 13
                        }
                    }
                    FieldRow {
                        label: qsTr("许可证")
                        Text {
                            objectName: "prefAboutLicense"
                            text: "GPL-3.0-or-later"
                            color: Tokens.textPrimary
                            font.pixelSize: 13
                        }
                    }
                    FieldRow {
                        label: qsTr("主页")
                        Text {
                            objectName: "prefAboutHomepage"
                            text: "https://github.com/kvmassistant/kvm-assistant"
                            color: Tokens.textSecondary
                            font.pixelSize: 13
                            Layout.fillWidth: true
                            elide: Text.ElideMiddle
                        }
                    }
                }
            }
        }
    }
    }
}
