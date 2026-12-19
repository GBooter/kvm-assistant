// 设置 › 硬件 › 引导选项（独立 ScrollView，【方案】§7.3-6）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../components"

ScrollView {
    id: root
    objectName: "bootSectionScroll"
    contentWidth: availableWidth
    clip: true

    function deviceLabel(id) {
        if (id === "hd") return qsTr("硬盘")
        if (id === "cdrom") return qsTr("CD/DVD")
        if (id === "network") return qsTr("网络 (PXE)")
        if (id === "fd") return qsTr("软驱")
        return id
    }

    ColumnLayout {
        width: root.availableWidth
        spacing: Tokens.spacing(3)

        PageHeader {
            title: qsTr("引导选项")
            subtitle: qsTr("引导顺序为冷修改，保存后需重启虚拟机生效。")
        }

        SectionTitle { text: qsTr("引导顺序") }
        Column {
            objectName: "bootOrderList"
            Layout.fillWidth: true
            spacing: 2
            Repeater {
                model: ConfigCtl ? ConfigCtl.pendingBootOrder : []
                delegate: Rectangle {
                    width: parent.width
                    height: 34
                    radius: Tokens.radius(6)
                    color: Tokens.surface2
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Tokens.spacing(2)
                        anchors.rightMargin: Tokens.spacing(2)
                        spacing: Tokens.spacing(2)
                        Text {
                            objectName: "bootDevice_" + index
                            text: root.deviceLabel(modelData)
                            color: Tokens.textPrimary
                            font.pixelSize: 13
                            Layout.fillWidth: true
                        }
                        D.Button {
                            objectName: "bootUp_" + index
                            text: qsTr("上移")
                            flat: true
                            enabled: index > 0
                            onClicked: ConfigCtl.moveBootDevice(index, -1)
                        }
                        D.Button {
                            objectName: "bootDown_" + index
                            text: qsTr("下移")
                            flat: true
                            enabled: index < ConfigCtl.pendingBootOrder.length - 1
                            onClicked: ConfigCtl.moveBootDevice(index, 1)
                        }
                    }
                }
            }
        }

        SectionTitle { text: qsTr("固件") }
        FormGrid {
            FieldRow {
                label: qsTr("固件")
                Text {
                    objectName: "bootFirmwareText"
                    text: ConfigCtl ? ConfigCtl.detail.firmware : "-"
                    color: Tokens.textPrimary
                    font.pixelSize: 13
                }
            }
            FieldRow {
                label: qsTr("引导顺序")
                RowLayout {
                    spacing: Tokens.spacing(1)
                    Repeater {
                        model: ConfigCtl ? ConfigCtl.pendingBootOrder : []
                        Text {
                            text: (index > 0 ? " → " : "") + root.deviceLabel(modelData)
                            color: Tokens.textSecondary
                            font.pixelSize: 12
                        }
                    }
                }
            }
        }

        CollapsibleHelp {
            text: qsTr("引导顺序为冷修改，保存后需重启虚拟机生效；开机自启开关请到 选项 › 电源管理 设置。")
            Layout.fillWidth: true
        }
    }
}
