// 主页虚拟机列表（对齐设计稿 .table-card）：列：名称、状态、客户机系统、网络、位置、最近修改。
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
    // 窄工作区响应：按可用宽依次隐藏次要列（位置 → 网络 → 最近修改），优先保证名称/状态/系统可读。
    readonly property real layoutScale: Math.max(1.0, Tokens.fontScale)
    readonly property bool showModified: width <= 0 || width >= Math.round(500 * layoutScale)
    readonly property bool showNetwork: width <= 0 || width >= Math.round(620 * layoutScale)
    readonly property bool showLocation: width <= 0 || width >= Math.round(740 * layoutScale)

    Rectangle {
        anchors.fill: parent
        radius: Tokens.radiusMd
        color: Tokens.surface
        border.color: Tokens.border
        border.width: 1
        clip: true
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 表头（6 列）
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            color: Tokens.surface2
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.border }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 10
                Text { objectName: "vmColName"; text: qsTr("名称"); color: Tokens.textTertiary; font.pixelSize: Tokens.fontSmall; font.bold: true; Layout.fillWidth: true; Layout.minimumWidth: 100; Layout.preferredWidth: 220; elide: Text.ElideRight }
                Text { objectName: "vmColState"; text: qsTr("状态"); color: Tokens.textTertiary; font.pixelSize: Tokens.fontSmall; font.bold: true; Layout.preferredWidth: 96 }
                Text { objectName: "vmColOs"; text: qsTr("客户机系统"); color: Tokens.textTertiary; font.pixelSize: Tokens.fontSmall; font.bold: true; Layout.fillWidth: true; Layout.minimumWidth: 80; Layout.preferredWidth: 140; elide: Text.ElideRight }
                Text { objectName: "vmColNetwork"; visible: root.showNetwork; text: qsTr("网络"); color: Tokens.textTertiary; font.pixelSize: Tokens.fontSmall; font.bold: true; Layout.preferredWidth: 90; elide: Text.ElideRight }
                Text { objectName: "vmColLocation"; visible: root.showLocation; text: qsTr("位置"); color: Tokens.textTertiary; font.pixelSize: Tokens.fontSmall; font.bold: true; Layout.fillWidth: true; Layout.minimumWidth: 60; Layout.preferredWidth: 120; elide: Text.ElideRight }
                Text { objectName: "vmColModified"; visible: root.showModified; text: qsTr("最近修改"); color: Tokens.textTertiary; font.pixelSize: Tokens.fontSmall; font.bold: true; Layout.preferredWidth: 120; elide: Text.ElideRight }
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
                height: 40
                color: (model.name || "") === root.selectedDomain
                       ? Tokens.selectedBg
                       : (rowMouse.pressed ? Tokens.pressed
                          : (rowMouse.containsMouse ? Tokens.surface2 : "transparent"))
                // 键盘可达与无障碍：列表行作为可选中项
                activeFocusOnTab: true
                Accessible.role: Accessible.ListItem
                Accessible.name: (model.name || "") + (model.osName ? "，" + model.osName : "")
                Accessible.checked: (model.name || "") === root.selectedDomain
                Keys.onReturnPressed: if (Shell) Shell.selectDomain(model.name || "")
                Keys.onEnterPressed: if (Shell) Shell.selectDomain(model.name || "")
                Keys.onSpacePressed: if (Shell) Shell.selectDomain(model.name || "")
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -Tokens.focusRingWidth
                    color: "transparent"
                    border.color: Tokens.focusRing
                    border.width: Tokens.focusRingWidth
                    visible: rowItem.activeFocus
                    z: 3
                }
                property bool dragging: false

                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.border; opacity: 0.7 }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 10
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 100
                        Layout.preferredWidth: 220
                        spacing: 7
                        Icon {
                            name: "monitor"
                            size: Tokens.iconLg
                            color: (model.name || "") === root.selectedDomain ? Tokens.selectedFg : Tokens.textTertiary
                            Layout.alignment: Qt.AlignVCenter
                        }
                        Text {
                            text: model.name || ""
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontBody
                            font.bold: (model.name || "") === root.selectedDomain
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                    }
                    Item {
                        Layout.preferredWidth: 96
                        StatusBadge {
                            anchors.verticalCenter: parent.verticalCenter
                            maxWidth: 96
                            state: root.badgeState(model.stateKey)
                        }
                    }
                    Text {
                        text: model.osName || "—"
                        color: Tokens.textSecondary
                        font.pixelSize: Tokens.fontLabel
                        Layout.fillWidth: true
                        Layout.minimumWidth: 80
                        Layout.preferredWidth: 140
                        elide: Text.ElideRight
                    }
                    Text {
                        visible: root.showNetwork
                        text: model.network || "—"
                        color: Tokens.textSecondary
                        font.pixelSize: Tokens.fontLabel
                        Layout.preferredWidth: 90
                        Layout.minimumWidth: 50
                        elide: Text.ElideRight
                    }
                    Text {
                        visible: root.showLocation
                        text: model.location || "—"
                        color: Tokens.textTertiary
                        font.pixelSize: Tokens.fontLabel
                        Layout.fillWidth: true
                        Layout.minimumWidth: 60
                        Layout.preferredWidth: 120
                        elide: Text.ElideRight
                    }
                    Text {
                        visible: root.showModified
                        text: model.lastModified || "—"
                        color: Tokens.textTertiary
                        font.pixelSize: Tokens.fontLabel
                        Layout.preferredWidth: 120
                        Layout.minimumWidth: 80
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
