// 左侧库（【方案】§4.1/§5/§7.3-2/3）：标题(含折叠箭头) + 搜索 + 本机→文件夹→VM 树 + 状态点
// + 右键菜单（含与工具栏同源的电源动作）+ 拖拽归类 + 底部工具区。
// Q3 定案：本机裁剪 TreeView/TableView，用 ListView + 缩进行自建（非 WebView）。
// Shell 契约：libraryVisible / toggleLibrary()（折叠箭头与查看菜单共用）/ vmGroups / libraryFilter / powerActions。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "components"

Rectangle {
    id: root
    objectName: "libraryPanel"
    color: Tokens.surface2
    visible: Shell ? Shell.libraryVisible : true
    width: 280
    clip: true

    property var groups: (Shell && Shell.vmGroups) ? Shell.vmGroups : fallbackGroups
    property string filter: (Shell && Shell.libraryFilter) ? Shell.libraryFilter : ""
    property string activeFolder: (typeof Vm !== "undefined" && Vm) ? Vm.activeFolder : ""

    readonly property var fallbackGroups: [
        { kind: "machine", isGroup: true, depth: 0, special: "all", folder: "", label: "" },
        { kind: "folder",  isGroup: true, depth: 1, special: "all", folder: "__all__", label: "" }
    ]

    signal contextMenuRequested(var node)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 库标题 + 折叠箭头（§7.3-3：与查看菜单共用 toggleLibrary，状态同步）
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 36
            spacing: Tokens.spacing(1)
            Text {
                objectName: "libraryTitle"
                text: qsTr("库")
                color: Tokens.textPrimary
                font.pixelSize: 14; font.bold: true
                Layout.fillWidth: true
                Layout.leftMargin: Tokens.spacing(2)
            }
            D.Button {
                objectName: "libraryCollapse"
                text: "◀"
                flat: true
                onClicked: if (Shell) Shell.toggleLibrary()
            }
        }

        SearchBox {
            objectName: "librarySearch"
            Layout.fillWidth: true
            Layout.leftMargin: Tokens.spacing(2)
            Layout.rightMargin: Tokens.spacing(2)
            onTextChanged: if (Shell) Shell.setLibraryFilter(text)
        }

        // 树：本机（根）→ 文件夹（单层）→ VM（状态点）
        ListView {
            id: tree
            objectName: "libraryTree"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.topMargin: Tokens.spacing(2)
            clip: true
            model: root.groups
            delegate: Item {
                id: rowItem
                objectName: modelData.kind === "vm" ? ("libVm_" + (modelData.domain || "")) : ("libNode_" + (modelData.kind || "") + "_" + (modelData.folder || modelData.special || ""))
                width: tree.width
                height: 30
                visible: (modelData.kind !== "vm") || root.matchesFilter(modelData.label || "")
                property bool isVm: modelData.kind === "vm"
                property bool isFolder: modelData.kind === "folder"
                property bool dragging: vmMouse.drag.active

                Rectangle {
                    anchors.fill: parent
                    color: rowItem.isVm && Shell && Shell.selectedDomain === (modelData.domain || "")
                           ? Tokens.surface3 : "transparent"
                }

                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    leftPadding: Tokens.spacing(2) + (modelData.depth || 0) * 14
                    spacing: Tokens.spacing(1)
                    Text {
                        text: modelData.kind === "machine" ? "▾"
                            : (modelData.kind === "folder" ? (root.activeFolder === (modelData.folder || "") || (modelData.folder === "" && root.activeFolder === "") ? "▾" : "▸") : "•")
                        color: Tokens.textTertiary
                        font.pixelSize: 12
                    }
                    Text {
                        objectName: rowItem.isVm ? "treeLabel" : "treeGroupLabel"
                        text: root.displayLabel(modelData)
                        color: Tokens.textPrimary
                        font.pixelSize: 13
                        elide: Text.ElideRight
                        width: Math.min(implicitWidth, 150)
                    }
                    Rectangle {
                        visible: rowItem.isVm
                        width: 8; height: 8; radius: 4
                        anchors.verticalCenter: parent.verticalCenter
                        color: root.stateColor(modelData.stateKey)
                    }
                }

                // 文件夹落点：拖拽 VM 到文件夹即归类（调用 Vm.moveVmToFolder）
                DropArea {
                    anchors.fill: parent
                    enabled: rowItem.isFolder
                    onDropped: function(drop) {
                        if (rowItem.isFolder && drop.text && typeof Vm !== "undefined" && Vm)
                            Vm.moveVmToFolder(drop.text, modelData.folder || "");
                    }
                }

                MouseArea {
                    id: vmMouse
                    objectName: "libRowMouse_" + (modelData.kind || "") + "_" + (modelData.domain || modelData.folder || modelData.special || "")
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    hoverEnabled: true
                    drag.target: rowItem.isVm ? rowItem : null
                    drag.threshold: 10
                    Drag.active: rowItem.isVm ? drag.active : false
                    Drag.hotSpot.x: 12
                    Drag.hotSpot.y: 15
                    Drag.mimeData: ({ "text/plain": modelData.domain || "" })
                    onReleased: { rowItem.x = 0; rowItem.y = 0; }
                    onClicked: function(mouse) {
                        if (mouse.button === Qt.RightButton) {
                            if (rowItem.isVm) {
                                if (Shell) Shell.selectDomain(modelData.domain || "");
                                root.openContextMenu(modelData.domain || "");
                            }
                            return;
                        }
                        if (rowItem.isVm) {
                            if (Shell) Shell.selectDomain(modelData.domain || "");
                        } else if (rowItem.isFolder) {
                            if (typeof Vm !== "undefined" && Vm)
                                Vm.setFolderFilter(modelData.folder || "");
                        }
                    }
                    onDoubleClicked: {
                        if (rowItem.isVm && typeof Vm !== "undefined" && Vm)
                            Vm.openVm(modelData.domain || "");
                    }
                }
            }
        }

        // 底部工具入口（环境管家/ISO 库/存储池单例标签）
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            spacing: 2
            D.Button {
                objectName: "libToolEnv"
                text: (typeof EnvCtl !== "undefined" && EnvCtl && EnvCtl.loaded)
                      ? qsTr("环境管家 (%1/%2)").arg(EnvCtl.greenCount).arg(EnvCtl.cardCount)
                      : qsTr("环境管家")
                flat: true
                font.pixelSize: 11
                leftPadding: 4
                rightPadding: 4
                Layout.preferredWidth: 98
                onClicked: if (Shell) Shell.openToolTab("env")
            }
            D.Button {
                objectName: "libToolIso"
                text: (typeof IsoCtl !== "undefined" && IsoCtl && IsoCtl.entryCount > 0)
                      ? qsTr("ISO 库 (%1)").arg(IsoCtl.entryCount) : qsTr("ISO 库")
                flat: true
                font.pixelSize: 11
                leftPadding: 4
                rightPadding: 4
                Layout.preferredWidth: 70
                onClicked: if (Shell) Shell.openToolTab("iso")
            }
            D.Button {
                objectName: "libToolStorage"
                text: (typeof StorageCtl !== "undefined" && StorageCtl && StorageCtl.poolCount > 0)
                      ? qsTr("存储池 (%1)").arg(StorageCtl.poolCount) : qsTr("存储池")
                flat: true
                font.pixelSize: 11
                leftPadding: 4
                rightPadding: 4
                Layout.preferredWidth: 104
                onClicked: if (Shell) Shell.openToolTab("storage")
            }
        }
    }

    // ---- 右键上下文菜单：动作集合与门控来自同一 Shell.powerActions（§7.3-2） ----
    Popup {
        id: ctxMenu
        objectName: "libraryContextMenu"
        width: 224
        padding: Tokens.spacing(1)
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        property string targetDomain: ""

        Column {
            anchors.fill: parent
            Item {
                objectName: "libAction_open"
                width: parent.width; height: 32
                Text { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Tokens.spacing(2); text: qsTr("打开"); color: Tokens.textPrimary; font.pixelSize: 13 }
                MouseArea { anchors.fill: parent; onClicked: root.triggerContextAction("open", ctxMenu.targetDomain) }
            }
            Item {
                objectName: "libAction_settings"
                width: parent.width; height: 32
                Text { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Tokens.spacing(2); text: qsTr("虚拟机设置…"); color: Tokens.textPrimary; font.pixelSize: 13 }
                MouseArea { anchors.fill: parent; onClicked: root.triggerContextAction("settings", ctxMenu.targetDomain) }
            }
            Item {
                objectName: "libAction_snapshot"
                width: parent.width; height: 32
                Text { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Tokens.spacing(2); text: qsTr("快照管理器…"); color: Tokens.textPrimary; font.pixelSize: 13 }
                MouseArea { anchors.fill: parent; onClicked: root.triggerContextAction("snapshot", ctxMenu.targetDomain) }
            }
            Item {
                objectName: "libAction_media"
                width: parent.width; height: 32
                Text { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Tokens.spacing(2); text: qsTr("更换 ISO…"); color: Tokens.textPrimary; font.pixelSize: 13 }
                MouseArea { anchors.fill: parent; onClicked: root.triggerContextAction("media", ctxMenu.targetDomain) }
            }
            Rectangle { width: parent.width; height: 1; color: Tokens.surface3 }
            Item {
                objectName: "libAction_clone"
                width: parent.width; height: 32
                Text { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Tokens.spacing(2); text: qsTr("克隆…"); color: Tokens.textPrimary; font.pixelSize: 13 }
                MouseArea { anchors.fill: parent; onClicked: root.triggerContextAction("clone", ctxMenu.targetDomain) }
            }
            Item {
                objectName: "libAction_export"
                width: parent.width; height: 32
                Text { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Tokens.spacing(2); text: qsTr("备份导出…"); color: Tokens.textPrimary; font.pixelSize: 13 }
                MouseArea { anchors.fill: parent; onClicked: root.triggerContextAction("export", ctxMenu.targetDomain) }
            }
            Item {
                objectName: "libAction_rename"
                width: parent.width; height: 32
                Text { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Tokens.spacing(2); text: qsTr("重命名…"); color: Tokens.textPrimary; font.pixelSize: 13 }
                MouseArea { anchors.fill: parent; onClicked: root.triggerContextAction("rename", ctxMenu.targetDomain) }
            }
            Item {
                objectName: "libAction_note"
                width: parent.width; height: 32
                Text { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Tokens.spacing(2); text: qsTr("备注…"); color: Tokens.textPrimary; font.pixelSize: 13 }
                MouseArea { anchors.fill: parent; onClicked: root.triggerContextAction("note", ctxMenu.targetDomain) }
            }
            Item {
                objectName: "libAction_log"
                width: parent.width; height: 32
                Text { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Tokens.spacing(2); text: qsTr("查看日志"); color: Tokens.textPrimary; font.pixelSize: 13 }
                MouseArea { anchors.fill: parent; onClicked: root.triggerContextAction("log", ctxMenu.targetDomain) }
            }
            Item {
                objectName: "libAction_delete"
                width: parent.width; height: 32
                Text { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Tokens.spacing(2); text: qsTr("删除…"); color: Tokens.danger; font.pixelSize: 13 }
                MouseArea { anchors.fill: parent; onClicked: root.triggerContextAction("delete", ctxMenu.targetDomain) }
            }
            Rectangle { width: parent.width; height: 1; color: Tokens.surface3 }

            Repeater {
                model: (Shell && Shell.powerActions) ? Shell.powerActions : null
                delegate: Column {
                    width: parent.width
                    Rectangle {
                        visible: model.separator === true
                        width: parent.width; height: 1; color: Tokens.surface3
                    }
                    Item {
                        objectName: "libPowerAction_" + (model.itemId || "")
                        width: parent.width
                        height: 32
                        property bool actionEnabled: model.enabled === true
                        property bool actionDanger: model.danger === true
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            anchors.leftMargin: Tokens.spacing(2)
                            text: qsTranslate("PowerMenu", model.label || "")
                            color: !parent.actionEnabled ? Tokens.textTertiary
                                 : (parent.actionDanger ? Tokens.danger : Tokens.textPrimary)
                            font.pixelSize: 13
                        }
                        MouseArea {
                            anchors.fill: parent
                            enabled: parent.actionEnabled
                            onClicked: root.triggerPower(model.itemId || "", parent.actionDanger)
                        }
                    }
                }
            }
        }
    }

    signal confirmRequested(string actionId, string message)

    function openContextMenu(domain) {
        ctxMenu.targetDomain = domain;
        ctxMenu.x = Math.min(root.width - ctxMenu.width, root.width + 4);
        ctxMenu.y = 96;
        ctxMenu.open();
    }

    function closeContextMenu() { ctxMenu.close(); }

    // 右键动作分发（【分配】§2.3）：打开/设置/快照/更换 ISO 直接走 Shell 命令；
    // 克隆/导出/重命名/备注/日志/删除经 Shell.requestVmAction 由 AppShell 打开对应对话框。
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
            return qsTr("本机");
        if (row.kind === "folder") {
            if (row.special === "all") return qsTr("全部虚拟机");
            if (row.special === "uncategorized") return qsTr("未分类");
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
        default:        return Tokens.surface3;
        }
    }
}
