// 设置 › 选项 › 电源管理（独立 ScrollView，【方案】§7.3-6）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

ScrollView {
    id: root
    objectName: "powerSectionScroll"
    contentWidth: availableWidth
    clip: true

    ColumnLayout {
        width: root.availableWidth
        spacing: Tokens.spacing(3)

        PageHeader {
            title: qsTr("电源管理")
            subtitle: qsTr("关机方式由工具栏电源下拉提供（正常关机 / 强制关机）；开机自启立即写入。")
        }

        SectionTitle { text: qsTr("关机方式") }
        FormGrid {
            FieldRow {
                label: qsTr("正常关机")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    Text {
                        text: qsTr("ACPI 软关机（推荐）")
                        color: Tokens.textPrimary
                        font.pixelSize: Tokens.fontLabel
                        Layout.fillWidth: true
                    }
                    D.Button {
                        objectName: "powerAcpiButton"
                        text: qsTr("立即关机")
                        enabled: ConfigCtl && !ConfigCtl.isShutoff
                        onClicked: if (Shell) Shell.invokePowerAction("shutdown", ConfigCtl ? ConfigCtl.domain : Shell.selectedDomain)
                    }
                }
            }
            FieldRow {
                label: qsTr("直接断电")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    Text {
                        text: qsTr("强制关机（可能丢失未保存数据）")
                        color: Tokens.textSecondary
                        font.pixelSize: Tokens.fontSmall
                        Layout.fillWidth: true
                    }
                    D.Button {
                        objectName: "powerForceOffButton"
                        text: qsTr("强制关机…")
                        enabled: ConfigCtl && !ConfigCtl.isShutoff
                        onClicked: if (Shell) {
                            var d = ConfigCtl ? ConfigCtl.domain : Shell.selectedDomain
                            Shell.selectDomain(d)
                            Shell.invokePowerAction("forceoff", d)
                        }
                    }
                }
            }
        }

        SectionTitle { text: qsTr("自启") }
        FormGrid {
            FieldRow {
                label: qsTr("开机自启")
                help: qsTr("立即生效（无需重启）。开启后宿主机启动时自动拉起该虚拟机。")
                D.Switch {
                    objectName: "autostartSwitch"
                    text: qsTr("随宿主机启动")
                    checked: ConfigCtl ? ConfigCtl.pendingAutostart : false
                    onCheckedChanged: if (ConfigCtl && checked !== ConfigCtl.pendingAutostart)
                                          ConfigCtl.setPendingAutostart(checked)
                }
            }
        }
    }
}
