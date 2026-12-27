// CD/DVD 页 · ISO 镜像库选择弹层（窗口内模态）：搜索 + 单选 + 当前已挂载禁选。
// 选中后只发 isoChosen 信号，由 CdromSection 进入「准备挂载」确认，不直接挂载。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "."

Popup {
    id: root
    objectName: "cdromLibraryDialog"
    parent: Overlay.overlay
    modal: true
    focus: true
    visible: false
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    width: Math.min(510, parent ? parent.width - 40 : 510)
    // 高度随可见条目数收敛（2~6 行），只有一条镜像时不再留出大片空白；空搜索保留空态高度。
    height: Math.min(parent ? parent.height - 40 : 500,
                     182 + Math.max(2, Math.min(6, root.filteredEntries.length)) * 54)
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0

    property var entries: []
    property string mountedPath: ""
    property string initialPath: ""
    property string query: ""
    property string selectedPath: ""
    signal isoChosen(string path, string fileName, string sizeText, string source)

    readonly property var allEntries: {
        var src = root.entries || []
        var out = []
        for (var i = 0; i < src.length; ++i)
            out.push(src[i])
        out.sort(function(a, b) {
            var an = String(a.fileName || "").toLowerCase()
            var bn = String(b.fileName || "").toLowerCase()
            if (an < bn) return -1
            if (an > bn) return 1
            return String(a.path || "").localeCompare(String(b.path || ""))
        })
        return out
    }
    readonly property var filteredEntries: {
        var list = root.allEntries
        var q = root.query.trim().toLowerCase()
        if (q === "")
            return list
        var out = []
        for (var i = 0; i < list.length; ++i) {
            var e = list[i]
            var hay = (String(e.fileName || "") + " " + String(e.path || "")
                       + " " + String(e.source || "")).toLowerCase()
            if (hay.indexOf(q) >= 0)
                out.push(e)
        }
        return out
    }
    readonly property bool canConfirm: {
        if (root.selectedPath === "" || root.selectedPath === root.mountedPath)
            return false
        var list = root.filteredEntries
        for (var i = 0; i < list.length; ++i) {
            if (String(list[i].path || "") === root.selectedPath)
                return true
        }
        return false
    }

    function shortPath(path) {
        var parts = String(path || "").split("/").filter(function(s) { return s.length > 0 })
        if (parts.length <= 3)
            return String(path || "")
        return "…/" + parts.slice(-3).join("/")
    }

    function ensureSelection() {
        var list = root.filteredEntries || []
        var valid = false
        for (var i = 0; i < list.length; ++i) {
            if (String(list[i].path || "") === root.selectedPath
                    && root.selectedPath !== root.mountedPath) {
                valid = true
                break
            }
        }
        if (valid)
            return
        var next = ""
        for (var j = 0; j < list.length; ++j) {
            var p = String(list[j].path || "")
            if (p !== "" && p !== root.mountedPath) {
                next = p
                break
            }
        }
        root.selectedPath = next
    }

    function openFor(initial) {
        root.query = ""
        searchInput.text = ""
        root.selectedPath = ""
        root.initialPath = initial || ""
        if (root.initialPath !== "" && root.initialPath !== root.mountedPath) {
            var list = root.allEntries
            for (var i = 0; i < list.length; ++i) {
                if (String(list[i].path || "") === root.initialPath) {
                    root.selectedPath = root.initialPath
                    break
                }
            }
        }
        root.visible = true
        root.ensureSelection()
        Qt.callLater(function() { if (searchInput) searchInput.forceActiveFocus() })
    }

    function chooseSelected() {
        if (!root.canConfirm)
            return
        var list = root.filteredEntries || []
        for (var i = 0; i < list.length; ++i) {
            var e = list[i]
            if (String(e.path || "") === root.selectedPath) {
                root.isoChosen(String(e.path || ""), String(e.fileName || ""),
                               String(e.sizeText || ""), String(e.source || ""))
                root.close()
                return
            }
        }
    }

    onClosed: {
        searchInput.text = ""
        root.query = ""
    }
    onFilteredEntriesChanged: root.ensureSelection()
    onEntriesChanged: root.ensureSelection()

    Overlay.modal: Rectangle { color: Tokens.scrim }

    background: Rectangle {
        color: Tokens.surface
        radius: Tokens.radiusLg
        border.width: 1
        border.color: Tokens.border
    }

    contentItem: ColumnLayout {
        spacing: 0

        // 标题
        Item {
            Layout.fillWidth: true
            implicitHeight: titleColumn.implicitHeight + 28
            ColumnLayout {
                id: titleColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 18
                anchors.rightMargin: 12
                anchors.topMargin: 15
                spacing: 2
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text {
                            objectName: "cdromLibraryTitle"
                            text: qsTr("ISO 镜像库")
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontSubtitle
                            font.bold: true
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("选择要挂载的镜像，选中后回到设置页确认。")
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontSmall
                            elide: Text.ElideRight
                        }
                    }
                    D.Button {
                        objectName: "cdromLibraryClose"
                        flat: true
                        iconName: "x"
                        iconSize: Tokens.iconMd
                        leftPadding: 7
                        rightPadding: 7
                        Accessible.name: qsTr("关闭")
                        onClicked: root.close()
                    }
                }
            }
        }

        // 搜索
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.rightMargin: 18
            Layout.preferredHeight: Tokens.controlHeightMd + 2
            radius: Tokens.radiusMd
            color: Tokens.surface2
            border.width: 1
            border.color: searchInput.activeFocus ? Tokens.brand : Tokens.border

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 5
                spacing: 6
                Icon {
                    name: "search"
                    size: Tokens.iconMd
                    color: Tokens.textTertiary
                }
                TextInput {
                    id: searchInput
                    objectName: "cdromLibrarySearch"
                    Layout.fillWidth: true
                    color: Tokens.textPrimary
                    selectionColor: Tokens.brand
                    selectedTextColor: Tokens.inverseText
                    font.pixelSize: Tokens.fontLabel
                    clip: true
                    selectByMouse: true
                    verticalAlignment: TextInput.AlignVCenter
                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("搜索镜像名称或路径")
                    onTextChanged: root.query = text
                    Keys.onEscapePressed: root.close()
                    Keys.onReturnPressed: root.chooseSelected()
                    Keys.onEnterPressed: root.chooseSelected()
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: searchInput.text.length === 0
                        text: qsTr("搜索镜像名称或路径")
                        color: Tokens.textTertiary
                        font.pixelSize: Tokens.fontLabel
                    }
                }
                D.Button {
                    objectName: "cdromLibrarySearchClear"
                    visible: searchInput.text.length > 0
                    flat: true
                    iconName: "x"
                    iconSize: Tokens.iconSm
                    height: Tokens.controlHeightSm
                    leftPadding: 5
                    rightPadding: 5
                    Accessible.name: qsTr("清除搜索")
                    onClicked: {
                        searchInput.text = ""
                        searchInput.forceActiveFocus()
                    }
                }
            }
        }

        // 列表
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.topMargin: 9
            Layout.bottomMargin: 9

            ListView {
                id: listView
                objectName: "cdromLibraryList"
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                clip: true
                spacing: 2
                model: root.filteredEntries
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                delegate: Rectangle {
                    id: row
                    readonly property bool isCurrent: root.mountedPath !== ""
                                                      && String(modelData.path || "") === root.mountedPath
                    readonly property bool isSelected: !isCurrent
                                                       && String(modelData.path || "") === root.selectedPath

                    objectName: "cdromLibraryRow_" + index
                    width: listView.width
                    height: 52
                    enabled: !isCurrent
                    radius: Tokens.radiusMd
                    color: isSelected && rowMouse.containsMouse ? Tokens.selectedBgHover
                         : (isSelected ? Tokens.selectedBg
                            : (isCurrent ? Tokens.surface2
                               : (rowMouse.containsMouse ? Tokens.surface2 : "transparent")))
                    border.width: isSelected ? 1 : 0
                    border.color: Tokens.selectedBorder
                    activeFocusOnTab: !isCurrent
                    Accessible.role: Accessible.ListItem
                    Accessible.name: String(modelData.fileName || "")
                    Accessible.checked: isSelected
                    signal clicked()
                    onClicked: root.selectedPath = String(modelData.path || "")
                    Keys.onReturnPressed: if (!isCurrent) {
                        row.clicked()
                        root.chooseSelected()
                    }
                    Keys.onEnterPressed: if (!isCurrent) {
                        row.clicked()
                        root.chooseSelected()
                    }
                    Keys.onSpacePressed: if (!isCurrent)
                        row.clicked()

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 9
                        anchors.rightMargin: 9
                        spacing: 9

                        Rectangle {
                            Layout.preferredWidth: 34
                            Layout.preferredHeight: 34
                            Layout.alignment: Qt.AlignVCenter
                            radius: Tokens.radiusMd
                            color: row.isSelected ? Tokens.surface : Tokens.surface2
                            border.width: 1
                            border.color: row.isSelected ? Tokens.selectedBorder : Tokens.border
                            Icon {
                                anchors.centerIn: parent
                                name: "disc"
                                size: Tokens.iconLg
                                color: row.isSelected ? Tokens.brand : Tokens.textSecondary
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 1
                            Text {
                                Layout.fillWidth: true
                                text: String(modelData.fileName || "")
                                color: row.isCurrent ? Tokens.textSecondary : Tokens.textPrimary
                                font.pixelSize: Tokens.fontLabel
                                font.bold: row.isSelected
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.fillWidth: true
                                text: root.shortPath(modelData.path || "")
                                color: Tokens.textTertiary
                                font.pixelSize: Tokens.fontCaption
                                elide: Text.ElideMiddle
                            }
                        }

                        Text {
                            Layout.alignment: Qt.AlignVCenter
                            text: String(modelData.sizeText || "")
                            color: Tokens.textTertiary
                            font.pixelSize: Tokens.fontCaption
                        }

                        Rectangle {
                            visible: row.isCurrent
                            Layout.preferredWidth: currentLabel.implicitWidth + 14
                            Layout.preferredHeight: 20
                            Layout.alignment: Qt.AlignVCenter
                            radius: 10
                            color: Tokens.successBg
                            border.width: 1
                            border.color: Tokens.successBg
                            Text {
                                id: currentLabel
                                anchors.centerIn: parent
                                text: qsTr("当前已挂载")
                                color: Tokens.success
                                font.pixelSize: Tokens.fontCaption
                            }
                        }
                        Rectangle {
                            visible: !row.isCurrent
                            Layout.preferredWidth: 18
                            Layout.preferredHeight: 18
                            Layout.alignment: Qt.AlignVCenter
                            radius: 9
                            color: row.isSelected ? Tokens.brand : "transparent"
                            border.width: 1
                            border.color: row.isSelected ? Tokens.brand : Tokens.borderStrong
                            Icon {
                                anchors.centerIn: parent
                                visible: row.isSelected
                                name: "check"
                                size: Tokens.iconXs
                                color: Tokens.inverseText
                            }
                        }
                    }

                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -Tokens.focusRingWidth
                        radius: row.radius + Tokens.focusRingWidth
                        color: "transparent"
                        border.width: Tokens.focusRingWidth
                        border.color: Tokens.focusRing
                        visible: row.activeFocus
                        z: 5
                    }

                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: row.isCurrent ? Qt.ArrowCursor : Qt.PointingHandCursor
                        onClicked: {
                            if (!row.isCurrent)
                                row.clicked()
                        }
                        onDoubleClicked: {
                            if (!row.isCurrent) {
                                row.clicked()
                                root.chooseSelected()
                            }
                        }
                    }
                }
            }

            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(parent.width - 40, 360)
                spacing: 4
                visible: root.filteredEntries.length === 0
                Icon {
                    Layout.alignment: Qt.AlignHCenter
                    name: root.allEntries.length === 0 ? "disc" : "search"
                    size: Tokens.iconHero
                    color: Tokens.textTertiary
                }
                Text {
                    objectName: "cdromLibraryEmptyTitle"
                    Layout.alignment: Qt.AlignHCenter
                    text: root.allEntries.length === 0 ? qsTr("ISO 镜像库暂无镜像")
                                                       : qsTr("没有匹配的镜像")
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontLabel
                    font.bold: true
                }
                Text {
                    Layout.fillWidth: true
                    text: root.allEntries.length === 0
                          ? qsTr("请先在 ISO 镜像库导入镜像或配置扫描目录。")
                          : qsTr("换个关键词，或清除搜索查看全部镜像。")
                    color: Tokens.textTertiary
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                }
            }
        }

        // 底栏
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Tokens.border
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 48
            color: "transparent"
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 12
                spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 5
                    Icon {
                        name: "info"
                        size: Tokens.iconSm
                        color: Tokens.textTertiary
                    }
                    Text {
                        Layout.fillWidth: true
                        text: qsTr("选择后回到设置页确认挂载")
                        color: Tokens.textTertiary
                        font.pixelSize: Tokens.fontCaption
                        elide: Text.ElideRight
                    }
                }
                D.Button {
                    objectName: "cdromLibraryCancel"
                    text: qsTr("取消")
                    flat: true
                    height: Tokens.controlHeightSm
                    leftPadding: 9
                    rightPadding: 9
                    onClicked: root.close()
                }
                D.Button {
                    objectName: "cdromLibraryConfirm"
                    text: qsTr("选择此镜像")
                    highlighted: true
                    height: Tokens.controlHeightSm
                    leftPadding: 12
                    rightPadding: 12
                    enabled: root.canConfirm
                    onClicked: root.chooseSelected()
                }
            }
        }
    }
}
