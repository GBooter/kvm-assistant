// 主页虚拟机列表（【分配】§3.1）：列：名称、状态、客户机系统、网络、位置、最近修改。
// 数据来自 Vm.model（VmListModel，Q2 归一 stateKey）；单击选中（Shell.selectDomain），双击打开标签（Vm.openVm）。
// 表头为普通 Text（无富文本菜单）。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

Item {
    id: root
    objectName: "vmTable"
    implicitHeight: 320
    Layout.fillWidth: true

    property var vmCtl: (typeof Vm !== "undefined" && Vm) ? Vm : null
    property var vmModel: vmCtl ? vmCtl.model : null
    property string selectedDomain: (typeof Shell !== "undefined" && Shell) ? Shell.selectedDomain : ""

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 表头（6 列）
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            color: Tokens.surface2
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Tokens.spacing(3)
                anchors.rightMargin: Tokens.spacing(3)
                spacing: Tokens.spacing(2)
                Text { objectName: "vmColName"; text: qsTr("名称"); color: Tokens.textSecondary; font.pixelSize: 12; Layout.fillWidth: true; Layout.preferredWidth: 220 }
                Text { objectName: "vmColState"; text: qsTr("状态"); color: Tokens.textSecondary; font.pixelSize: 12; Layout.preferredWidth: 96 }
                Text { objectName: "vmColOs"; text: qsTr("客户机系统"); color: Tokens.textSecondary; font.pixelSize: 12; Layout.fillWidth: true; Layout.preferredWidth: 140 }
                Text { objectName: "vmColNetwork"; text: qsTr("网络"); color: Tokens.textSecondary; font.pixelSize: 12; Layout.preferredWidth: 90 }
                Text { objectName: "vmColLocation"; text: qsTr("位置"); color: Tokens.textSecondary; font.pixelSize: 12; Layout.fillWidth: true; Layout.preferredWidth: 120 }
                Text { objectName: "vmColModified"; text: qsTr("最近修改"); color: Tokens.textSecondary; font.pixelSize: 12; Layout.preferredWidth: 120 }
            }
        }

        ListView {
            id: list
            objectName: "vmTableList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.vmModel
            boundsBehavior: Flickable.StopAtBounds

            delegate: Rectangle {
                id: rowItem
                objectName: "vmRow_" + (model.name || "")
                width: list.width
                height: 38
                color: (model.name || "") === root.selectedDomain
                       ? Tokens.surface3
                       : (rowMouse.containsMouse ? Tokens.surface2 : "transparent")
                property bool dragging: false

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Tokens.spacing(3)
                    anchors.rightMargin: Tokens.spacing(3)
                    spacing: Tokens.spacing(2)
                    Text {
                        text: model.name || ""
                        color: Tokens.textPrimary
                        font.pixelSize: 13
                        Layout.fillWidth: true
                        Layout.preferredWidth: 220
                        elide: Text.ElideRight
                    }
                    Item {
                        Layout.preferredWidth: 96
                        StatusBadge {
                            anchors.verticalCenter: parent.verticalCenter
                            state: root.badgeState(model.stateKey)
                        }
                    }
                    Text {
                        text: model.osName || "—"
                        color: Tokens.textSecondary
                        font.pixelSize: 12
                        Layout.fillWidth: true
                        Layout.preferredWidth: 140
                        elide: Text.ElideRight
                    }
                    Text {
                        text: model.network || "—"
                        color: Tokens.textSecondary
                        font.pixelSize: 12
                        Layout.preferredWidth: 90
                        elide: Text.ElideRight
                    }
                    Text {
                        text: model.location || "—"
                        color: Tokens.textSecondary
                        font.pixelSize: 12
                        Layout.fillWidth: true
                        Layout.preferredWidth: 120
                        elide: Text.ElideRight
                    }
                    Text {
                        text: model.lastModified || "—"
                        color: Tokens.textSecondary
                        font.pixelSize: 12
                        Layout.preferredWidth: 120
                        elide: Text.ElideRight
                    }
                }

                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton
                    onClicked: if (root.vmCtl && Shell) Shell.selectDomain(model.name || "")
                    onDoubleClicked: {
                        if (root.vmCtl)
                            root.vmCtl.openVm(model.name || "");
                        else if (Shell)
                            Shell.openVmTab(model.name || "");
                    }
                }
            }
        }
    }

    // Q2：stateKey 归一 → StatusBadge 语义态。
    function badgeState(key) {
        switch (key) {
        case "running": return "running";
        case "paused":  return "paused";
        case "saved":   return "saved";
        case "crashed": return "error";
        case "unknown": return "notready";
        default:        return "off";
        }
    }
}
