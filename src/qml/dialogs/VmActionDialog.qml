// 库右键扩展动作对话框：重命名 / 备注 / 克隆 / 备份导出 / 删除（【分配】§2.3/§3.12）。
// 逻辑在 VmController（renameVm/setVmNote/cloneVm/exportVm/removeVm），成功/失败经 vmOperationFinished 回传。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

D.DialogWindow {
    id: root
    objectName: "vmActionDialog"
    visible: false
    // 响应式尺寸：不超过可用屏幕，并声明最小尺寸以启用边缘缩放。
    width: Math.min(560, Math.max(440, Screen.width - 48))
    height: Math.min(440, Math.max(340, Screen.height - 48))
    minimumWidth: 440
    minimumHeight: 340
    modality: Qt.ApplicationModal
    title: root.titleText()

    property string action: ""
    property string domain: ""
    property string parentFolder: ""
    property string parentFolderLabel: ""
    property string errorText: ""
    // deepin 目录选择进行中标记（备份导出目标目录浏览）。
    property bool exportDirPickPending: false
    readonly property var pools: (typeof StorageCtl !== "undefined" && StorageCtl) ? StorageCtl.pools : []

    function browseExportDir() {
        if (typeof ConfigCtl === "undefined" || !ConfigCtl)
            return
        if (action !== "export")
            return
        var cur = exportDirField.text.trim()
        var start = (cur !== "" && cur.charAt(0) === "/") ? cur : ""
        exportDirPickPending = true
        ConfigCtl.browseDirectory(qsTr("选择备份导出目录"), start)
    }

    function titleText() {
        switch (action) {
        case "rename": return qsTr("重命名虚拟机")
        case "note":   return qsTr("备注")
        case "clone":  return qsTr("克隆虚拟机")
        case "export": return qsTr("备份导出")
        case "delete": return qsTr("删除虚拟机")
        case "newFolder": return parentFolder !== "" ? qsTr("新建子文件夹") : qsTr("新建文件夹")
        default:       return qsTr("虚拟机操作")
        }
    }
    function subtitleText() {
        switch (action) {
        case "rename": return qsTr("为 %1 设置新的名称。").arg(domain)
        case "note":   return qsTr("为 %1 记录备注（随配置保存）。").arg(domain)
        case "clone":  return qsTr("克隆会复制磁盘（保留内部快照），新域使用新 UUID、MAC 与磁盘路径；克隆后需手动开机。")
        case "export": return qsTr("将 %1 的磁盘与配置导出到目录（需先关机）。").arg(domain)
        case "delete": return qsTr("删除虚拟机 %1 后不可恢复。").arg(domain)
        case "newFolder": return parentFolder !== ""
            ? qsTr("在“%1”下新建一个子文件夹。").arg(parentFolderLabel || parentFolder)
            : qsTr("在库中新建一个文件夹，用于归类虚拟机。")
        default:       return ""
        }
    }

    function openFor(act, dom) {
        action = act
        domain = dom
        parentFolder = (act === "newFolder") ? (dom || "") : ""
        parentFolderLabel = (parentFolder !== "" && typeof Vm !== "undefined" && Vm)
            ? Vm.folderDisplayName(parentFolder) : ""
        errorText = ""
        var info = (typeof Vm !== "undefined" && Vm) ? Vm.info(dom) : ({})
        if (act === "rename") {
            actionField.text = dom
        } else if (act === "note") {
            noteField.text = (info && info.note) ? info.note : ""
        } else if (act === "clone") {
            cloneNameField.text = dom + "-clone"
            cloneLinkedSwitch.checked = false
            deleteDisksSwitch.checked = false
            if (typeof StorageCtl !== "undefined" && StorageCtl)
                StorageCtl.refresh()
            var wanted = (typeof StorageCtl !== "undefined" && StorageCtl) ? StorageCtl.defaultPool : ""
            var idx = 0
            for (var i = 0; i < pools.length; ++i) {
                if (pools[i].name === wanted) {
                    idx = i
                    break
                }
            }
            clonePoolCombo.currentIndex = pools.length > 0 ? idx : -1
        } else if (act === "export") {
            exportDirField.text = ""
        } else if (act === "delete") {
            deleteDisksSwitch.checked = false
        } else if (act === "newFolder") {
            folderNameField.text = ""
        }
        visible = true
    }

    function confirm() {
        errorText = ""
        if (typeof Vm === "undefined" || !Vm)
            return
        var err = ""
        if (action === "rename") {
            err = Vm.renameVm(domain, actionField.text)
        } else if (action === "note") {
            err = Vm.setVmNote(domain, noteField.text)
        } else if (action === "clone") {
            var pool = ""
            if (clonePoolCombo.currentIndex >= 0 && pools.length > clonePoolCombo.currentIndex)
                pool = pools[clonePoolCombo.currentIndex].name || ""
            err = Vm.cloneVm(domain, cloneNameField.text, pool, cloneLinkedSwitch.checked)
        } else if (action === "export") {
            err = Vm.exportVm(domain, exportDirField.text)
        } else if (action === "delete") {
            err = Vm.removeVm(domain, deleteDisksSwitch.checked)
        } else if (action === "newFolder") {
            err = parentFolder !== ""
                ? Vm.createFolderIn(folderNameField.text, parentFolder)
                : Vm.createFolder(folderNameField.text)
            if (err === "") {
                visible = false
                return
            }
        }
        if (err !== "")
            errorText = err
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Tokens.spacing(4)
        spacing: Tokens.spacing(3)

        PageHeader { title: root.titleText(); subtitle: root.subtitleText() }

        // 表单可滚动：缩到最小高度或英文长文案时不裁切字段
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: parent.width
                spacing: Tokens.spacing(3)

                FormGrid {
                    visible: root.action === "rename" || root.action === "clone"
                    FieldRow {
                        visible: root.action === "rename"
                        label: qsTr("新名称")
                        TextField {
                            id: actionField
                            objectName: "vmActionName"
                            Accessible.name: qsTr("新名称")
                            Layout.fillWidth: true
                        }
                    }
                    FieldRow {
                        visible: root.action === "clone"
                        label: qsTr("新名称")
                        TextField {
                            id: cloneNameField
                            objectName: "vmActionCloneName"
                            Accessible.name: qsTr("新名称")
                            Layout.fillWidth: true
                        }
                    }
                    FieldRow {
                        visible: root.action === "clone"
                        label: qsTr("克隆方式")
                        D.Switch {
                            id: cloneLinkedSwitch
                            objectName: "vmActionLinked"
                            text: qsTr("链接克隆（快速，不复制磁盘）")
                        }
                    }
                    Text {
                        visible: root.action === "clone" && cloneLinkedSwitch.checked
                        Layout.fillWidth: true
                        color: Tokens.warning
                        font.pixelSize: Tokens.fontCaption
                        wrapMode: Text.Wrap
                        text: qsTr("注意：链接克隆与源虚拟机共用可写基础盘，libvirt/QEMU 会锁定该盘，两者不能同时开机；需要同时运行请选择完整克隆。")
                    }
                    FieldRow {
                        visible: root.action === "clone"
                        label: qsTr("目标存储池")
                        ComboBox {
                            id: clonePoolCombo
                            objectName: "vmActionPool"
                            Accessible.name: qsTr("目标存储池")
                            Layout.fillWidth: true
                            model: root.pools
                            textRole: "name"
                            enabled: root.pools.length > 0
                        }
                    }
                }

                FormGrid {
                    visible: root.action === "note"
                    FieldRow {
                        label: qsTr("备注")
                        TextField {
                            id: noteField
                            objectName: "vmActionNote"
                            Accessible.name: qsTr("备注")
                            Layout.fillWidth: true
                            placeholderText: qsTr("可选")
                        }
                    }
                }

                FormGrid {
                    visible: root.action === "export"
                    FieldRow {
                        label: qsTr("目标目录")
                        RowLayout {
                            spacing: Tokens.spacing(2)
                            TextField {
                                id: exportDirField
                                objectName: "vmActionExportDir"
                                Accessible.name: qsTr("目标目录")
                                Layout.fillWidth: true
                                placeholderText: qsTr("备份导出目录（需已存在且可写）")
                            }
                            D.Button {
                                objectName: "vmActionBrowseExportDir"
                                text: qsTr("浏览…")
                                onClicked: root.browseExportDir()
                            }
                        }
                    }
                }

                FormGrid {
                    visible: root.action === "delete"
                    FieldRow {
                        label: qsTr("磁盘卷")
                        D.Switch {
                            id: deleteDisksSwitch
                            objectName: "vmActionDeleteDisks"
                            text: qsTr("同时删除磁盘卷（不可恢复）")
                        }
                    }
                }

                FormGrid {
                    visible: root.action === "newFolder"
                    FieldRow {
                        label: qsTr("文件夹名称")
                        TextField {
                            id: folderNameField
                            objectName: "vmActionFolderName"
                            Accessible.name: qsTr("文件夹名称")
                            Layout.fillWidth: true
                            placeholderText: qsTr("例如：工作")
                        }
                    }
                }

                Text {
                    objectName: "vmActionError"
                    Layout.fillWidth: true
                    visible: root.errorText !== ""
                    text: root.errorText
                    color: Tokens.danger
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            D.Button {
                objectName: "vmActionCancel"
                text: qsTr("取消")
                onClicked: root.visible = false
            }
            Item { Layout.fillWidth: true }
            D.Button {
                objectName: "vmActionConfirm"
                text: root.action === "delete" ? qsTr("删除")
                      : (root.action === "newFolder" ? qsTr("新建") : qsTr("确定"))
                highlighted: true
                onClicked: root.confirm()
            }
        }
    }

    // D.DialogWindow content 列表不能直接嵌非可视对象，Connections 挂在隐藏 Item 内。
    Item {
        visible: false
        width: 0
        height: 0
        Connections {
            target: (typeof Vm !== "undefined") ? Vm : null
            function onVmOperationFinished(ok, message) {
                if (!root.visible)
                    return
                if (ok) {
                    root.visible = false
                } else {
                    root.errorText = message
                }
            }
        }
        // deepin 系统目录选择回调（ConfigCtl.browseDirectory → dde-file-dialog 目录模式）。
        // exportDirPickPending 守卫：仅本对话框发起的浏览才接收结果。
        Connections {
            target: (typeof ConfigCtl !== "undefined") ? ConfigCtl : null
            function onDirectoryDialogSelected(path) {
                if (!root.exportDirPickPending || root.action !== "export")
                    return
                root.exportDirPickPending = false
                var chosen = String(path || "")
                if (chosen !== "")
                    exportDirField.text = chosen
            }
            function onDirectoryDialogRejected() {
                root.exportDirPickPending = false
            }
            function onDirectoryDialogFailed(message) {
                root.exportDirPickPending = false
                if (root.visible && root.action === "export")
                    root.errorText = message ? String(message) : qsTr("无法打开 deepin 文件选择器。")
            }
        }
    }
}
