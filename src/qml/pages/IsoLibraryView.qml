// ISO 镜像库工具标签（【分配】§3.9 / 设计图场景 9）：
// 头部动作（导入 ISO…/下载镜像…/刷新）+ 左侧分类 chips/搜索/排序 + 镜像列表 + 右侧详情
// （路径/来源/修改时间/SHA-256）+ 操作（插入到虚拟机…/弹出光驱/收藏/导入到池/清理未用）。
// 数据来自 IsoCtl（IsoController）；MediaPickerPopup 与 IsoImportDialog 为公共弹层。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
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
        anchors.margins: Tokens.spacing(4)
        spacing: Tokens.spacing(3)

        PageHeader {
            Layout.fillWidth: true
            title: qsTr("ISO 镜像库")
            subtitle: qsTr("扫描目录与存储池中的安装镜像；支持本地导入与镜像源下载")
            actions: [
                D.Button {
                    objectName: "isoImportButton"
                    text: qsTr("导入 ISO…")
                    onClicked: importDialog.openFor("import", "")
                },
                D.Button {
                    objectName: "isoDownloadButton"
                    text: qsTr("下载镜像…")
                    enabled: !(typeof IsoCtl !== "undefined" && IsoCtl && IsoCtl.downloading)
                    onClicked: importDialog.openFor("download", "")
                },
                D.Button {
                    objectName: "isoRefreshButton"
                    text: qsTr("刷新")
                    onClicked: if (IsoCtl) IsoCtl.refresh()
                }
            ]
        }

        // 进度/取消条（导入/下载中）
        Rectangle {
            objectName: "isoProgressBanner"
            Layout.fillWidth: true
            visible: (typeof IsoCtl !== "undefined" && IsoCtl)
                     && (IsoCtl.importing || IsoCtl.downloading)
            implicitHeight: 38
            radius: Tokens.radius(8)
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
                    font.pixelSize: 12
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
                    onClicked: if (IsoCtl) IsoCtl.cancelDownload()
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Tokens.spacing(3)

            // ---- 左侧：chips + 搜索/排序 + 镜像列表 ----
            Rectangle {
                Layout.preferredWidth: 400
                Layout.fillHeight: true
                radius: Tokens.radius(12)
                color: Tokens.surface
                border.color: Tokens.surface3
                border.width: 1

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Tokens.spacing(3)
                    spacing: Tokens.spacing(2)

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
                            Layout.preferredWidth: 118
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
                        clip: true
                        spacing: Tokens.spacing(1)
                        model: root.entries
                        delegate: Rectangle {
                            objectName: "isoEntry_" + index
                            width: ListView.view ? ListView.view.width : 0
                            height: 56
                            radius: Tokens.radius(8)
                            property string fileName: modelData.fileName || ""
                            property string path: modelData.path || ""
                            color: (typeof IsoCtl !== "undefined" && IsoCtl
                                    && IsoCtl.selectedPath === modelData.path)
                                   ? Tokens.surface3
                                   : (entryMouse.containsMouse ? Tokens.surface2 : "transparent")

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Tokens.spacing(2)
                                anchors.rightMargin: Tokens.spacing(2)
                                spacing: Tokens.spacing(2)
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        objectName: "isoEntryName"
                                        Layout.fillWidth: true
                                        text: modelData.fileName || ""
                                        color: Tokens.textPrimary
                                        font.pixelSize: 13
                                        font.bold: true
                                        elide: Text.ElideMiddle
                                    }
                                    Text {
                                        objectName: "isoEntrySub"
                                        Layout.fillWidth: true
                                        text: (modelData.sizeText || "")
                                              + " · " + root.categoryText(modelData.category)
                                              + (modelData.mounted ? " · " + qsTr("已挂载") : "")
                                        color: Tokens.textTertiary
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
                                }
                                Text {
                                    objectName: "isoEntryStar"
                                    visible: modelData.favorite === true
                                    text: "★"
                                    color: Tokens.warning
                                    font.pixelSize: 13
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
                    Text {
                        objectName: "isoEmptyText"
                        visible: root.entries.length === 0
                        Layout.fillWidth: true
                        text: {
                            if (typeof IsoCtl === "undefined" || !IsoCtl)
                                return ""
                            return IsoCtl.loaded ? qsTr("未找到 ISO 镜像；可使用「导入 ISO…」或将镜像放入扫描目录")
                                                 : qsTr("正在扫描 ISO 目录…")
                        }
                        color: Tokens.textTertiary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }
                }
            }

            // ---- 右侧：详情 + 操作 ----
            Rectangle {
                objectName: "isoDetailPane"
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: Tokens.radius(12)
                color: Tokens.surface
                border.color: Tokens.surface3
                border.width: 1

                EmptyState {
                    objectName: "isoDetailEmpty"
                    anchors.fill: parent
                    visible: !root.hasSelection
                    message: qsTr("请选择左侧镜像查看详情")
                }

                ScrollView {
                    id: detailScroll
                    objectName: "isoDetailScroll"
                    anchors.fill: parent
                    anchors.margins: Tokens.spacing(4)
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
                                text: root.selected.fileName || ""
                                color: Tokens.textPrimary
                                font.pixelSize: 18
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
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }

                        FormGrid {
                            FieldRow {
                                label: qsTr("文件路径")
                                Text {
                                    objectName: "isoDetailPath"
                                    Layout.fillWidth: true
                                    text: root.selected.path || ""
                                    color: Tokens.textPrimary
                                    font.pixelSize: 12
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
                                    font.pixelSize: 13
                                }
                            }
                            FieldRow {
                                label: qsTr("最近使用")
                                Text {
                                    objectName: "isoDetailLastUsed"
                                    Layout.fillWidth: true
                                    text: root.selected.lastUsedText || "-"
                                    color: Tokens.textPrimary
                                    font.pixelSize: 13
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
                                        font.pixelSize: 12
                                        elide: Text.ElideMiddle
                                    }
                                    D.Button {
                                        objectName: "isoShaButton"
                                        text: qsTr("计算 SHA-256")
                                        enabled: typeof IsoCtl !== "undefined" && IsoCtl
                                                 && IsoCtl.sha256State !== "working"
                                        onClicked: if (IsoCtl) IsoCtl.computeSha256()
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
                            font.pixelSize: 12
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

        // 状态反馈
        Text {
            objectName: "isoStatus"
            Layout.fillWidth: true
            visible: text !== ""
            text: (typeof IsoCtl !== "undefined" && IsoCtl) ? IsoCtl.statusMessage : ""
            color: Tokens.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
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
}
