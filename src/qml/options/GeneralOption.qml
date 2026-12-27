// 设置 › 选项 › 常规（独立 ScrollView，【方案】§7.3-6）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

ScrollView {
    id: root
    objectName: "generalSectionScroll"
    contentWidth: availableWidth
    clip: true

    // deepin 目录选择进行中标记（备份导出目标目录）。
    property bool exportDirPickPending: false

    function browseExportDir() {
        if (typeof ConfigCtl === "undefined" || !ConfigCtl)
            return
        var cur = exportDirField.text.trim()
        var start = (cur !== "" && cur.charAt(0) === "/") ? cur : ""
        exportDirPickPending = true
        ConfigCtl.browseDirectory(qsTr("选择备份导出目录"), start)
    }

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
                    font.pixelSize: Tokens.fontLabel
                }
            }
            FieldRow {
                label: qsTr("备注")
                help: qsTr("备注随事务保存（点击底部保存生效）。")
                TextField {
                    objectName: "generalNoteField"
                    Accessible.name: qsTr("备注")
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
                    font.pixelSize: Tokens.fontLabel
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
                    font.pixelSize: Tokens.fontLabel
                }
            }
        }

        SectionTitle { text: qsTr("克隆") }
        FormGrid {
            FieldRow {
                label: qsTr("新名称")
                TextField {
                    objectName: "cloneNameField"
                    Accessible.name: qsTr("新名称")
                    Layout.fillWidth: true
                    enabled: ConfigCtl && ConfigCtl.isShutoff
                    opacity: enabled ? 1.0 : Tokens.disabledOpacity
                    text: ConfigCtl ? (ConfigCtl.domain + "-clone") : ""
                }
            }
            FieldRow {
                label: qsTr("克隆方式")
                D.Switch {
                    id: cloneLinkedSwitch
                    objectName: "cloneLinkedSwitch"
                    text: qsTr("链接克隆（快速，不复制磁盘）")
                    enabled: ConfigCtl && ConfigCtl.isShutoff
                }
            }
            Text {
                visible: cloneLinkedSwitch.checked
                Layout.fillWidth: true
                color: Tokens.warning
                font.pixelSize: Tokens.fontCaption
                wrapMode: Text.Wrap
                text: qsTr("链接克隆与源虚拟机共用可写基础盘，不能同时开机；需要同时运行请选择完整克隆。")
            }
            FieldRow {
                label: qsTr("所需空间")
                Text {
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontSmall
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
                RowLayout {
                    spacing: Tokens.spacing(2)
                    TextField {
                        objectName: "exportDirField"
                        Accessible.name: qsTr("目标目录")
                        Layout.fillWidth: true
                        enabled: ConfigCtl && ConfigCtl.isShutoff
                        opacity: enabled ? 1.0 : Tokens.disabledOpacity
                        placeholderText: qsTr("备份导出目录（需已存在且可写）")
                    }
                    D.Button {
                        objectName: "browseExportDirButton"
                        text: qsTr("浏览…")
                        enabled: ConfigCtl && ConfigCtl.isShutoff
                        opacity: enabled ? 1.0 : Tokens.disabledOpacity
                        onClicked: root.browseExportDir()
                    }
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
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
            text: ConfigCtl ? ConfigCtl.statusMessage : ""
            visible: text !== ""
        }
    }

    // deepin 系统目录选择回调（ConfigCtl.browseDirectory → dde-file-dialog 目录模式）。
    // exportDirPickPending 守卫：仅本页发起的浏览才接收结果，避免与其他页面串扰。
    Connections {
        target: (typeof ConfigCtl !== "undefined" && ConfigCtl) ? ConfigCtl : null
        function onDirectoryDialogSelected(path) {
            if (!root.exportDirPickPending)
                return
            root.exportDirPickPending = false
            var chosen = String(path || "")
            if (chosen !== "")
                exportDirField.text = chosen
            else
                generalStatus.text = qsTr("未选择目录。")
        }
        function onDirectoryDialogRejected() {
            root.exportDirPickPending = false
        }
        function onDirectoryDialogFailed(message) {
            root.exportDirPickPending = false
            generalStatus.text = message ? String(message) : qsTr("无法打开 deepin 文件选择器。")
        }
    }
}
