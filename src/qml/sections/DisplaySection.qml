// 设置 › 硬件 › 显示（独立 ScrollView，【方案】§7.3-6）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../components"

ScrollView {
    id: root
    objectName: "displaySectionScroll"
    contentWidth: availableWidth
    clip: true

    ColumnLayout {
        width: root.availableWidth
        spacing: Tokens.spacing(3)

        PageHeader {
            title: qsTr("显示")
            subtitle: qsTr("显卡型号为冷修改，保存后需重启虚拟机生效。")
        }

        SectionTitle { text: qsTr("显卡") }
        FormGrid {
            FieldRow {
                label: qsTr("显卡型号")
                help: qsTr("冷修改：保存后需重启生效。支持 qxl / virtio / vga 三种模型。")
                ComboBox {
                    objectName: "videoModelCombo"
                    Layout.fillWidth: true
                    model: ConfigCtl ? ConfigCtl.videoModels : []
                    currentIndex: ConfigCtl ? Math.max(0, ConfigCtl.videoModels.indexOf(ConfigCtl.pendingVideo)) : 0
                    onActivated: if (ConfigCtl) ConfigCtl.setPendingVideo(currentText)
                }
            }
            FieldRow {
                label: qsTr("SPICE")
                Text {
                    objectName: "displaySpiceText"
                    color: Tokens.textPrimary
                    font.pixelSize: 13
                    text: {
                        if (!ConfigCtl || !ConfigCtl.loaded)
                            return "-"
                        var d = ConfigCtl.detail
                        if (!d.spice)
                            return qsTr("未启用")
                        return (d.spiceListen || "127.0.0.1") + ":" + d.spicePort
                    }
                }
            }
            FieldRow {
                label: qsTr("缩放")
                Text {
                    color: Tokens.textSecondary
                    font.pixelSize: 12
                    text: qsTr("控制台按窗口自适应缩放；可在 查看 菜单调整适应窗口/全屏。")
                }
            }
        }

        CollapsibleHelp {
            text: qsTr("剪贴板、自动分辨率与声音需要 guest 内安装 vdagent（Linux）或 virtio-win 工具（Windows）；宿主侧通道已在模板中内置。")
            Layout.fillWidth: true
        }
    }
}
