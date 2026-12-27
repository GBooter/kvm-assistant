// ISO 安装/更换介质选择面板：本地浏览 + 拖拽 + 内联 ISO 库列表 + QEMU 只读授权提示。
// 规则：浏览/拖入的本地文件仅用于本次，不加入 ISO 库、不记录最近使用。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "."

Item {
    id: root
    // 高度完全由内容决定（ColumnLayout 自然隐式高度），不强制占满父项：
    // 嵌在固定高度弹层时，由外层滚动区/布局负责压缩列表区，避免底部按钮被顶出或重叠。
    implicitHeight: mainCol.implicitHeight
    implicitWidth: 320
    clip: true

    property string namePrefix: ""
    property string selectedPath: ""
    property string selectedSourceLabel: qsTr("本地文件")
    property string selectedSizeText: ""
    property string selectedOsText: ""
    property bool selectedIsLibrary: false
    property bool laterSelected: false
    property var entries: []
    property int libraryHeight: 176
    property bool showPermissionPrompt: false
    property bool granting: false
    property bool grantRequiresAdmin: false
    property string permissionMessage: ""
    property string permissionSummary: ""
    property string permissionError: ""
    property string dropErrorText: ""
    property string searchPlaceholder: qsTr("搜索 ISO 文件名或来源…")

    signal librarySelected(string path)
    signal localSelected(string path)
    signal clearRequested()
    signal grantRequested()

    readonly property var filteredEntries: {
        var q = searchField.text.trim().toLowerCase()
        var list = root.entries || []
        if (q === "")
            return list
        var out = []
        for (var i = 0; i < list.length; ++i) {
            var e = list[i]
            var hay = ((e.fileName || "") + " " + (e.path || "") + " " + (e.source || "")).toLowerCase()
            if (hay.indexOf(q) >= 0)
                out.push(e)
        }
        return out
    }

    function urlToPath(u) {
        var s = String(u)
        if (s.indexOf("file://") === 0)
            s = s.substring(7)
        try {
            return decodeURIComponent(s)
        } catch (e) {
            return s
        }
    }

    // deepin 系统文件选择器回调（ConfigCtl.browseLocalFile → dde-file-dialog）。
    // browsePending 守卫：仅本面板发起的浏览才接收选中结果，避免多处面板互相串扰。
    property bool browsePending: false

    function openBrowse() {
        var start = (typeof Settings !== "undefined" && Settings) ? Settings.isoStartDir() : ""
        var filters = [qsTr("ISO 镜像 (*.iso)"), qsTr("所有文件 (*)")]
        browsePending = true
        ConfigCtl.browseLocalFile(qsTr("选择 ISO 镜像"), start, filters, root.selectedPath)
    }

    function acceptLocalPath(path) {
        if (!path)
            return
        root.dropErrorText = ""
        root.localSelected(path)
    }

    function handleDrop(drop) {
        if (typeof IsoCtl !== "undefined" && IsoCtl) {
            var res = IsoCtl.inspectIsoDrop(drop.urls)
            if (res && res.ok) {
                root.dropErrorText = ""
                root.localSelected(res.path)
            } else {
                root.dropErrorText = (res && res.error) ? res.error : qsTr("无法识别拖入的文件")
            }
        } else {
            var url = drop.urls && drop.urls.length > 0 ? drop.urls[0] : ""
            var path = root.urlToPath(url)
            if (path.toLowerCase().slice(-4) !== ".iso") {
                root.dropErrorText = qsTr("仅支持 .iso 镜像文件")
                return
            }
            root.dropErrorText = ""
            root.localSelected(path)
        }
    }

    Connections {
        target: (typeof ConfigCtl !== "undefined") ? ConfigCtl : null
        function onLocalFileDialogSelected(path) {
            if (!root.browsePending)
                return
            root.browsePending = false
            root.acceptLocalPath(String(path || ""))
            if (typeof Settings !== "undefined" && Settings) {
                var p = String(path || "")
                var idx = p.lastIndexOf("/")
                if (idx > 0)
                    Settings.applyIsoDirectory(p.substring(0, idx))
            }
        }
        function onLocalFileDialogRejected() {
            root.browsePending = false
        }
        function onLocalFileDialogFailed(message) {
            root.browsePending = false
            root.dropErrorText = message ? String(message) : qsTr("无法打开 deepin 文件选择器。")
        }
    }

    // 整个面板接受拖拽（选中卡片后也可直接拖入新文件替换）。
    DropArea {
        id: dropArea
        anchors.fill: parent
        onDropped: function(drop) { root.handleDrop(drop) }
    }

    ColumnLayout {
        id: mainCol
        // 关键修复：不再写死 height: parent.height（原实现让主列强行占满父高，
        // 内容超出时把底部子项挤到父项之外，与空态/搜索行重叠）。
        // 改为 anchors.fill：父项高度 = 内容自然高度时即自然排版；父项被压小时
        // 由布局按最小高度压缩列表区，绝不溢出。
        anchors.fill: parent
        spacing: Tokens.spacing(2)

        // 已选介质卡片；未选择时显示拖拽区。
        Rectangle {
            objectName: root.namePrefix + "mediaSelectedCard"
            visible: root.selectedPath !== "" && !root.laterSelected
            Layout.fillWidth: true
            Layout.preferredHeight: visible ? 72 : 0
            Layout.minimumHeight: visible ? 72 : 0
            radius: Tokens.radiusMd
            color: Tokens.surface2
            border.color: Tokens.border
            border.width: 1
            clip: true

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 12
                spacing: 12
                Rectangle {
                    width: 38; height: 38; radius: Tokens.radiusMd
                    color: Tokens.brandWeak
                    Icon { anchors.centerIn: parent; name: "disc"; size: Tokens.iconXl; color: Tokens.brand }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Text {
                            objectName: root.namePrefix + "mediaSelectedName"
                            Layout.fillWidth: true
                            text: root.selectedPath !== "" ? root.selectedPath.split("/").pop() : ""
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontBody
                            font.bold: true
                            elide: Text.ElideMiddle
                        }
                        Rectangle {
                            visible: root.selectedSourceLabel !== ""
                            implicitWidth: sourceTag.implicitWidth + 14
                            implicitHeight: 20
                            radius: Tokens.radiusSm
                            color: root.selectedIsLibrary ? Tokens.brandWeak : Tokens.warningBg
                            Text {
                                id: sourceTag
                                anchors.centerIn: parent
                                text: root.selectedSourceLabel
                                color: root.selectedIsLibrary ? Tokens.brandText : Tokens.warning
                                font.pixelSize: Tokens.fontSmall
                            }
                        }
                    }
                    Text {
                        objectName: root.namePrefix + "mediaSelectedMeta"
                        Layout.fillWidth: true
                        text: {
                            var parts = []
                            if (root.selectedSizeText !== "")
                                parts.push(root.selectedSizeText)
                            if (root.selectedOsText !== "")
                                parts.push(root.selectedOsText)
                            parts.push(root.selectedPath)
                            return parts.join("  ·  ")
                        }
                        color: Tokens.textSecondary
                        font.pixelSize: Tokens.fontSmall
                        elide: Text.ElideMiddle
                    }
                }
                D.Button {
                    objectName: root.namePrefix + "mediaRemoveButton"
                    text: qsTr("移除")
                    height: Tokens.controlHeightSm
                    onClicked: root.clearRequested()
                }
            }
        }

        Rectangle {
            objectName: root.namePrefix + "mediaDropZone"
            visible: root.selectedPath === "" && !root.laterSelected
            Layout.fillWidth: true
            Layout.preferredHeight: visible ? 136 : 0
            Layout.minimumHeight: visible ? 96 : 0
            radius: Tokens.radiusMd
            color: dropArea.containsDrag ? Tokens.active : Tokens.surface2
            border.color: dropArea.containsDrag ? Tokens.brand : Tokens.borderStrong
            border.width: 1
            clip: true

            ColumnLayout {
                anchors.centerIn: parent
                width: parent.width - 32
                spacing: 7
                Icon {
                    Layout.alignment: Qt.AlignHCenter
                    name: "import"
                    size: Tokens.iconHero
                    color: dropArea.containsDrag ? Tokens.brand : Tokens.textSecondary
                }
                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("拖拽 ISO 文件到此处，或点击浏览本地文件")
                    color: Tokens.textPrimary
                    font.pixelSize: Tokens.fontBody
                    font.bold: true
                }
                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("仅用于本次，不加入 ISO 库；也可直接从下方 ISO 库选择")
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontSmall
                }
                D.Button {
                    objectName: root.namePrefix + "mediaBrowseButton"
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("浏览文件…")
                    iconName: "folder"
                    highlighted: true
                    height: Tokens.controlHeightSm
                    onClicked: root.openBrowse()
                }
            }
        }

        Text {
            objectName: root.namePrefix + "mediaDropError"
            visible: root.dropErrorText !== ""
            Layout.fillWidth: true
            text: root.dropErrorText
            color: Tokens.danger
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
        }

        // QEMU 不可读时的最小只读授权提示。
        Rectangle {
            objectName: root.namePrefix + "mediaPermissionPrompt"
            visible: root.showPermissionPrompt
            Layout.fillWidth: true
            Layout.preferredHeight: visible ? permCol.implicitHeight + 24 : 0
            radius: Tokens.radiusMd
            color: root.permissionError !== "" ? Tokens.dangerBg : Tokens.warningBg
            border.color: root.permissionError !== "" ? Tokens.danger : Tokens.warning
            border.width: 1

            ColumnLayout {
                id: permCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 12
                spacing: 6
                Text {
                    objectName: root.namePrefix + "mediaPermissionText"
                    Layout.fillWidth: true
                    text: root.permissionMessage
                    color: Tokens.textPrimary
                    font.pixelSize: Tokens.fontLabel
                    font.bold: true
                    wrapMode: Text.Wrap
                }
                Text {
                    objectName: root.namePrefix + "mediaPermissionSummary"
                    visible: text !== ""
                    Layout.fillWidth: true
                    text: root.permissionSummary
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                    lineHeight: 1.15
                }
                Text {
                    Layout.fillWidth: true
                    text: qsTr("仅授予 QEMU 用户只读权限，不复制文件，不加入 ISO 库。")
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                }
                Text {
                    objectName: root.namePrefix + "mediaPermissionError"
                    visible: root.permissionError !== ""
                    Layout.fillWidth: true
                    text: root.permissionError
                    color: Tokens.danger
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                }
                RowLayout {
                    spacing: 8
                    D.Button {
                        objectName: root.namePrefix + "mediaGrantButton"
                        text: root.granting ? qsTr("正在申请授权…")
                                            : (root.grantRequiresAdmin
                                               ? qsTr("允许 QEMU 读取此文件（需管理员授权）")
                                               : qsTr("允许 QEMU 读取此文件"))
                        highlighted: true
                        height: Tokens.controlHeightSm
                        enabled: !root.granting
                        onClicked: root.grantRequested()
                    }
                    Text {
                        visible: root.grantRequiresAdmin && !root.granting
                        text: qsTr("将弹出系统授权窗口")
                        color: Tokens.textSecondary
                        font.pixelSize: Tokens.fontSmall
                    }
                }
            }
        }

        // ISO 库列表（只展示库中已有镜像；本地浏览文件不会出现在这里）。
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Text {
                text: qsTr("从 ISO 库选择")
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontBody
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                text: qsTr("仅显示库中已有镜像 · 单击即可选用")
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontSmall
                elide: Text.ElideRight
            }
            TextField {
                id: searchField
                objectName: root.namePrefix + "mediaSearch"
                Accessible.name: root.searchPlaceholder
                Layout.preferredWidth: 180
                Layout.minimumWidth: 110
                Layout.maximumWidth: 220
                height: 30
                placeholderText: root.searchPlaceholder
                placeholderTextColor: Tokens.textTertiary
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontLabel
                selectByMouse: true
                verticalAlignment: TextInput.AlignVCenter
                leftPadding: 10; rightPadding: 10
                background: Rectangle {
                    radius: Tokens.radiusSm
                    color: Tokens.surface
                    border.color: searchField.activeFocus ? Tokens.brand : Tokens.border
                    border.width: 1
                }
            }
        }

        Rectangle {
            objectName: root.namePrefix + "mediaIsoListBox"
            Layout.fillWidth: true
            Layout.preferredHeight: root.libraryHeight
            // 列表是唯一可收缩的区域：空间不足时压缩列表而不是把底部按钮/其他块挤出。
            Layout.minimumHeight: 48
            Layout.fillHeight: true
            radius: Tokens.radiusMd
            color: Tokens.surface
            border.color: Tokens.border
            border.width: 1
            clip: true

            ListView {
                id: mediaList
                objectName: root.namePrefix + "mediaIsoList"
                anchors.fill: parent
                anchors.margins: 4
                clip: true
                spacing: 2
                model: root.filteredEntries
                delegate: Rectangle {
                    objectName: root.namePrefix + "mediaIso_" + index
                    width: ListView.view ? ListView.view.width : 0
                    height: 44
                    radius: Tokens.radiusSm
                    color: {
                        var p = modelData.path || ""
                        if (root.selectedPath === p)
                            return Tokens.selectedBg
                        return rowMouse.pressed ? Tokens.pressed
                             : (rowMouse.containsMouse ? Tokens.hover : "transparent")
                    }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 10
                        Icon {
                            name: "disc"
                            size: Tokens.iconLg
                            color: root.selectedPath === (modelData.path || "") ? Tokens.brand : Tokens.textSecondary
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Text {
                                Layout.fillWidth: true
                                text: modelData.fileName || ""
                                color: Tokens.textPrimary
                                font.pixelSize: Tokens.fontLabel
                                font.bold: root.selectedPath === (modelData.path || "")
                                elide: Text.ElideMiddle
                            }
                            Text {
                                Layout.fillWidth: true
                                text: (modelData.source || qsTr("ISO 库")) + "  ·  "
                                      + (modelData.sizeText || "") + "  ·  " + (modelData.path || "")
                                color: Tokens.textSecondary
                                font.pixelSize: Tokens.fontSmall
                                elide: Text.ElideMiddle
                            }
                        }
                        Text {
                            text: modelData.mounted ? qsTr("已挂载") : ""
                            color: Tokens.success
                            font.pixelSize: Tokens.fontSmall
                        }
                    }
                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.librarySelected(modelData.path || "")
                    }
                }
                Text {
                    objectName: root.namePrefix + "mediaIsoEmpty"
                    anchors.centerIn: parent
                    visible: root.filteredEntries.length === 0
                    text: searchField.text.trim() !== "" ? qsTr("未找到匹配的 ISO 镜像")
                                                         : qsTr("ISO 库中暂无镜像；可点击“浏览文件…”选择本地 ISO")
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontLabel
                }
            }
        }
    }
}
