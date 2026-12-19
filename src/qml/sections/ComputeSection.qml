// 设置 › 硬件 › 内存 / 处理器（同一组件按 mode 切换；各自独立 ScrollView，【方案】§7.3-6）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../components"

ScrollView {
    id: root
    objectName: "computeSectionScroll"
    property string mode: "memory"          // memory | cpu
    contentWidth: availableWidth
    clip: true

    function badgeState(key) {
        if (key === "running") return "running"
        if (key === "paused") return "paused"
        if (key === "crashed") return "error"
        if (key === "unknown") return "notready"
        return "off"
    }

    ColumnLayout {
        width: root.availableWidth
        spacing: Tokens.spacing(3)

        PageHeader {
            title: root.mode === "cpu" ? qsTr("处理器") : qsTr("内存")
            subtitle: qsTr("运行中的虚拟机修改处理器/内存属于冷修改，保存后需重启生效。")
        }

        SectionTitle { text: root.mode === "cpu" ? qsTr("处理器") : qsTr("内存") }

        FormGrid {
            visible: root.mode === "memory"
            FieldRow {
                label: qsTr("内存大小")
                help: qsTr("冷修改：保存后需重启生效；多项修改会合并为一次保存。范围 256 MiB 至宿主物理内存。")
                SpinBox {
                    objectName: "memorySpin"
                    from: 256
                    to: ConfigCtl ? Math.max(512, ConfigCtl.hostMemoryMiB) : 8192
                    stepSize: 256
                    editable: true
                    value: ConfigCtl ? ConfigCtl.pendingMemory : 1024
                    onValueChanged: if (ConfigCtl && value !== ConfigCtl.pendingMemory) ConfigCtl.setPendingMemory(value)
                }
            }
        }

        FormGrid {
            visible: root.mode === "cpu"
            FieldRow {
                label: qsTr("处理器数量")
                help: qsTr("冷修改：保存后需重启生效；多项修改会合并为一次保存。")
                SpinBox {
                    objectName: "vcpuSpin"
                    from: 1
                    to: ConfigCtl ? Math.max(1, ConfigCtl.hostCores) : 8
                    value: ConfigCtl ? ConfigCtl.pendingVcpu : 1
                    onValueChanged: if (ConfigCtl && value !== ConfigCtl.pendingVcpu) ConfigCtl.setPendingVcpu(value)
                }
            }
        }

        SectionTitle { text: qsTr("摘要") }

        FormGrid {
            FieldRow {
                label: qsTr("宿主上限")
                Text {
                    color: Tokens.textSecondary
                    font.pixelSize: 13
                    text: ConfigCtl ? qsTr("%2 核 · %1 MiB").arg(ConfigCtl.hostMemoryMiB).arg(ConfigCtl.hostCores) : ""
                }
            }
            FieldRow {
                label: qsTr("待保存")
                Text {
                    objectName: "computeSummary"
                    color: Tokens.textPrimary
                    font.pixelSize: 13
                    text: ConfigCtl ? qsTr("%1 核 · %2 MiB").arg(ConfigCtl.pendingVcpu).arg(ConfigCtl.pendingMemory) : ""
                }
            }
            FieldRow {
                label: qsTr("当前状态")
                RowLayout {
                    StatusBadge {
                        state: root.badgeState(ConfigCtl ? ConfigCtl.stateKey : "unknown")
                    }
                }
            }
        }
    }
}
