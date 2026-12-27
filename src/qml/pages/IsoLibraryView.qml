// ISO 镜像库工具标签（【分配】§3.9 / 2026-12-27 重设计）：
// 头部动作（扫描目录/导入 ISO…/下载镜像…/刷新）+ 扫描范围条带 + 三种空态（未设置目录 / 目录内无镜像 / 筛选无结果）
// + 左侧分类 chips/搜索/排序/镜像列表 + 右侧详情与操作；「扫描目录」弹层可查看/添加/更换/移除目录并跳首选项。
// 路径选择统一经 ConfigCtl.browseDirectory 调起 deepin 文件管理器（目录模式）；目录变更后立即重新扫描。
// 数据来自 IsoCtl（IsoController）；MediaPickerPopup 与 IsoImportDialog 为公共弹层。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"
import "../dialogs"

Item {
    id: root
    objectName: "isoLibraryView"
    readonly property var isoSortModel: {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        return [qsTr("最近使用"), qsTr("按名称"), qsTr("按大小")];
    }

    readonly property var entries: (typeof IsoCtl !== "undefined" && IsoCtl) ? IsoCtl.visibleEntries : []
    readonly property var selected: (typeof IsoCtl !== "undefined" && IsoCtl) ? IsoCtl.selected : ({})
    readonly property bool hasSelection: selected.path !== undefined
    property var cleanupItems: []

    // ---- 目录管理状态（扫描范围条带 / 扫描目录弹层 / 空态共用） ----
    property bool dirPopoverOpen: false
    property string pendingDirAction: ""   // add | replace
    property int pendingReplaceIndex: -1
    readonly property var scanDirStatus: (typeof IsoCtl !== "undefined" && IsoCtl && IsoCtl.scanDirStatus) ? IsoCtl.scanDirStatus : []
    readonly property bool libLoaded: (typeof IsoCtl !== "undefined" && IsoCtl) ? IsoCtl.loaded : false
    readonly property int totalEntryCount: (typeof IsoCtl !== "undefined" && IsoCtl) ? IsoCtl.entryCount : 0
    readonly property bool hasNoScanDir: root.scanDirStatus.length === 0
    readonly property bool hasMissingScanDir: {
        var list = root.scanDirStatus
        for (var i = 0; i < list.length; ++i) {
            if (list[i].exists === false)
                return true
        }
        return false
    }
    readonly property bool stripWarn: root.hasNoScanDir || root.hasMissingScanDir
    readonly property bool showEmptyWide: (typeof IsoCtl !== "undefined" && IsoCtl) && root.totalEntryCount === 0
    readonly property string shownStatusText: {
        if (typeof IsoCtl === "undefined" || !IsoCtl)
            return ""
        var msg = String(IsoCtl.statusMessage || "")
        // refresh() 写入的「共 N 个 ISO；…」摘要已由扫描条带/空态承载，不重复显示；
        // 导入/收藏/错误等操作反馈仍以页内状态条呈现。
        if (msg.indexOf("共 ") === 0 && msg.indexOf("个 ISO") >= 0)
            return ""
        return msg
    }
    readonly property string emptyIconName: {
        if (!root.libLoaded)
            return "refresh"
        return root.hasNoScanDir ? "folder" : "search"
    }
    readonly property color emptyIconColor: {
        if (!root.libLoaded)
            return Tokens.textTertiary
        return root.hasNoScanDir ? Tokens.brand : Tokens.warning
    }
    readonly property string emptyTitle: {
        if (!root.libLoaded)
            return qsTr("正在扫描 ISO 目录…")
        if (root.hasNoScanDir)
            return qsTr("还没有设置扫描目录")
        return qsTr("扫描目录里没有找到 ISO 镜像")
    }
    readonly property string emptyDesc: {
        if (!root.libLoaded)
            return qsTr("正在读取已配置的扫描目录与存储池，请稍候。")
        if (root.hasNoScanDir)
            return qsTr("ISO 镜像库需要知道去哪里查找镜像。选择一个文件夹后，会立即扫描其中第一层的 .iso 文件。")
        var list = root.scanDirStatus
        var names = []
        var missing = 0
        for (var i = 0; i < list.length; ++i) {
            if (list[i].exists === false)
                missing++
            else
                names.push(root.shortPath(list[i].path))
        }
        if (names.length === 0)
            return qsTr("所有扫描目录都不存在（%1 个）。请移除失效目录，或更换为有效目录后重新扫描。").arg(missing)
        var text = qsTr("已扫描 %1 个可用目录：%2。请确认目录是否正确，或把 .iso 文件放入后刷新。")
                       .arg(names.length).arg(names.join("、"))
        if (missing > 0)
            text += qsTr("（另有 %1 个目录不存在，已标记为失效）").arg(missing)
        return text
    }
    readonly property string emptyPrimaryText: {
        if (!root.libLoaded)
            return ""
        return root.hasNoScanDir ? qsTr("添加扫描目录…") : qsTr("管理扫描目录")
    }
    readonly property string emptyPrimaryIcon: root.hasNoScanDir ? "folder-plus" : "folder"
    readonly property string emptySecondaryText: {
        if (!root.libLoaded)
            return ""
        return root.hasNoScanDir ? qsTr("导入 ISO…") : qsTr("刷新")
    }
    readonly property string emptySecondaryIcon: root.hasNoScanDir ? "import" : "refresh"
    readonly property string emptyTipText: {
        if (!root.libLoaded)
            return ""
        return root.hasNoScanDir ? qsTr("也可以到首选项 › ISO 库与下载 中统一管理扫描目录")
                                : qsTr("在首选项 › ISO 库与下载 中可以集中查看每个目录的扫描结果")
    }

    function shortPath(path) {
        var s = String(path || "")
        if (s === "")
            return ""
        if (/^\/home\/[^\/]+$/.test(s))
            return "主目录"
        return s.replace(/^\/home\/[^\/]+/, "~")
    }
    function dirOf(filePath) {
        var s = String(filePath || "")
        var i = s.lastIndexOf("/")
        return i > 0 ? s.substring(0, i) : ""
    }
    function scanStatusFor(path) {
        var list = root.scanDirStatus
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
    function currentScanPaths() {
        var out = []
        var list = root.scanDirStatus
        if (list.length > 0) {
            for (var i = 0; i < list.length; ++i)
                out.push(String(list[i].path || ""))
            return out
        }
        if (typeof Settings !== "undefined" && Settings) {
            var dirs = Settings.isoScanDirs
            for (var j = 0; j < dirs.length; ++j)
                out.push(String(dirs[j]))
        }
        return out
    }
    function showToast(message, kind) {
        if (!message)
            return
        isoToast.show(String(message), kind || "success")
    }
    function applyScanDirs(list, successMessage) {
        if (typeof Settings === "undefined" || !Settings) {
            root.showToast(qsTr("配置控制器不可用。"), "danger")
            return false
        }
        var ok = Settings.applyIsoScanDirs(list)
        if (!ok) {
            root.showToast(qsTr("保存失败：配置后端不可用或只读，设置未生效。"), "danger")
            return false
        }
        if (typeof IsoCtl !== "undefined" && IsoCtl)
            IsoCtl.refresh()
        if (successMessage)
            root.showToast(successMessage)
        return true
    }
    function toggleDirPopover() {
        if (dirPopover.visible) {
            dirPopover.close()
            return
        }
        var overlayItem = dirPopover.parent
        if (!overlayItem)
            return
        var p = scanDirsButton.mapToItem(overlayItem, 0, scanDirsButton.height + 6)
        var maxX = overlayItem.width - dirPopover.width - 12
        dirPopover.x = Math.max(12, Math.min(p.x + scanDirsButton.width - dirPopover.width, maxX))
        dirPopover.y = p.y
        dirPopover.open()
    }
    function beginAddScanDir() {
        if (typeof ConfigCtl === "undefined" || !ConfigCtl) {
            root.showToast(qsTr("配置控制器不可用。"), "danger")
            return
        }
        dirPopover.close()
        root.pendingDirAction = "add"
        root.pendingReplaceIndex = -1
        ConfigCtl.browseDirectory(qsTr("添加扫描目录"), "")
    }
    function beginReplaceScanDir(index) {
        if (typeof ConfigCtl === "undefined" || !ConfigCtl) {
            root.showToast(qsTr("配置控制器不可用。"), "danger")
            return
        }
        var list = root.scanDirStatus
        var start = (index >= 0 && index < list.length && list[index].exists !== false)
                  ? String(list[index].path || "") : ""
        dirPopover.close()
        root.pendingDirAction = "replace"
        root.pendingReplaceIndex = index
        ConfigCtl.browseDirectory(qsTr("更换扫描目录"), start)
    }
    function handlePickedDir(path) {
        var action = root.pendingDirAction
        var index = root.pendingReplaceIndex
        root.pendingDirAction = ""
        root.pendingReplaceIndex = -1
        var target = String(path || "")
        if (action === "" || target === "")
            return
        var list = root.currentScanPaths()
        if (action === "add") {
            if (list.indexOf(target) >= 0) {
                root.showToast(qsTr("该目录已在扫描列表中。"), "warning")
                return
            }
            list.push(target)
            if (root.applyScanDirs(list, ""))
                root.showToast(qsTr("已添加扫描目录：%1%2").arg(root.shortPath(target)).arg(root.scanSuffix(target)))
        } else if (action === "replace") {
            if (index < 0 || index >= list.length)
                return
            if (list[index] === target)
                return
            if (list.indexOf(target) >= 0) {
                root.showToast(qsTr("该目录已在扫描列表中。"), "warning")
                return
            }
            list[index] = target
            if (root.applyScanDirs(list, ""))
                root.showToast(qsTr("已更换扫描目录：%1%2").arg(root.shortPath(target)).arg(root.scanSuffix(target)))
        }
    }
    function removeScanDirAt(index) {
        var list = root.currentScanPaths()
        if (index < 0 || index >= list.length)
            return
        var removed = list[index]
        list.splice(index, 1)
        if (root.applyScanDirs(list, ""))
            root.showToast(qsTr("已移除扫描目录：%1").arg(root.shortPath(removed)))
    }
    function removeMissingScanDirs() {
        var st = root.scanDirStatus
        var kept = []
        var removed = 0
        for (var i = 0; i < st.length; ++i) {
            if (st[i].exists === false)
                removed++
            else
                kept.push(String(st[i].path || ""))
        }
        if (removed === 0)
            return
        if (root.applyScanDirs(kept, ""))
            root.showToast(qsTr("已移除 %1 个失效目录").arg(removed))
    }
    function openPreferencesIso() {
        dirPopover.close()
        if (typeof Shell === "undefined" || !Shell)
            return
        if (Shell.requestPreferences)
            Shell.requestPreferences("iso")
        else
            Shell.preferencesRequested()
    }
    function clearFilters() {
        if (typeof IsoCtl === "undefined" || !IsoCtl)
            return
        isoSearchBox.text = ""
        IsoCtl.setQuery("")
        IsoCtl.setSourceFilter("all")
    }
    function runEmptyPrimary() {
        if (!root.libLoaded)
            return
        if (root.hasNoScanDir)
            root.beginAddScanDir()
        else
            root.toggleDirPopover()
    }
    function runEmptySecondary() {
        if (!root.libLoaded)
            return
        if (root.hasNoScanDir)
            importDialog.openFor("import", "")
        else if (IsoCtl)
            IsoCtl.refresh()
    }

    function chipLabel(chip) {
        var k = chip.key || ""
        if (k === "all")      return qsTr("全部 %1").arg(chip.count)
        if (k === "favorite") return qsTr("收藏 %1").arg(chip.count)
        if (k === "recent")   return qsTr("最近使用 %1").arg(chip.count)
        if (k === "windows")  return qsTr("Windows %1").arg(chip.count)
        if (k === "linux")    return qsTr("Linux %1").arg(chip.count)
        if (k === "dir")      return qsTr("扫描目录 %1").arg(chip.count)
        if (k.indexOf("pool:") === 0)
            return qsTr("池内·%1 %2").arg(chip.poolName || "").arg(chip.count)
        return k
    }

    function categoryText(key) {
        if (key === "windows") return "Windows"
        if (key === "linux")   return "Linux"
        return qsTr("其他")
    }

    function sourceText(entry) {
        if (!entry)
            return ""
        if (entry.imported && entry.poolName)
            return qsTr("存储池 %1").arg(entry.poolName)
        return qsTr("扫描目录")
    }

    function shaText() {
        if (typeof IsoCtl === "undefined" || !IsoCtl)
            return ""
        switch (IsoCtl.sha256State) {
        case "working": return qsTr("计算中…")
        case "done":    return IsoCtl.sha256
        case "error":   return qsTr("读取失败")
        default:        return qsTr("尚未计算")
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ---- 页头：标题 + 动作（扫描目录 / 导入 ISO… / 下载镜像… / 刷新） ----
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: isoHead.implicitHeight + 24
            color: Tokens.surface
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.border }
            PageHeader {
                id: isoHead
                anchors.left: parent.left; anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 20; anchors.rightMargin: 20; anchors.topMargin: 12
                titleSize: 16
                title: qsTr("ISO 镜像库")
                subtitle: qsTr("扫描目录第一层的安装镜像；支持本地导入与镜像源下载")
                actions: [
                    D.Button {
                        id: scanDirsButton
                        objectName: "isoScanDirsButton"
                        text: qsTr("扫描目录")
                        iconName: "folder"
                        iconSize: Tokens.iconMd
                        height: Tokens.controlHeightSm
                        checked: root.dirPopoverOpen
                        Accessible.name: qsTr("扫描目录")
                        onClicked: root.toggleDirPopover()
                    },
                    D.Button {
                        objectName: "isoImportButton"
                        text: qsTr("导入 ISO…")
                        iconName: "import"
                        iconSize: Tokens.iconMd
                        height: Tokens.controlHeightSm
                        onClicked: importDialog.openFor("import", "")
                    },
                    D.Button {
                        objectName: "isoDownloadButton"
                        text: qsTr("下载镜像…")
                        iconName: "download"
                        iconSize: Tokens.iconMd
                        height: Tokens.controlHeightSm
                        enabled: !(typeof IsoCtl !== "undefined" && IsoCtl && IsoCtl.downloading)
                        onClicked: importDialog.openFor("download", "")
                    },
                    D.Button {
                        objectName: "isoRefreshButton"
                        text: qsTr("刷新")
                        iconName: "refresh"
                        iconSize: Tokens.iconMd
                        height: Tokens.controlHeightSm
                        onClicked: if (IsoCtl) IsoCtl.refresh()
                    }
                ]
            }
        }

        // ---- 扫描范围条带：每个生效目录的实时状态（N 个 ISO / 目录不存在） ----
        Rectangle {
            objectName: "isoScanStrip"
            Layout.fillWidth: true
            implicitHeight: stripRow.implicitHeight + 14
            color: root.stripWarn ? Tokens.warningBg : Tokens.surface2
            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: root.stripWarn ? Tokens.warning : Tokens.border
                opacity: 0.55
            }
            RowLayout {
                id: stripRow
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                anchors.topMargin: 7
                spacing: 8

                Icon {
                    name: root.stripWarn ? "warn" : "folder"
                    size: Tokens.iconSm
                    color: root.stripWarn ? Tokens.warning : Tokens.textSecondary
                    Accessible.ignored: true
                }
                Text {
                    text: qsTr("扫描目录")
                    color: root.stripWarn ? Tokens.warning : Tokens.textSecondary
                    font.pixelSize: Tokens.fontSmall
                    font.bold: true
                }

                Text {
                    objectName: "isoScanStripEmptyText"
                    visible: root.hasNoScanDir
                    Layout.fillWidth: true
                    text: qsTr("尚未设置扫描目录，镜像库暂时为空")
                    color: Tokens.warning
                    font.pixelSize: Tokens.fontSmall
                    elide: Text.ElideRight
                }

                Flow {
                    Layout.fillWidth: true
                    visible: root.scanDirStatus.length > 0
                    spacing: 6
                    Repeater {
                        model: root.scanDirStatus
                        delegate: Rectangle {
                            objectName: "isoScanDirChip_" + index
                            height: 24
                            width: stripChipRow.implicitWidth + 16
                            radius: Tokens.radiusSm
                            color: modelData.exists ? Tokens.surface : Tokens.warningBg
                            border.width: 1
                            border.color: modelData.exists ? Tokens.border : Tokens.warning
                            RowLayout {
                                id: stripChipRow
                                anchors.centerIn: parent
                                spacing: 4
                                Icon {
                                    name: modelData.exists ? "folder" : "warn"
                                    size: Tokens.iconXs
                                    color: modelData.exists ? Tokens.brand : Tokens.warning
                                    Accessible.ignored: true
                                }
                                Text {
                                    text: root.shortPath(modelData.path)
                                    color: Tokens.textPrimary
                                    font.pixelSize: Tokens.fontCaption
                                    font.family: Tokens.monoFamily
                                    font.bold: true
                                }
                                Text {
                                    text: modelData.exists ? String(modelData.isoCount) : qsTr("目录不存在")
                                    color: modelData.exists ? Tokens.brandText : Tokens.warning
                                    font.pixelSize: Tokens.fontCaption
                                    font.bold: true
                                }
                            }
                        }
                    }
                }

                D.Button {
                    objectName: "isoRemoveMissingButton"
                    visible: root.hasMissingScanDir
                    flat: true
                    text: qsTr("移除失效目录")
                    height: Tokens.controlHeightSm
                    leftPadding: 7
                    rightPadding: 7
                    font.pixelSize: Tokens.fontSmall
                    onClicked: root.removeMissingScanDirs()
                }
                D.Button {
                    objectName: "isoStripAddDirsButton"
                    visible: root.hasNoScanDir
                    flat: true
                    text: qsTr("添加扫描目录…")
                    iconName: "folder-plus"
                    iconSize: Tokens.iconSm
                    height: Tokens.controlHeightSm
                    leftPadding: 7
                    rightPadding: 7
                    font.pixelSize: Tokens.fontSmall
                    onClicked: root.beginAddScanDir()
                }
                D.Button {
                    objectName: "isoStripOpenPrefsButton"
                    visible: root.hasNoScanDir
                    flat: true
                    text: qsTr("打开首选项")
                    height: Tokens.controlHeightSm
                    leftPadding: 7
                    rightPadding: 7
                    font.pixelSize: Tokens.fontSmall
                    onClicked: root.openPreferencesIso()
                }
                D.Button {
                    objectName: "isoManageDirsButton"
                    visible: root.scanDirStatus.length > 0
                    flat: true
                    text: qsTr("管理目录")
                    height: Tokens.controlHeightSm
                    leftPadding: 7
                    rightPadding: 7
                    font.pixelSize: Tokens.fontSmall
                    onClicked: root.toggleDirPopover()
                }
            }
        }

        // ---- 进度/取消条（导入/下载中） ----
        Rectangle {
            objectName: "isoProgressBanner"
            Layout.fillWidth: true
            Layout.leftMargin: 20; Layout.rightMargin: 20
            Layout.topMargin: 10
            visible: (typeof IsoCtl !== "undefined" && IsoCtl)
                     && (IsoCtl.importing || IsoCtl.downloading)
            implicitHeight: 38
            radius: Tokens.radiusMd
            color: Tokens.infoBg
            border.color: Tokens.info
            border.width: 1
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Tokens.spacing(3)
                anchors.rightMargin: Tokens.spacing(2)
                spacing: Tokens.spacing(2)
                Text {
                    objectName: "isoProgressText"
                    Layout.fillWidth: true
                    color: Tokens.info
                    font.pixelSize: Tokens.fontSmall
                    elide: Text.ElideRight
                    text: {
                        if (typeof IsoCtl === "undefined" || !IsoCtl)
                            return ""
                        if (IsoCtl.downloading)
                            return IsoCtl.downloadText !== "" ? IsoCtl.downloadText
                                   : qsTr("正在准备下载…")
                        return qsTr("正在导入 ISO… %1%").arg(IsoCtl.importPercent)
                    }
                }
                D.Button {
                    objectName: "isoCancelDownloadButton"
                    visible: typeof IsoCtl !== "undefined" && IsoCtl && IsoCtl.downloading
                    text: qsTr("取消下载")
                    height: Tokens.controlHeightSm
                    onClicked: if (IsoCtl) IsoCtl.cancelDownload()
                }
            }
        }

        // ---- 操作状态条（导入/收藏/错误反馈；refresh 摘要不在此重复） ----
        Rectangle {
            objectName: "isoStatusBanner"
            Layout.fillWidth: true
            visible: root.shownStatusText !== ""
            implicitHeight: 30
            color: Tokens.surface2
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.border }
            Text {
                objectName: "isoStatus"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                text: root.shownStatusText
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontSmall
                elide: Text.ElideRight
            }
        }

        // ---- 主区域：有镜像时列表 + 详情；无镜像时整页空态 ----
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            RowLayout {
                id: splitView
                anchors.fill: parent
                visible: !root.showEmptyWide
                spacing: 0

                // ---- 左侧：chips + 搜索/排序 + 镜像列表（默认保持设计稿 350px，工作区不足时为右侧详情让位）----
                Rectangle {
                    Layout.preferredWidth: Math.max(240, Math.min(350, root.width - 560))
                    Layout.minimumWidth: 240
                    Layout.maximumWidth: 350
                    Layout.fillHeight: true
                    radius: 0
                    color: Tokens.surface
                    border.width: 0
                    Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Tokens.border }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 8

                        // 分类/来源筛选 chips（计数来自 IsoCtl.chips）
                        Flow {
                            objectName: "isoChips"
                            Layout.fillWidth: true
                            spacing: Tokens.spacing(1)
                            Repeater {
                                model: (typeof IsoCtl !== "undefined" && IsoCtl) ? IsoCtl.chips : []
                                delegate: D.Button {
                                    objectName: "isoChip_" + (modelData.key || "")
                                    text: root.chipLabel(modelData)
                                    checked: typeof IsoCtl !== "undefined" && IsoCtl
                                             && IsoCtl.sourceFilter === modelData.key
                                    onClicked: if (IsoCtl) IsoCtl.setSourceFilter(modelData.key || "all")
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Tokens.spacing(2)
                            SearchBox {
                                id: isoSearchBox
                                objectName: "isoSearch"
                                Layout.fillWidth: true
                                placeholder: qsTr("搜索文件名、来源或路径…")
                                onTextChanged: {
                                    if (typeof IsoCtl !== "undefined" && IsoCtl
                                        && IsoCtl.query !== text)
                                        IsoCtl.setQuery(text)
                                }
                            }
                            ComboBox {
                                objectName: "isoSort"
                                Accessible.name: qsTr("排序方式")
                                Layout.preferredWidth: 128
                                Layout.minimumWidth: 96
                                Layout.preferredHeight: 28
                                background: Rectangle { color: Tokens.surface; border.color: Tokens.border; border.width: 1; radius: Tokens.radiusSm }
                                contentItem: Text {
                                    leftPadding: 10
                                    rightPadding: 20
                                    text: parent.displayText
                                    color: Tokens.textPrimary
                                    font.pixelSize: Tokens.fontSmall
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideRight
                                }
                                indicator: Item {
                                    width: 24; height: parent ? parent.height : 28
                                    Icon { anchors.centerIn: parent; name: "chev-down"; size: Tokens.iconXs; color: Tokens.textTertiary }
                                }
                                model: root.isoSortModel
                                currentIndex: {
                                    if (typeof IsoCtl === "undefined" || !IsoCtl)
                                        return 0
                                    if (IsoCtl.sortBy === "name") return 1
                                    if (IsoCtl.sortBy === "size") return 2
                                    return 0
                                }
                                onActivated: {
                                    if (!IsoCtl)
                                        return
                                    IsoCtl.setSortBy(index === 1 ? "name" : (index === 2 ? "size" : "recent"))
                                }
                            }
                        }

                        ListView {
                            objectName: "isoEntryList"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: root.entries.length > 0
                            clip: true
                            spacing: Tokens.spacing(1)
                            model: root.entries
                            delegate: Rectangle {
                                id: entryRow
                                objectName: "isoEntry_" + index
                                width: ListView.view ? ListView.view.width : 0
                                height: 54
                                radius: Tokens.radiusMd
                                border.width: 1
                                border.color: (typeof IsoCtl !== "undefined" && IsoCtl
                                               && IsoCtl.selectedPath === modelData.path)
                                              ? Tokens.selectedBorder : "transparent"
                                property bool selectedNow: typeof IsoCtl !== "undefined" && IsoCtl
                                                          && IsoCtl.selectedPath === modelData.path
                                property string fileName: modelData.fileName || ""
                                property string path: modelData.path || ""
                                color: selectedNow ? Tokens.selectedBg
                                       : (entryMouse.pressed ? Tokens.pressed
                                          : (entryMouse.containsMouse ? Tokens.hover : "transparent"))

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 8
                                    anchors.rightMargin: 8
                                    spacing: 9
                                    Rectangle {
                                        Layout.preferredWidth: 34
                                        Layout.preferredHeight: 34
                                        Layout.alignment: Qt.AlignVCenter
                                        radius: Tokens.radiusMd
                                        color: Tokens.surface2
                                        border.width: 1
                                        border.color: Tokens.border
                                        Icon {
                                            anchors.centerIn: parent
                                            name: "disc"
                                            size: Tokens.iconLg
                                            color: entryRow.selectedNow ? Tokens.brand : Tokens.textTertiary
                                            Accessible.ignored: true
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text {
                                            objectName: "isoEntryName"
                                            Layout.fillWidth: true
                                            text: modelData.fileName || ""
                                            color: entryRow.selectedNow ? Tokens.selectedFg : Tokens.textPrimary
                                            font.pixelSize: Tokens.fontLabel
                                            font.bold: true
                                            elide: Text.ElideMiddle
                                        }
                                        Text {
                                            objectName: "isoEntrySub"
                                            Layout.fillWidth: true
                                            text: root.categoryText(modelData.category) + " · "
                                                  + root.shortPath(root.dirOf(modelData.path || ""))
                                                  + (modelData.mounted ? " · " + qsTr("已挂载") : "")
                                            color: Tokens.textTertiary
                                            font.pixelSize: Tokens.fontCaption
                                            elide: Text.ElideRight
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.alignment: Qt.AlignVCenter
                                        spacing: 2
                                        Text {
                                            objectName: "isoEntrySize"
                                            Layout.alignment: Qt.AlignRight
                                            text: modelData.sizeText || ""
                                            color: Tokens.textSecondary
                                            font.pixelSize: Tokens.fontCaption
                                        }
                                        Text {
                                            objectName: "isoEntryStar"
                                            Layout.alignment: Qt.AlignRight
                                            visible: modelData.favorite === true
                                            text: "★"
                                            color: Tokens.warning
                                            font.pixelSize: Tokens.fontCaption
                                            Accessible.name: qsTr("已收藏")
                                        }
                                    }
                                }
                                MouseArea {
                                    id: entryMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: if (IsoCtl) IsoCtl.select(modelData.path || "")
                                }
                            }
                        }

                        // 有镜像但筛选/搜索无结果
                        ColumnLayout {
                            objectName: "isoListEmpty"
                            visible: root.entries.length === 0 && !root.showEmptyWide
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 7
                            Item { Layout.fillHeight: true }
                            Icon {
                                Layout.alignment: Qt.AlignHCenter
                                name: "search"
                                size: Tokens.iconHero
                                color: Tokens.textTertiary
                                Accessible.ignored: true
                            }
                            Text {
                                objectName: "isoEmptyText"
                                Layout.fillWidth: true
                                text: qsTr("没有匹配的镜像")
                                color: Tokens.textPrimary
                                font.pixelSize: Tokens.fontLabel
                                font.bold: true
                                horizontalAlignment: Text.AlignHCenter
                            }
                            Text {
                                Layout.fillWidth: true
                                text: qsTr("换个关键词，或者清除筛选条件查看全部 %1 个镜像。").arg(root.totalEntryCount)
                                color: Tokens.textSecondary
                                font.pixelSize: Tokens.fontSmall
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                            }
                            D.Button {
                                objectName: "isoClearFiltersButton"
                                Layout.alignment: Qt.AlignHCenter
                                text: qsTr("清除筛选")
                                height: Tokens.controlHeightSm
                                onClicked: root.clearFilters()
                            }
                            Item { Layout.fillHeight: true }
                        }
                    }
                }

                // ---- 右侧：详情 + 操作（设计稿 .md-detail window-bg）----
                Rectangle {
                    objectName: "isoDetailPane"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 0
                    color: Tokens.windowBg
                    border.width: 0

                    EmptyState {
                        objectName: "isoDetailEmpty"
                        anchors.fill: parent
                        icon: "disc"
                        visible: !root.hasSelection
                        message: qsTr("请选择左侧镜像查看详情")
                    }

                    ScrollView {
                        id: detailScroll
                        objectName: "isoDetailScroll"
                        anchors.fill: parent
                        anchors.leftMargin: 20; anchors.rightMargin: 20
                        anchors.topMargin: 16; anchors.bottomMargin: 16
                        visible: root.hasSelection
                        clip: true
                        contentWidth: availableWidth

                        ColumnLayout {
                            width: detailScroll.availableWidth
                            spacing: Tokens.spacing(3)

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Tokens.spacing(2)
                                Text {
                                    objectName: "isoDetailName"
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 60
                                    text: root.selected.fileName || ""
                                    color: Tokens.textPrimary
                                    font.pixelSize: Tokens.fontSubtitle
                                    font.bold: true
                                    elide: Text.ElideMiddle
                                }
                                StatusBadge {
                                    objectName: "isoMountedBadge"
                                    visible: root.selected.mounted === true
                                    state: "running"
                                    customText: qsTr("已挂载到 %1").arg(root.selected.mountedIn || "")
                                }
                                StatusBadge {
                                    objectName: "isoCategoryBadge"
                                    state: "saved"
                                    customText: root.categoryText(root.selected.category)
                                }
                            }
                            Text {
                                objectName: "isoDetailSub"
                                Layout.fillWidth: true
                                text: root.categoryText(root.selected.category) + " · "
                                      + (root.selected.sizeText || "") + " · "
                                      + qsTr("修改时间 %1").arg(root.selected.modifiedText || "-")
                                color: Tokens.textSecondary
                                font.pixelSize: Tokens.fontSmall
                                wrapMode: Text.Wrap
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: detailGrid.implicitHeight + 24
                                radius: Tokens.radiusLg
                                color: Tokens.surface
                                border.width: 1
                                border.color: Tokens.border
                                FormGrid {
                                    id: detailGrid
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.leftMargin: 13
                                    anchors.rightMargin: 13
                                    anchors.topMargin: 12
                                    rowGap: 9
                                    FieldRow {
                                        label: qsTr("文件路径")
                                        Text {
                                            objectName: "isoDetailPath"
                                            Layout.fillWidth: true
                                            text: root.selected.path || ""
                                            color: Tokens.textPrimary
                                            font.pixelSize: Tokens.fontSmall
                                            wrapMode: Text.WrapAnywhere
                                        }
                                    }
                                    FieldRow {
                                        label: qsTr("来源")
                                        Text {
                                            objectName: "isoDetailSource"
                                            Layout.fillWidth: true
                                            text: root.sourceText(root.selected)
                                            color: Tokens.textPrimary
                                            font.pixelSize: Tokens.fontLabel
                                        }
                                    }
                                    FieldRow {
                                        label: qsTr("最近使用")
                                        Text {
                                            objectName: "isoDetailLastUsed"
                                            Layout.fillWidth: true
                                            text: root.selected.lastUsedText || "-"
                                            color: Tokens.textPrimary
                                            font.pixelSize: Tokens.fontLabel
                                        }
                                    }
                                    FieldRow {
                                        label: qsTr("SHA-256")
                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: Tokens.spacing(2)
                                            Text {
                                                objectName: "isoDetailSha"
                                                Layout.fillWidth: true
                                                text: root.shaText()
                                                color: Tokens.textSecondary
                                                font.pixelSize: Tokens.fontSmall
                                                elide: Text.ElideMiddle
                                            }
                                            D.Button {
                                                objectName: "isoShaButton"
                                                text: qsTr("计算 SHA-256")
                                                height: Tokens.controlHeightSm
                                                leftPadding: 9
                                                rightPadding: 9
                                                enabled: typeof IsoCtl !== "undefined" && IsoCtl
                                                         && IsoCtl.sha256State !== "working"
                                                onClicked: if (IsoCtl) IsoCtl.computeSha256()
                                            }
                                        }
                                    }
                                }
                            }

                            // 操作按钮
                            Flow {
                                objectName: "isoActions"
                                Layout.fillWidth: true
                                spacing: Tokens.spacing(2)
                                D.Button {
                                    objectName: "isoInsertButton"
                                    text: qsTr("插入到虚拟机…")
                                    highlighted: true
                                    enabled: root.hasSelection
                                    onClicked: mediaPicker.openFor(root.selected.path || "")
                                }
                                D.Button {
                                    objectName: "isoEjectButton"
                                    text: qsTr("弹出光驱")
                                    enabled: root.selected.mounted === true
                                    onClicked: {
                                        if (!IsoCtl)
                                            return
                                        var domain = IsoCtl.mountedDomain(root.selected.path || "")
                                        if (domain !== "")
                                            IsoCtl.ejectIso(domain)
                                    }
                                }
                                D.Button {
                                    objectName: "isoFavoriteButton"
                                    text: root.selected.favorite === true ? qsTr("取消收藏") : qsTr("收藏")
                                    enabled: root.hasSelection
                                    onClicked: if (IsoCtl) IsoCtl.toggleFavorite(root.selected.path || "")
                                }
                                D.Button {
                                    objectName: "isoImportToPoolButton"
                                    text: qsTr("导入到池")
                                    enabled: root.hasSelection && root.selected.imported !== true
                                             && IsoCtl && IsoCtl.poolNames.length > 0
                                    onClicked: importDialog.openFor("import", root.selected.path || "")
                                }
                                D.Button {
                                    objectName: "isoCleanupButton"
                                    text: qsTr("清理未用…")
                                    enabled: IsoCtl && IsoCtl.pools.length > 0
                                    onClicked: root.requestCleanup()
                                }
                            }

                            Text {
                                id: isoCleanupNotice
                                objectName: "isoCleanupNotice"
                                Layout.fillWidth: true
                                visible: text !== ""
                                color: Tokens.textSecondary
                                font.pixelSize: Tokens.fontSmall
                                wrapMode: Text.Wrap
                            }

                            CollapsibleHelp {
                                Layout.fillWidth: true
                                text: qsTr("挂载目标需要存在光驱设备（CD/DVD）。运行中的虚拟机插入 ISO 后可在控制台「更换 ISO」中随时切换或弹出；清理只删除池内 ISO 卷，不会删除原始文件。")
                            }
                        }
                    }
                }
            }

            // ---- 整页空态：未设置扫描目录 / 扫描目录内无镜像（加载中占位） ----
            ColumnLayout {
                objectName: "isoEmptyWide"
                anchors.centerIn: parent
                visible: root.showEmptyWide
                width: Math.min(parent.width - 48, 640)
                spacing: 10

                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    width: 62
                    height: 62
                    radius: 19
                    color: Tokens.surface
                    border.width: 1
                    border.color: Tokens.border
                    Icon {
                        anchors.centerIn: parent
                        name: root.emptyIconName
                        size: Tokens.iconHero + 4
                        color: root.emptyIconColor
                        Accessible.ignored: true
                    }
                }
                Text {
                    objectName: "isoEmptyTitle"
                    Layout.fillWidth: true
                    text: root.emptyTitle
                    color: Tokens.textPrimary
                    font.pixelSize: Tokens.fontSubtitle
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                }
                Text {
                    objectName: "isoEmptyDesc"
                    Layout.fillWidth: true
                    text: root.emptyDesc
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontSmall
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                }
                Flow {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 2
                    spacing: 8
                    D.Button {
                        objectName: "isoEmptyPrimary"
                        visible: root.emptyPrimaryText !== ""
                        text: root.emptyPrimaryText
                        iconName: root.emptyPrimaryIcon
                        iconSize: Tokens.iconMd
                        highlighted: true
                        height: Tokens.controlHeightMd
                        leftPadding: 13
                        rightPadding: 13
                        onClicked: root.runEmptyPrimary()
                    }
                    D.Button {
                        objectName: "isoEmptySecondary"
                        visible: root.emptySecondaryText !== ""
                        text: root.emptySecondaryText
                        iconName: root.emptySecondaryIcon
                        iconSize: Tokens.iconMd
                        height: Tokens.controlHeightMd
                        leftPadding: 13
                        rightPadding: 13
                        onClicked: root.runEmptySecondary()
                    }
                    D.Button {
                        objectName: "isoEmptyImport"
                        visible: root.libLoaded && !root.hasNoScanDir
                        text: qsTr("导入 ISO…")
                        iconName: "import"
                        iconSize: Tokens.iconMd
                        flat: true
                        height: Tokens.controlHeightMd
                        onClicked: importDialog.openFor("import", "")
                    }
                }
                D.Button {
                    objectName: "isoEmptyLink"
                    visible: root.libLoaded
                    Layout.alignment: Qt.AlignHCenter
                    flat: true
                    text: qsTr("打开首选项 · ISO 库与下载")
                    height: Tokens.controlHeightSm
                    font.pixelSize: Tokens.fontSmall
                    onClicked: root.openPreferencesIso()
                }
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    visible: root.emptyTipText !== ""
                    spacing: 5
                    Icon {
                        name: "info"
                        size: Tokens.iconXs
                        color: Tokens.textTertiary
                        Accessible.ignored: true
                    }
                    Text {
                        text: root.emptyTipText
                        color: Tokens.textTertiary
                        font.pixelSize: Tokens.fontCaption
                    }
                }
            }
        }
    }

    // 公共弹层与对话框（页面内实例；工具标签单例，切走时随 Loader 销毁）
    MediaPickerPopup {
        id: mediaPicker
        anchors.fill: parent
    }

    IsoImportDialog {
        id: importDialog
    }

    // 文件 › 导入 ISO…：由 Shell.requestIsoImport 触发（切到本标签后立即打开导入对话框）。
    function openImportFromMenu() {
        if (typeof Shell !== "undefined" && Shell)
            Shell.isoImportPending = false
        importDialog.openFor("import", "")
    }
    Connections {
        target: (typeof Shell !== "undefined") ? Shell : null
        function onIsoImportRequested() { root.openImportFromMenu() }
    }
    Component.onCompleted: {
        if (typeof Shell !== "undefined" && Shell && Shell.isoImportPending)
            root.openImportFromMenu()
    }

    ModalConfirm {
        id: cleanupConfirm
        objectName: "isoCleanupConfirmMask"
        namePrefix: "isoCleanupConfirm"
        anchors.fill: parent
        titleText: qsTr("清理未用 ISO")
        confirmText: qsTr("删除")
        danger: true
        onAccepted: {
            if (typeof IsoCtl === "undefined" || !IsoCtl)
                return
            for (var i = 0; i < root.cleanupItems.length; ++i) {
                var it = root.cleanupItems[i]
                IsoCtl.deleteIsoVolume(it.poolName || "", it.volumeName || "")
            }
            root.cleanupItems = []
        }
    }

    function requestCleanup() {
        if (typeof IsoCtl === "undefined" || !IsoCtl)
            return
        var items = IsoCtl.cleanupCandidates(90)
        if (items.length === 0) {
            isoCleanupNotice.text = qsTr("没有满足条件的池内 ISO（90 天未使用）。")
            return
        }
        root.cleanupItems = items
        var labels = []
        for (var i = 0; i < items.length; ++i)
            labels.push(items[i].label || items[i].fileName || "")
        cleanupConfirm.message = qsTr("将删除 %1 个池内 ISO 卷，原始文件不受影响：\n%2")
                                     .arg(items.length).arg(labels.join("\n"))
        cleanupConfirm.open()
    }

    // ---- 扫描目录弹层（头部「扫描目录」按钮） ----
    Popup {
        id: dirPopover
        objectName: "isoScanDirPopover"
        parent: Overlay.overlay
        modal: false
        focus: true
        padding: 0
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        width: Math.min(396, parent ? parent.width - 24 : 396)
        height: popCol.implicitHeight
        onOpened: root.dirPopoverOpen = true
        onClosed: root.dirPopoverOpen = false

        background: Rectangle {
            color: Tokens.surface
            radius: Tokens.radiusLg
            border.width: 1
            border.color: Tokens.borderStrong
        }

        contentItem: ColumnLayout {
            id: popCol
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 14
                Layout.rightMargin: 10
                Layout.topMargin: 12
                spacing: 4
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        text: qsTr("扫描目录")
                        color: Tokens.textPrimary
                        font.pixelSize: Tokens.fontLabel
                        font.bold: true
                    }
                    Text {
                        Layout.fillWidth: true
                        text: qsTr("镜像库只显示这些目录第一层的 .iso 文件")
                        color: Tokens.textSecondary
                        font.pixelSize: Tokens.fontSmall
                        elide: Text.ElideRight
                    }
                }
                D.Button {
                    id: popCloseButton
                    objectName: "isoPopClose"
                    flat: true
                    iconName: "x"
                    iconSize: Tokens.iconMd
                    height: Tokens.controlHeightSm
                    leftPadding: 6
                    rightPadding: 6
                    Accessible.name: qsTr("关闭")
                    onClicked: dirPopover.close()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 14
                Layout.rightMargin: 14
                Layout.topMargin: 10
                spacing: 6

                Text {
                    objectName: "isoPopEmpty"
                    visible: root.scanDirStatus.length === 0
                    Layout.fillWidth: true
                    text: qsTr("还没有扫描目录。添加一个文件夹后，镜像库会立即显示其中的 .iso 文件。")
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                }
                Repeater {
                    model: root.scanDirStatus
                    delegate: ScanDirRow {
                        objectName: "isoPopDirRow_" + index
                        replaceObjectName: "isoPopDirReplace_" + index
                        removeObjectName: "isoPopDirRemove_" + index
                        compact: true
                        showNote: false
                        path: String(modelData.path || "")
                        dirExists: modelData.exists !== false
                        isoCount: Number(modelData.isoCount || 0)
                        actionsEnabled: root.pendingDirAction === ""
                        onReplaceRequested: root.beginReplaceScanDir(index)
                        onRemoveRequested: root.removeScanDirAt(index)
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 10
                Layout.preferredHeight: 1
                color: Tokens.border
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 14
                Layout.rightMargin: 10
                Layout.topMargin: 9
                Layout.bottomMargin: 11
                spacing: 6
                D.Button {
                    objectName: "isoPopAddDir"
                    text: qsTr("添加目录…")
                    iconName: "folder-plus"
                    iconSize: Tokens.iconMd
                    height: Tokens.controlHeightSm
                    leftPadding: 10
                    rightPadding: 10
                    enabled: root.pendingDirAction === ""
                    onClicked: root.beginAddScanDir()
                }
                Item { Layout.fillWidth: true }
                D.Button {
                    objectName: "isoPopOpenPrefs"
                    flat: true
                    text: qsTr("打开首选项 · ISO 库与下载")
                    height: Tokens.controlHeightSm
                    leftPadding: 7
                    rightPadding: 7
                    font.pixelSize: Tokens.fontSmall
                    onClicked: root.openPreferencesIso()
                }
            }
        }
    }

    // 页面级操作反馈（目录增删/选择、失效目录清理）
    OperationToast {
        id: isoToast
        objectName: "isoToast"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16
        z: 150
    }

    // deepin 文件管理器目录选择回调（ConfigCtl.browseDirectory）
    Connections {
        target: (typeof ConfigCtl !== "undefined") ? ConfigCtl : null
        function onDirectoryDialogSelected(path) { root.handlePickedDir(path) }
        function onDirectoryDialogRejected() {
            root.pendingDirAction = ""
            root.pendingReplaceIndex = -1
        }
        function onDirectoryDialogFailed(message) {
            root.pendingDirAction = ""
            root.pendingReplaceIndex = -1
            root.showToast(message ? String(message) : qsTr("无法打开 deepin 文件管理器。"), "danger")
        }
    }

}
