// 设置 › 选项 › 常规（独立 ScrollView，【方案】§7.3-6）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../components"

ScrollView {
    id: root
    objectName: "generalSectionScroll"
    contentWidth: availableWidth
    clip: true

    ColumnLayout {
        width: root.availableWidth
        spacing: Tokens.spacing(3)

        PageHeader {
            title: qsTr("常规")
            subtitle: qsTr("名称、备注与固件摘要；克隆与备份导出要求虚拟机已关机。")
        }

        SectionTitle { text: qsTr("基本信息") }
        FormGrid {
            FieldRow {
                label: qsTr("名称")
                Text {
                    objectName: "generalNameText"
                    text: ConfigCtl ? ConfigCtl.domain : ""
                    color: Tokens.textPrimary
                    font.pixelSize: 13
                }
            }
            FieldRow {
                label: qsTr("备注")
                help: qsTr("备注随事务保存（点击底部保存生效）。")
                TextField {
                    objectName: "generalNoteField"
                    Layout.fillWidth: true
                    text: ConfigCtl ? ConfigCtl.pendingNote : ""
                    onTextEdited: if (ConfigCtl) ConfigCtl.setPendingNote(text)
                }
            }
            FieldRow {
                label: qsTr("位置")
                Text {
                    objectName: "generalPoolText"
                    color: Tokens.textPrimary
                    font.pixelSize: 13
                    text: {
                        if (!ConfigCtl || !ConfigCtl.loaded)
                            return "-"
                        var pools = ConfigCtl.pools
                        for (var i = 0; i < pools.length; ++i) {
                            if (pools[i].active)
                                return pools[i].name + " · " + pools[i].path
                        }
                        return pools.length > 0 ? pools[0].name : "-"
                    }
                }
            }
            FieldRow {
                label: qsTr("固件")
                Text {
                    text: (ConfigCtl && ConfigCtl.detail && ConfigCtl.detail.firmware)
                          ? ConfigCtl.detail.firmware : "-"
                    color: Tokens.textPrimary
                    font.pixelSize: 13
                }
            }
        }

        SectionTitle { text: qsTr("克隆") }
        FormGrid {
            FieldRow {
                label: qsTr("新名称")
                TextField {
                    objectName: "cloneNameField"
                    Layout.fillWidth: true
                    text: ConfigCtl ? (ConfigCtl.domain + "-clone") : ""
                }
            }
            FieldRow {
                label: qsTr("克隆方式")
                D.Switch {
                    objectName: "cloneLinkedSwitch"
                    text: qsTr("链接克隆（快速，不复制磁盘）")
                }
            }
            FieldRow {
                label: qsTr("所需空间")
                Text {
                    color: Tokens.textSecondary
                    font.pixelSize: 12
                    text: ConfigCtl ? qsTr("完整克隆约需 %1 GiB（按各盘已用空间计）").arg(ConfigCtl.cloneRequiredGiB) : ""
                }
            }
            FieldRow {
                label: qsTr("操作")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    D.Button {
                        objectName: "cloneButton"
                        text: qsTr("克隆…")
                        enabled: ConfigCtl && ConfigCtl.isShutoff
                        onClicked: generalStatus.text = ConfigCtl.cloneDomain(cloneNameField.text, "", cloneLinkedSwitch.checked)
                    }
                }
            }
        }

        SectionTitle { text: qsTr("备份导出") }
        FormGrid {
            FieldRow {
                label: qsTr("目标目录")
                TextField {
                    objectName: "exportDirField"
                    Layout.fillWidth: true
                    placeholderText: qsTr("备份导出目录（需已存在且可写）")
                }
            }
            FieldRow {
                label: qsTr("操作")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    D.Button {
                        objectName: "exportButton"
                        text: qsTr("备份导出…")
                        enabled: ConfigCtl && ConfigCtl.isShutoff
                        onClicked: ConfigCtl.exportDisks(exportDirField.text)
                    }
                }
            }
        }

        Text {
            id: generalStatus
            objectName: "generalStatus"
            Layout.fillWidth: true
            color: Tokens.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
            text: ConfigCtl ? ConfigCtl.statusMessage : ""
            visible: text !== ""
        }
    }
}
