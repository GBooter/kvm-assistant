// 左侧库（对齐设计稿）：标题(含折叠箭头) + 搜索 + 本机→文件夹→VM 树(图标/状态) + 右键菜单 + 底部工具入口
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Window 2.15
import "dtk" as D
import "components"

Rectangle {
    id: root
    objectName: "libraryPanel"
    color: Tokens.sidebar
    visible: Shell ? Shell.libraryVisible : true
    width: (Shell && Shell.libraryWidth) ? Shell.libraryWidth : 252
    // 右键菜单可越过库右边界显示在指针右下方，根项不裁剪弹层。
    clip: false
    readonly property var hostWindow: Window.window

    property var groups: (Shell && Shell.vmGroups) ? Shell.vmGroups : fallbackGroups
    property string filter: (Shell && Shell.libraryFilter) ? Shell.libraryFilter : ""
    property string activeFolder: (typeof Vm !== "undefined" && Vm) ? Vm.activeFolder : ""

    readonly property var fallbackGroups: [
        { kind: "machine", isGroup: true, depth: 0, special: "all", folder: "", label: "" },
        { kind: "folder",  isGroup: true, depth: 1, special: "all", folder: "__all__", label: "" }
    ]

    signal contextMenuRequested(var node)
    signal confirmRequested(string actionId, string message)

    Rectangle {
        anchors.right: parent.right
        width: 1; height: parent.height
        color: Tokens.border
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 库标题 + 折叠箭头（与查看菜单共用 toggleLibrary）
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            Layout.leftMargin: 12
            Layout.rightMargin: 8
            spacing: 4
            Text {
                objectName: "libraryTitle"
                text: qsTr("库")
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontLabel
                font.bold: true
                font.letterSpacing: 1.2
                Layout.fillWidth: true
            }
            Text {
                text: "LIBRARY"
                color: Tokens.textTertiary
                font.pixelSize: Tokens.fontMicro
                font.letterSpacing: 1
            }
            Item {
                objectName: "libraryCollapse"
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
                signal clicked()
                onClicked: if (Shell) Shell.toggleLibrary()
                Rectangle {
                    anchors.fill: parent
                    radius: Tokens.radiusSm
                    color: collapseMouse.pressed ? Tokens.pressed
                           : (collapseMouse.containsMouse ? Tokens.hover : "transparent")
                }
                Icon {
                    anchors.centerIn: parent
                    name: "chev"
                    rotation: 180
                    size: Tokens.iconMd
                    color: Tokens.textSecondary
                }
                MouseArea {
                    id: collapseMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: parent.clicked()
                }
            }
        }

        SearchBox {
            objectName: "librarySearch"
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            Layout.preferredHeight: Tokens.controlHeightSm
            Layout.bottomMargin: 4
            onTextChanged: if (Shell) Shell.setLibraryFilter(text)
        }

        // 树：本机（根）→ 智能分组/文件夹（可独立展开收起）→ VM（图标 + 状态点/状态文字）
        Item {
            id: treeArea
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.topMargin: 4

            ListView {
                id: tree
                objectName: "libraryTree"
                anchors.fill: parent
                clip: true
                model: root.groups
                boundsBehavior: Flickable.StopAtBounds
                delegate: Item {
                    id: rowItem
                    objectName: modelData.kind === "vm"
                        ? ("libVm_" + ((modelData.parentFolder && modelData.parentFolder !== "__all__")
                            ? (modelData.parentFolder + "_") : "")
                            + (modelData.domain || ""))
                        : (modelData.kind === "placeholder"
                            ? ("libEmpty_" + (modelData.parentFolder || ""))
                            : ("libNode_" + (modelData.kind || "") + "_" + (modelData.folder || modelData.special || "")))
                    width: tree.width
                    height: 28
                    visible: rowItem.rowVisible
                    property bool isVm: modelData.kind === "vm"
                    property bool isFolder: modelData.kind === "folder"
                    property bool isPlaceholder: modelData.kind === "placeholder"
                    property bool rowVisible: {
                        if (modelData.kind === "vm")
                            return root.matchesFilter(modelData.label || "")
                        if (modelData.kind === "placeholder")
                            return root.filter === ""
                        return true
                    }
                    property bool hovered: vmMouse.containsMouse && !rowItem.isPlaceholder
                    property bool selected: rowItem.isVm && Shell && Shell.selectedDomain === (modelData.domain || "")
                    // 内部拖拽桥接：MouseArea.drag 是 CONSTANT 属性、无 Changed 信号
                    // （QTBUG-52540），直接绑定 Drag.active: vmMouse.drag.active 永不更新
                    // （绑定初值固化），拖拽会话无法启动。改为在 onPositionChanged/
                    // onReleased/onCanceled 中手动同步本属性（有 NOTIFY），其变化驱动
                    // Drag.active 绑定走 setActive -> start() -> DropArea 投递链路。
                    property bool dragging: false
                    // 拖拽载荷挂在被 drag.target 移动的 item（rowItem）上：DropArea 命中
                    // 跟随携带 Drag.active 的 item 场景位置（item 位置 + hotSpot）。
                    Drag.active: rowItem.isVm && rowItem.dragging
                    Drag.hotSpot.x: 12
                    Drag.hotSpot.y: 14
                    Drag.source: rowItem
                    // 内部拖拽（dragType 默认 Internal）的 QQuickDragMimeData 不携带
                    // Drag.mimeData（那仅用于 Drag.Automatic 外部拖拽），数据经
                    // drop.source（本行，见 DropArea.onDropped）传递。
                    property string vmDomain: modelData.domain || ""
                    property int rowIndex: index

                    Rectangle {
                        anchors.fill: parent
                        anchors.leftMargin: 5
                        anchors.rightMargin: 5
                        radius: Tokens.radiusSm
                        color: rowItem.isPlaceholder ? "transparent"
                             : (rowItem.selected ? Tokens.selectedBg
                             : (vmMouse.pressed ? Tokens.pressed
                                : (rowItem.hovered ? Tokens.hover : "transparent")))
                    }
                    // 键盘可达与无障碍：树行作为可选中项，Enter/Space 选中或展开收起
                    activeFocusOnTab: !rowItem.isPlaceholder
                    Accessible.role: rowItem.isPlaceholder ? Accessible.NoRole : Accessible.ListItem
                    Accessible.name: rowItem.isPlaceholder ? "" : (modelData.label || "")
                    Accessible.checked: rowItem.selected
                    function activateRow() {
                        if (rowItem.isPlaceholder)
                            return;
                        if (rowItem.isVm) {
                            if (Shell) Shell.selectDomain(modelData.domain || "");
                        } else if (rowItem.isFolder || modelData.kind === "machine") {
                            if (typeof Vm !== "undefined" && Vm) Vm.toggleFolderExpanded(modelData.expandKey || "");
                        }
                    }
                    Keys.onReturnPressed: activateRow()
                    Keys.onEnterPressed: activateRow()
                    Keys.onSpacePressed: activateRow()
                    Rectangle {
                        anchors.fill: parent
                        anchors.leftMargin: 5
                        anchors.rightMargin: 5
                        radius: Tokens.radiusSm
                        color: "transparent"
                        border.color: Tokens.focusRing
                        border.width: Tokens.focusRingWidth
                        visible: rowItem.activeFocus && !rowItem.isPlaceholder
                        z: 3
                    }

                    Row {
                        id: visualRow
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: 9 + (modelData.depth || 0) * 15
                        anchors.right: rightMeta.visible ? rightMeta.left
                                     : (stateText.visible ? stateText.left : parent.right)
                        anchors.rightMargin: 8
                        spacing: 6

                        Icon {
                            visible: !rowItem.isPlaceholder && (modelData.kind === "machine" || rowItem.isFolder)
                            anchors.verticalCenter: parent.verticalCenter
                            name: "chev"
                            rotation: (modelData.expanded === true) ? 90 : 0
                            size: Tokens.iconXs
                            color: Tokens.textSecondary
                        }
                        Icon {
                            visible: !rowItem.isPlaceholder
                            anchors.verticalCenter: parent.verticalCenter
                            name: modelData.kind === "machine" ? "monitor"
                                : (modelData.kind === "folder" ? (modelData.special === "all" ? "library" : "folder")
                                : "monitor")
                            size: Tokens.iconMd
                            color: rowItem.selected ? Tokens.selectedFg
                                 : (rowItem.isVm ? Tokens.textSecondary
                                 : (modelData.expanded === true ? Tokens.textSecondary : Tokens.textTertiary))
                        }
                        Text {
                            objectName: rowItem.isVm ? "treeLabel" : "treeGroupLabel"
                            anchors.verticalCenter: parent.verticalCenter
                            text: rowItem.isPlaceholder ? qsTr("暂无虚拟机") : root.displayLabel(modelData)
                            color: rowItem.selected ? Tokens.selectedFg
                                 : (rowItem.isVm ? Tokens.textPrimary
                                 : (rowItem.isPlaceholder ? Tokens.textTertiary : Tokens.textPrimary))
                            font.pixelSize: Tokens.fontBody
                            font.bold: rowItem.selected
                            elide: Text.ElideRight
                            width: Math.max(48, Math.min(implicitWidth,
                                visualRow.width - (rowItem.isPlaceholder ? 0 : (rowItem.isVm ? 20 : 36))))
                        }
                    }

                    // 文件夹内的虚拟机数量（右侧弱提示）
                    Text {
                        id: rightMeta
                        visible: rowItem.isFolder && (modelData.count || 0) > 0
                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.count || 0
                        color: Tokens.textTertiary
                        font.pixelSize: Tokens.fontCaption
                    }

                    // VM 状态文字（右侧）
                    Text {
                        id: stateText
                        visible: rowItem.isVm
                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.stateLabel(modelData.stateKey)
                        color: root.stateColor(modelData.stateKey)
                        font.pixelSize: Tokens.fontCaption
                    }
                    Rectangle {
                        visible: rowItem.isVm
                        anchors.right: stateText.left
                        anchors.rightMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        width: 6; height: 6; radius: Tokens.radiusSm
                        color: root.stateColor(modelData.stateKey)
                    }

                    // 文件夹落点：拖拽 VM 到文件夹即归类
                    DropArea {
                        anchors.fill: parent
                        enabled: rowItem.isFolder
                        onDropped: function(drop) {
                            if (rowItem.isFolder && typeof Vm !== "undefined" && Vm) {
                                var domain = (drop.source && drop.source.vmDomain)
                                    ? drop.source.vmDomain : "";
                                Vm.moveVmToFolder(domain, modelData.folder || "");
                            }
                        }
                    }

                    MouseArea {
                        id: vmMouse
                        objectName: "libRowMouse_" + (modelData.kind || "") + "_" + (modelData.domain || modelData.folder || modelData.special || "")
                        anchors.fill: parent
                        enabled: !rowItem.isPlaceholder
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        hoverEnabled: true
                        drag.target: rowItem.isVm ? rowItem : null
                        drag.threshold: 10
                        onPositionChanged: {
                            if (rowItem.isVm)
                                rowItem.dragging = vmMouse.drag.active
                        }
                        onReleased: {
                            if (rowItem.isVm) {
                                // 内部拖拽不会在释放时自动投递 drop，必须显式调用
                                // Drag.drop()（向当前 target DropArea 投递 QDropEvent）。
                                rowItem.Drag.drop()
                                rowItem.dragging = false
                                // 仅拖拽后的 VM 行需要复位；普通点击不重写 ListView 布局。
                                rowItem.x = 0
                                rowItem.y = rowItem.rowIndex * rowItem.height
                            }
                        }
                        onCanceled: {
                            if (rowItem.isVm) {
                                rowItem.dragging = false
                                rowItem.x = 0
                                rowItem.y = rowItem.rowIndex * rowItem.height
                            }
                        }
                        onClicked: function(mouse) {
                            var pt = vmMouse.mapToItem(root, mouse.x, mouse.y)
                            if (mouse.button === Qt.RightButton) {
                                if (rowItem.isVm) {
                                    if (Shell) Shell.selectDomain(modelData.domain || "")
                                    root.openContextMenuAt(modelData.domain || "", pt.x, pt.y)
                                } else {
                                    root.openTreeMenu(modelData.canDelete === true ? (modelData.folder || "") : "",
                                                      modelData.label || "",
                                                      modelData.canDelete === true,
                                                      modelData.subfolderCount || 0,
                                                      modelData.subtreeVmCount || 0,
                                                      pt.x, pt.y)
                                }
                                return
                            }
                            if (rowItem.isVm) {
                                if (Shell) Shell.selectDomain(modelData.domain || "")
                            } else if (rowItem.isFolder || modelData.kind === "machine") {
                                if (typeof Vm !== "undefined" && Vm)
                                    Vm.toggleFolderExpanded(modelData.expandKey || "")
                            }
                        }
                        onDoubleClicked: {
                            if (rowItem.isVm && typeof Vm !== "undefined" && Vm)
                                Vm.openVm(modelData.domain || "")
                        }
                    }
                }
            }

            // 空白区域右键：新建文件夹（替代底部固定“新建文件夹”行）
            MouseArea {
                objectName: "libraryTreeBlank"
                y: Math.min(tree.contentHeight, tree.height)
                width: parent.width
                height: Math.max(0, parent.height - y)
                acceptedButtons: Qt.RightButton
                onClicked: function(mouse) {
                    var pt = mapToItem(root, mouse.x, mouse.y)
                    root.openTreeMenu("", "", false, 0, 0, pt.x, pt.y)
                }
            }
        }

        // 底部工具入口（环境管家/ISO 库/存储池单例标签）
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Tokens.border
        }
        Text {
            Layout.leftMargin: 12
            Layout.topMargin: 8
            Layout.bottomMargin: 2
            text: qsTr("工具")
            color: Tokens.textTertiary
            font.pixelSize: Tokens.fontCaption
            font.bold: true
            font.letterSpacing: 1
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 4
            Layout.rightMargin: 4
            Layout.bottomMargin: 6
            spacing: 1
            D.Button {
                objectName: "libToolEnv"
                text: (typeof EnvCtl !== "undefined" && EnvCtl && EnvCtl.loaded)
                      ? qsTr("环境管家 (%1/%2)").arg(EnvCtl.greenCount).arg(EnvCtl.cardCount)
                      : qsTr("环境管家")
                iconName: "check"
                iconSize: Tokens.iconMd
                flat: true
                alignLeft: true
                font.pixelSize: Tokens.fontLabel
                leftPadding: 8
                rightPadding: 8
                Layout.fillWidth: true
                Layout.preferredHeight: Tokens.controlHeightSm
                onClicked: if (Shell) Shell.openToolTab("env")
            }
            D.Button {
                objectName: "libToolIso"
                text: (typeof IsoCtl !== "undefined" && IsoCtl && IsoCtl.entryCount > 0)
                      ? qsTr("ISO 库 (%1)").arg(IsoCtl.entryCount) : qsTr("ISO 库")
                iconName: "disc"
                iconSize: Tokens.iconMd
                flat: true
                alignLeft: true
                font.pixelSize: Tokens.fontLabel
                leftPadding: 8
                rightPadding: 8
                Layout.fillWidth: true
                Layout.preferredHeight: Tokens.controlHeightSm
                onClicked: if (Shell) Shell.openToolTab("iso")
            }
            D.Button {
                objectName: "libToolStorage"
                text: (typeof StorageCtl !== "undefined" && StorageCtl && StorageCtl.poolCount > 0)
                      ? qsTr("存储池 (%1)").arg(StorageCtl.poolCount) : qsTr("存储池")
                iconName: "disk"
                iconSize: Tokens.iconMd
                flat: true
                alignLeft: true
                font.pixelSize: Tokens.fontLabel
                leftPadding: 8
                rightPadding: 8
                Layout.fillWidth: true
                Layout.preferredHeight: Tokens.controlHeightSm
                onClicked: if (Shell) Shell.openToolTab("storage")
            }
        }
    }

    // ---- 右键上下文菜单：动作集合与门控来自同一 Shell.powerActions ----
    Popup {
        id: ctxMenu
        objectName: "libraryContextMenu"
        width: 224
        padding: 5
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        property string targetDomain: ""
        background: Rectangle {
            color: Tokens.menuBg
            border.color: Tokens.borderStrong
            border.width: 1
            radius: Tokens.radiusMd
        }

        contentItem: Item {
            implicitHeight: ctxColumn.implicitHeight
            Column {
                id: ctxColumn
                width: parent.width
                spacing: 0
                Repeater {
                    model: [
                        { id: "open",     label: qsTr("打开") },
                        { id: "settings", label: qsTr("虚拟机设置…") },
                        { id: "snapshot", label: qsTr("快照管理器…") },
                        { id: "media",    label: qsTr("更换 ISO…") },
                        { sep: true },
                        { id: "clone",    label: qsTr("克隆…") },
                        { id: "export",   label: qsTr("备份导出…") },
                        { id: "rename",   label: qsTr("重命名…") },
                        { id: "note",     label: qsTr("备注…") },
                        { id: "log",      label: qsTr("查看日志") },
                        { id: "delete",   label: qsTr("删除…"), danger: true },
                        { sep: true }
                    ]
                    delegate: Item {
                        objectName: modelData.sep === true ? "" : ("libAction_" + modelData.id)
                        width: parent ? parent.width : 0
                        height: modelData.sep === true ? 9 : Tokens.menuItemHeight
                        signal clicked()
                        onClicked: root.triggerContextAction(modelData.id, ctxMenu.targetDomain)
                        Rectangle {
                            visible: modelData.sep === true
                            x: 8
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - 16; height: 1; color: Tokens.border
                        }
                        Rectangle {
                            visible: modelData.sep !== true
                            anchors.fill: parent
                            anchors.leftMargin: 2; anchors.rightMargin: 2
                            radius: Tokens.radiusSm
                            color: menuMouse.pressed ? Tokens.pressed
                                 : (menuMouse.containsMouse ? Tokens.active : "transparent")
                        }
                        Text {
                            visible: modelData.sep !== true
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left; anchors.leftMargin: 10
                            text: modelData.sep === true ? "" : (modelData.label || "")
                            color: modelData.danger === true ? Tokens.danger
                                 : (menuMouse.containsMouse ? Tokens.brandText : Tokens.menuText)
                            font.pixelSize: Tokens.menuFontSize
                            font.weight: Font.Normal
                        }
                        MouseArea {
                            id: menuMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: modelData.sep !== true
                            onClicked: parent.clicked()
                        }
                    }
                }
                Rectangle { x: 8; width: parent.width - 16; height: 1; color: Tokens.border }

                Repeater {
                    model: (Shell && Shell.powerActions) ? Shell.powerActions : null
                    delegate: Column {
                        width: parent.width
                        Rectangle {
                            visible: model.separator === true
                            x: 8
                            width: parent.width - 16; height: 1; color: Tokens.border
                        }
                        Item {
                            objectName: "libPowerAction_" + (model.itemId || "")
                            width: parent.width
                            height: Tokens.menuItemHeight
                            property bool actionEnabled: model.enabled === true
                            property bool actionDanger: model.danger === true
                            Rectangle {
                                anchors.fill: parent
                                anchors.leftMargin: 2; anchors.rightMargin: 2
                                radius: Tokens.radiusSm
                                color: powerMouse.containsMouse && parent.actionEnabled ? Tokens.active : "transparent"
                            }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.left: parent.left
                                anchors.leftMargin: 10
                                text: qsTranslate("PowerMenu", model.label || "")
                                color: !parent.actionEnabled ? Tokens.textTertiary
                                     : (parent.actionDanger ? Tokens.danger
                                     : (powerMouse.containsMouse ? Tokens.brandText : Tokens.menuText))
                                font.pixelSize: Tokens.menuFontSize
                                font.weight: Font.Normal
                            }
                            MouseArea {
                                id: powerMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: parent.actionEnabled
                                onClicked: root.triggerPower(model.itemId || "", parent.actionDanger)
                            }
                        }
                    }
                }
            }
        }
    }

    // ---- 库树右键菜单：新建/删除文件夹（右键空白、本机或分组行触发）----
    Popup {
        id: treeMenu
        objectName: "libraryTreeMenu"
        width: 196
        padding: 5
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        property string targetFolder: ""
        property string targetFolderLabel: ""
        property int targetSubfolders: 0
        property int targetVmCount: 0
        background: Rectangle {
            color: Tokens.menuBg
            border.color: Tokens.borderStrong
            border.width: 1
            radius: Tokens.radiusMd
        }
        contentItem: Item {
            implicitHeight: treeMenuCol.implicitHeight
            Column {
                id: treeMenuCol
                width: parent.width
                spacing: 0
                Item {
                    objectName: "libTreeAction_newVm"
                    visible: treeMenu.targetFolder !== ""
                    width: parent.width
                    height: visible ? Tokens.menuItemHeight : 0
                    signal clicked()
                    onClicked: root.triggerTreeAction("newVm")
                    Rectangle {
                        anchors.fill: parent
                        anchors.leftMargin: 2; anchors.rightMargin: 2
                        radius: Tokens.radiusSm
                        color: newVmMenuMouse.pressed ? Tokens.pressed
                             : (newVmMenuMouse.containsMouse ? Tokens.active : "transparent")
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left; anchors.leftMargin: 10
                        text: qsTr("新建虚拟机…")
                        color: newVmMenuMouse.containsMouse ? Tokens.brandText : Tokens.menuText
                        font.pixelSize: Tokens.menuFontSize
                        font.weight: Font.Normal
                    }
                    MouseArea {
                        id: newVmMenuMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: parent.clicked()
                    }
                }
                Item {
                    objectName: "libTreeAction_newFolder"
                    width: parent.width
                    height: Tokens.menuItemHeight
                    signal clicked()
                    onClicked: root.triggerTreeAction("newFolder")
                    Rectangle {
                        anchors.fill: parent
                        anchors.leftMargin: 2; anchors.rightMargin: 2
                        radius: Tokens.radiusSm
                        color: newFolderMenuMouse.pressed ? Tokens.pressed
                             : (newFolderMenuMouse.containsMouse ? Tokens.active : "transparent")
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left; anchors.leftMargin: 10
                        text: treeMenu.targetFolder !== "" ? qsTr("新建子文件夹…") : qsTr("新建文件夹…")
                        color: newFolderMenuMouse.containsMouse ? Tokens.brandText : Tokens.menuText
                        font.pixelSize: Tokens.menuFontSize
                        font.weight: Font.Normal
                    }
                    MouseArea {
                        id: newFolderMenuMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: parent.clicked()
                    }
                }
                Rectangle {
                    visible: treeMenu.targetFolder !== ""
                    x: 8
                    width: parent.width - 16
                    height: visible ? 1 : 0
                    color: Tokens.border
                }
                Item {
                    objectName: "libTreeAction_deleteFolder"
                    visible: treeMenu.targetFolder !== ""
                    width: parent.width
                    height: visible ? Tokens.menuItemHeight : 0
                    signal clicked()
                    onClicked: root.triggerTreeAction("deleteFolder")
                    Rectangle {
                        anchors.fill: parent
                        anchors.leftMargin: 2; anchors.rightMargin: 2
                        radius: Tokens.radiusSm
                        color: deleteFolderMenuMouse.pressed ? Tokens.pressed
                             : (deleteFolderMenuMouse.containsMouse ? Tokens.active : "transparent")
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left; anchors.leftMargin: 10
                        text: qsTr("删除文件夹")
                        color: Tokens.danger
                        font.pixelSize: Tokens.menuFontSize
                        font.weight: Font.Normal
                    }
                    MouseArea {
                        id: deleteFolderMenuMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: parent.clicked()
                    }
                }
            }
        }
    }

    ConfirmDialog {
        id: folderDeleteDialog
        objectName: "libraryFolderDeleteConfirm"
        titleText: qsTr("删除文件夹")
        confirmText: qsTr("删除")
        danger: true
        property string pendingFolder: ""
        onAccepted: {
            if (pendingFolder !== "" && typeof Vm !== "undefined" && Vm)
                Vm.removeFolder(pendingFolder)
            pendingFolder = ""
        }
        onRejected: pendingFolder = ""
    }

    function placeMenuAtCursor(popup, localX, localY, approxHeight) {
        var scenePos = root.mapToItem(null, localX || 0, localY || 0);
        var winW = (root.hostWindow && root.hostWindow.width > 0) ? root.hostWindow.width : root.width;
        var winH = (root.hostWindow && root.hostWindow.height > 0) ? root.hostWindow.height : root.height;
        var rootScene = root.mapToItem(null, 0, 0);
        var height = approxHeight > 0 ? approxHeight : (popup.height > 0 ? popup.height : 40);
        // 默认出现在指针右下方；仅当会超出窗口边界时向回夹紧。
        var desiredScreenX = Math.min(scenePos.x + 2, Math.max(0, winW - popup.width - 6));
        var desiredScreenY = Math.min(scenePos.y + 2, Math.max(0, winH - height - 6));
        popup.x = Math.max(0, desiredScreenX - rootScene.x);
        popup.y = Math.max(0, desiredScreenY - rootScene.y);
    }

    function openContextMenu(domain) {
        root.openContextMenuAt(domain, root.width + 4, 96);
    }

    function openContextMenuAt(domain, px, py) {
        ctxMenu.targetDomain = domain;
        root.placeMenuAtCursor(ctxMenu, (typeof px === "number") ? px : root.width + 4,
                               (typeof py === "number") ? py : 96,
                               ctxMenu.height > 0 ? ctxMenu.height : 360);
        ctxMenu.open();
    }

    function openTreeMenu(folder, folderLabel, removable, subfolders, vmCount, px, py) {
        treeMenu.targetFolder = removable === true ? (folder || "") : "";
        treeMenu.targetFolderLabel = removable === true ? (folderLabel || folder || "") : "";
        treeMenu.targetSubfolders = subfolders || 0;
        treeMenu.targetVmCount = vmCount || 0;
        root.placeMenuAtCursor(treeMenu, (typeof px === "number") ? px : 0,
                               (typeof py === "number") ? py : 0,
                               removable ? 112 : 42);
        treeMenu.open();
    }

    function triggerTreeAction(actionId) {
        treeMenu.close();
        if (actionId === "newVm") {
            var targetFolder = treeMenu.targetFolder;
            if (targetFolder !== "" && typeof Shell !== "undefined" && Shell)
                Shell.requestWizardForFolder(targetFolder);
            return;
        }
        if (actionId === "newFolder") {
            if (typeof Shell !== "undefined" && Shell)
                Shell.requestVmAction("newFolder", treeMenu.targetFolder || "");
            return;
        }
        if (actionId === "deleteFolder") {
            var folder = treeMenu.targetFolder;
            if (folder === "")
                return;
            folderDeleteDialog.pendingFolder = folder;
            var subs = treeMenu.targetSubfolders;
            var vms = treeMenu.targetVmCount;
            var parts = [];
            if (subs > 0) parts.push(qsTr("%1 个子文件夹").arg(subs));
            if (vms > 0) parts.push(qsTr("%1 台虚拟机").arg(vms));
            var folderName = treeMenu.targetFolderLabel || folder;
            folderDeleteDialog.message = parts.length > 0
                ? qsTr("文件夹“%1”中包含 %2。删除文件夹不会删除虚拟机，它们将不再归属任何文件夹（仍可在“全部虚拟机”中查看）。确定删除吗？").arg(folderName).arg(parts.join(qsTr("、")))
                : qsTr("确定删除文件夹“%1”吗？").arg(folderName);
            folderDeleteDialog.open();
        }
    }

    function closeContextMenu() { ctxMenu.close(); }

    // 右键动作分发
    function triggerContextAction(actionId, domain) {
        ctxMenu.close();
        if (typeof Shell === "undefined" || !Shell)
            return;
        var target = domain || ctxMenu.targetDomain || Shell.selectedDomain;
        if (target !== "" && Shell.selectedDomain !== target)
            Shell.selectDomain(target);
        if (actionId === "open") {
            if (typeof Vm !== "undefined" && Vm)
                Vm.openVm(target);
            return;
        }
        if (actionId === "settings") { Shell.configRequested(); return; }
        if (actionId === "snapshot") { Shell.snapshotRequested(); return; }
        if (actionId === "media")    { Shell.mediaPickerRequested(); return; }
        Shell.requestVmAction(actionId, target);
    }

    function triggerPower(actionId, danger) {
        ctxMenu.close();
        var mustConfirm = danger === true
            && !(typeof Settings !== "undefined" && Settings && Settings.confirmForceOff === false);
        if (mustConfirm) {
            root.confirmRequested(actionId, confirmMessage(actionId));
        } else if (Shell) {
            Shell.invokePowerAction(actionId, ctxMenu.targetDomain || Shell.selectedDomain);
        }
    }

    function confirmMessage(id) {
        var n = ctxMenu.targetDomain || (Shell ? Shell.selectedDomain : "") || qsTr("此虚拟机");
        if (id === "forceoff")
            return qsTr("立即切断电源，客户机未保存数据可能丢失。确定强制关机 %1 吗？").arg(n);
        if (id === "forcereboot")
            return qsTr("立即重启，未保存数据可能丢失。确定强制重启 %1 吗？").arg(n);
        if (id === "abortstate")
            return qsTr("将丢弃 %1 已保存的状态且不可恢复。确定放弃保存状态吗？").arg(n);
        return qsTr("确定执行此操作吗？");
    }

    function matchesFilter(name) {
        if (root.filter === "")
            return true;
        return (name || "").toLowerCase().indexOf(root.filter.toLowerCase()) !== -1;
    }

    function displayLabel(row) {
        if (row.kind === "machine")
            return qsTr("计算机");
        if (row.kind === "folder") {
            if (row.special === "all") return qsTr("全部虚拟机");
            return row.label || "";
        }
        return row.label || "";
    }

    function stateColor(key) {
        switch (key) {
        case "running": return Tokens.success;
        case "paused":  return Tokens.warning;
        case "saved":   return Tokens.info;
        case "crashed": return Tokens.danger;
        default:        return Tokens.textTertiary;
        }
    }
    function stateLabel(key) {
        switch (key) {
        case "running": return qsTr("运行中");
        case "paused":  return qsTr("已暂停");
        case "saved":   return qsTr("已保存");
        case "crashed": return qsTr("已崩溃");
        case "shutoff": return qsTr("已关机");
        default:        return "";
        }
    }
}
