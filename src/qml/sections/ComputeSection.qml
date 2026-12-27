// 设置 › 硬件 › 内存 / 处理器（同一组件按 mode 切换；各自独立 ScrollView，【方案】§7.3-6）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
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
                help: qsTr("范围 256 MB 至宿主物理内存；支持切换 MB/GB 显示单位，实际大小不变。")
                SizeField {
                    objectName: "memorySpin"
                    unitObjectName: "memoryUnitCombo"
                    Layout.fillWidth: true
                    baseUnit: "MB"
                    units: ["MB", "GB"]
                    minimum: 256
                    maximum: ConfigCtl ? Math.max(512, ConfigCtl.hostMemoryMiB) : 8192
                    step: 256
                    quantum: 1
                    value: ConfigCtl ? ConfigCtl.pendingMemory : 1024
                    onValueModified: function(v) {
                        if (ConfigCtl && Math.round(v) !== ConfigCtl.pendingMemory)
                            ConfigCtl.setPendingMemory(Math.round(v));
                    }
                }
            }
        }

        FormGrid {
            visible: root.mode === "cpu"
            FieldRow {
                label: qsTr("处理器数量")
                help: qsTr("可分配范围 1 至宿主核心数 %1；多于 1 核时需客户机系统支持多核。").arg(ConfigCtl ? ConfigCtl.hostCores : 1)
                SpinBox {
                    objectName: "vcpuSpin"
                    Accessible.name: qsTr("处理器数量")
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
                label: qsTr("当前配置")
                Text {
                    objectName: "computeSummary"
                    color: Tokens.textPrimary
                    font.pixelSize: Tokens.fontLabel
                    text: ConfigCtl ? qsTr("%1 核 · %2 MiB").arg(ConfigCtl.pendingVcpu).arg(ConfigCtl.pendingMemory) : ""
                }
            }
            FieldRow {
                label: qsTr("宿主上限")
                Text {
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontLabel
                    text: ConfigCtl ? qsTr("%2 核 · %1 MiB").arg(ConfigCtl.hostMemoryMiB).arg(ConfigCtl.hostCores) : ""
                }
            }
            FieldRow {
                label: qsTr("运行状态")
                RowLayout {
                    StatusBadge {
                        state: root.badgeState(ConfigCtl ? ConfigCtl.stateKey : "unknown")
                    }
                }
            }
        }
    }
}
