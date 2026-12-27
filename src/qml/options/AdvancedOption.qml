// 设置 › 选项 › 高级（独立 ScrollView，【方案】§7.3-6）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

ScrollView {
    id: root
    objectName: "advancedSectionScroll"
    contentWidth: availableWidth
    clip: true

    ColumnLayout {
        width: root.availableWidth
        spacing: Tokens.spacing(3)

        PageHeader {
            title: qsTr("高级")
            subtitle: qsTr("发送快捷键、查看日志、打开控制台与探测快照能力。")
        }

        SectionTitle { text: qsTr("常用操作") }
        FormGrid {
            FieldRow {
                label: qsTr("按键")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    D.Button {
                        objectName: "sendCadButton"
                        text: qsTr("发送 Ctrl+Alt+Del")
                        enabled: ConfigCtl && !ConfigCtl.isShutoff
                        onClicked: if (ConfigCtl) ConfigCtl.sendCad()
                    }
                }
            }
            FieldRow {
                label: qsTr("控制台")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    D.Button {
                        objectName: "openConsoleButton"
                        text: qsTr("打开控制台")
                        onClicked: if (Shell && ConfigCtl) Shell.openVmTab(ConfigCtl.domain)
                    }
                }
            }
            FieldRow {
                label: qsTr("日志")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    D.Button {
                        objectName: "openLogButton"
                        text: qsTr("查看日志")
                        onClicked: if (Shell && ConfigCtl) Shell.requestVmAction("log", ConfigCtl.domain)
                    }
                    Text {
                        text: qsTr("读取 /var/log/libvirt/qemu/%1.log（需要系统授权）").arg(ConfigCtl ? ConfigCtl.domain : "")
                        color: Tokens.textSecondary
                        font.pixelSize: Tokens.fontSmall
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                    }
                }
            }
            FieldRow {
                label: qsTr("快照探测")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    D.Button {
                        objectName: "probeSnapshotAdvanced"
                        text: qsTr("检测快照能力")
                        enabled: ConfigCtl && ConfigCtl.isShutoff
                        onClicked: if (ConfigCtl) ConfigCtl.probeSnapshot()
                    }
                    Text {
                        text: ConfigCtl ? ConfigCtl.snapshotGateReason : ""
                        color: Tokens.textSecondary
                        font.pixelSize: Tokens.fontSmall
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                    }
                }
            }
        }

        CollapsibleHelp {
            text: qsTr("显示与引导选项请在 硬件 页签调整。")
            Layout.fillWidth: true
        }
    }
}
