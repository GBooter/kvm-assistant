// 设置 › 硬件 › 引导选项（独立 ScrollView，【方案】§7.3-6）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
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
            subtitle: qsTr("调整启动设备顺序；冷修改保存后需重启虚拟机生效。")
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
                    radius: Tokens.radiusSm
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
                            font.pixelSize: Tokens.fontLabel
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
                    font.pixelSize: Tokens.fontLabel
                }
            }
            FieldRow {
                label: qsTr("启动顺序")
                Text {
                    objectName: "bootOrderSummary"
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                    text: {
                        if (!ConfigCtl)
                            return "-"
                        var out = []
                        var order = ConfigCtl.pendingBootOrder
                        for (var i = 0; i < order.length; ++i)
                            out.push(root.deviceLabel(order[i]))
                        return out.join(" → ")
                    }
                }
            }
        }

        CollapsibleHelp {
            text: qsTr("默认硬盘优先，系统安装完成后会自动从硬盘启动；如需重新从 ISO 安装，请把 CD/DVD 上移到硬盘之前。开机自启开关在 选项 › 电源管理 设置。")
            Layout.fillWidth: true
        }
    }
}
