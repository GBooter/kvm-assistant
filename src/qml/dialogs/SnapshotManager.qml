// 快照管理器模态（【方案】§7.3-7、【分配】§3.6）：
// 顶部动作条（拍摄/转到/克隆/删除/关闭）+ 左侧快照树（根「你在这里」/缩进/展开）
// + 右侧详情 + 分钟级确认（转到/删除二次确认）。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../components"

D.DialogWindow {
    id: root
    objectName: "snapshotManager"
    visible: false
    width: 880; height: 600
    modality: Qt.ApplicationModal
    title: (SnapshotCtl && SnapshotCtl.domain) ? qsTr("快照管理器 - %1").arg(SnapshotCtl.domain) : qsTr("快照管理器")

    property bool createVisible: false
    property bool cloneVisible: false
    property string revertTarget: ""
    property string deleteTarget: ""
    readonly property var pools: (typeof StorageCtl !== "undefined" && StorageCtl) ? StorageCtl.pools : []

    function openFor(domain) {
        if (!domain || !SnapshotCtl)
            return
        createVisible = false
        cloneVisible = false
        visible = true
        SnapshotCtl.openSnapshots(domain)
        snapCreateName.text = "snapshot-" + Qt.formatDateTime(new Date(), "yyyyMMdd-HHmmss")
        snapCreateDesc.text = ""
        snapCreateError.text = ""
        cloneName.text = domain + "-clone"
        cloneLinked.checked = false
        cloneError.text = ""
        if (typeof StorageCtl !== "undefined" && StorageCtl)
            StorageCtl.refresh()
    }
    // 主工具栏“快照 ▾ › 拍摄快照…”入口：直接展开拍摄表单。
    function openCreate(domain) {
        if (!domain || !SnapshotCtl)
            return
        openFor(domain)
        createVisible = true
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Tokens.spacing(3)
        spacing: Tokens.spacing(2)

        // 顶部动作条
        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            D.Button {
                objectName: "snapshotCreateButton"
                text: qsTr("拍摄快照")
                highlighted: true
                onClicked: { root.createVisible = !root.createVisible; snapCreateError.text = "" }
            }
            D.Button {
                objectName: "snapshotRevertButton"
                text: qsTr("转到")
                enabled: SnapshotCtl && SnapshotCtl.selectedName !== ""
                onClicked: {
                    root.revertTarget = SnapshotCtl.selectedName
                    revertConfirm.message = SnapshotCtl.revertWarning(root.revertTarget)
                    revertConfirm.open()
                }
            }
            D.Button {
                objectName: "snapshotCloneButton"
                text: qsTr("克隆…")
                enabled: SnapshotCtl && SnapshotCtl.domain !== ""
                onClicked: {
                    root.cloneVisible = !root.cloneVisible
                    cloneError.text = ""
                    if (root.cloneVisible && clonePoolCombo.currentIndex < 0 && root.pools.length > 0)
                        clonePoolCombo.currentIndex = 0
                }
            }
            D.Button {
                objectName: "snapshotDeleteButton"
                text: qsTr("删除")
                enabled: SnapshotCtl && SnapshotCtl.selectedName !== ""
                onClicked: {
                    root.deleteTarget = SnapshotCtl.selectedName
                    deleteConfirm.message = SnapshotCtl.deleteWarning(root.deleteTarget)
                    deleteConfirm.open()
                }
            }
            D.Button {
                objectName: "snapshotRefreshButton"
                text: qsTr("刷新")
                flat: true
                onClicked: if (SnapshotCtl) SnapshotCtl.refresh()
            }
            Item { Layout.fillWidth: true }
            D.Button {
                objectName: "snapshotCloseButton"
                text: qsTr("关闭")
                flat: true
                onClicked: root.visible = false
            }
        }

        // 快照能力门控提示
        Banner {
            objectName: "snapshotGateBanner"
            Layout.fillWidth: true
            kind: (SnapshotCtl && SnapshotCtl.gateAllowed) ? "info" : "warning"
            visible: SnapshotCtl && SnapshotCtl.loaded
            message: SnapshotCtl ? SnapshotCtl.gateReason : ""
        }

        // 拍摄快照表单（名称/说明/含内存状态）
        Rectangle {
            objectName: "snapshotCreatePane"
            visible: root.createVisible
            Layout.fillWidth: true
            color: Tokens.surface2
            radius: Tokens.radius(8)
            border.color: Tokens.surface3
            border.width: 1
            implicitHeight: createLayout.implicitHeight + Tokens.spacing(3)

            ColumnLayout {
                id: createLayout
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Tokens.spacing(2)
                spacing: Tokens.spacing(2)
                FormGrid {
                    FieldRow {
                        label: qsTr("名称")
                        TextField {
                            id: snapCreateName
                            objectName: "snapshotCreateName"
                            Layout.fillWidth: true
                        }
                    }
                    FieldRow {
                        label: qsTr("说明")
                        TextField {
                            id: snapCreateDesc
                            objectName: "snapshotCreateDescription"
                            Layout.fillWidth: true
                            placeholderText: qsTr("可选")
                        }
                    }
                    FieldRow {
                        label: qsTr("内存状态")
                        D.Switch {
                            id: snapCreateMemory
                            objectName: "snapshotCreateMemory"
                            text: qsTr("包含内存状态（运行中）")
                            enabled: SnapshotCtl ? SnapshotCtl.canIncludeMemory : false
                            checked: SnapshotCtl ? SnapshotCtl.canIncludeMemory : false
                        }
                    }
                    FieldRow {
                        label: qsTr("操作")
                        RowLayout {
                            spacing: Tokens.spacing(2)
                            D.Button {
                                objectName: "snapshotCreateConfirm"
                                text: qsTr("创建")
                                highlighted: true
                                onClicked: {
                                    var err = SnapshotCtl.createSnapshot(snapCreateName.text,
                                                                          snapCreateDesc.text,
                                                                          snapCreateMemory.checked)
                                    snapCreateError.text = err
                                    if (err === "")
                                        root.createVisible = false
                                }
                            }
                            D.Button {
                                objectName: "snapshotCreateCancel"
                                text: qsTr("取消")
                                onClicked: root.createVisible = false
                            }
                            Text {
                                id: snapCreateError
                                objectName: "snapshotCreateError"
                                color: Tokens.danger
                                font.pixelSize: 12
                            }
                        }
                    }
                }
            }
        }

        // 克隆表单（新名称/克隆方式/目标存储池）
        Rectangle {
            objectName: "snapshotClonePane"
            visible: root.cloneVisible
            Layout.fillWidth: true
            color: Tokens.surface2
            radius: Tokens.radius(8)
            border.color: Tokens.surface3
            border.width: 1
            implicitHeight: cloneLayout.implicitHeight + Tokens.spacing(3)

            ColumnLayout {
                id: cloneLayout
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Tokens.spacing(2)
                spacing: Tokens.spacing(2)
                FormGrid {
                    FieldRow {
                        label: qsTr("新名称")
                        TextField {
                            id: cloneName
                            objectName: "snapshotCloneName"
                            Layout.fillWidth: true
                        }
                    }
                    FieldRow {
                        label: qsTr("克隆方式")
                        D.Switch {
                            id: cloneLinked
                            objectName: "snapshotCloneLinked"
                            text: qsTr("链接克隆（快速，不复制磁盘）")
                        }
                    }
                    FieldRow {
                        label: qsTr("目标存储池")
                        ComboBox {
                            id: clonePoolCombo
                            objectName: "snapshotClonePool"
                            Layout.fillWidth: true
                            model: root.pools
                            textRole: "name"
                            enabled: root.pools.length > 0
                        }
                    }
                    FieldRow {
                        label: qsTr("操作")
                        RowLayout {
                            spacing: Tokens.spacing(2)
                            D.Button {
                                objectName: "snapshotCloneConfirm"
                                text: qsTr("克隆")
                                highlighted: true
                                onClicked: {
                                    var pool = ""
                                    if (clonePoolCombo.currentIndex >= 0 && root.pools.length > clonePoolCombo.currentIndex)
                                        pool = root.pools[clonePoolCombo.currentIndex].name || ""
                                    var err = SnapshotCtl ? SnapshotCtl.cloneDomain(cloneName.text, pool, cloneLinked.checked) : qsTr("快照控制器不可用")
                                    cloneError.text = err
                                    if (err === "")
                                        root.cloneVisible = false
                                }
                            }
                            D.Button {
                                objectName: "snapshotCloneCancel"
                                text: qsTr("取消")
                                onClicked: root.cloneVisible = false
                            }
                            Text {
                                id: cloneError
                                objectName: "snapshotCloneError"
                                color: Tokens.danger
                                font.pixelSize: 12
                            }
                        }
                    }
                }
                CollapsibleHelp {
                    Layout.fillWidth: true
                    text: qsTr("克隆会复制磁盘（保留内部快照），新域使用新 UUID、MAC 与磁盘路径；克隆后需手动开机。")
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Tokens.spacing(3)

            // 左侧：快照树（根「你在这里」+ 缩进/展开）
            ScrollView {
                Layout.preferredWidth: 320
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                SnapshotTree {
                    id: tree
                    width: parent.width
                    nodes: SnapshotCtl ? SnapshotCtl.tree : []
                    selectedName: SnapshotCtl ? SnapshotCtl.selectedName : ""
                    onSelected: function(name) { if (SnapshotCtl) SnapshotCtl.select(name) }
                }
            }

            Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Tokens.surface3 }

            // 右侧：选中快照详情
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: Tokens.spacing(2)

                PageHeader {
                    title: qsTr("快照详情")
                    subtitle: ""
                }
                FormGrid {
                    FieldRow {
                        label: qsTr("名称")
                        Text {
                            objectName: "snapshotDetailName"
                            color: Tokens.textPrimary
                            font.pixelSize: 13
                            text: (SnapshotCtl && SnapshotCtl.selectedName !== "") ? SnapshotCtl.selected.name : qsTr("未选择快照")
                        }
                    }
                    FieldRow {
                        label: qsTr("创建时间")
                        Text {
                            objectName: "snapshotDetailTime"
                            color: Tokens.textPrimary
                            font.pixelSize: 13
                            text: (SnapshotCtl && SnapshotCtl.selectedName !== "") ? (SnapshotCtl.selected.createdAt || "-") : "-"
                        }
                    }
                    FieldRow {
                        label: qsTr("所属虚拟机")
                        Text {
                            objectName: "snapshotDetailVm"
                            color: Tokens.textPrimary
                            font.pixelSize: 13
                            text: SnapshotCtl ? SnapshotCtl.domain : ""
                        }
                    }
                    FieldRow {
                        label: qsTr("可恢复状态")
                        StatusBadge {
                            objectName: "snapshotDetailMemoryBadge"
                            state: "saved"
                            customText: (SnapshotCtl && SnapshotCtl.selectedName !== "" && SnapshotCtl.selected.includesMemory)
                                        ? qsTr("含内存状态") : qsTr("仅磁盘状态")
                        }
                    }
                    FieldRow {
                        label: qsTr("说明")
                        Text {
                            objectName: "snapshotDetailDesc"
                            color: Tokens.textPrimary
                            font.pixelSize: 13
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                            text: (SnapshotCtl && SnapshotCtl.selectedName !== "") ? (SnapshotCtl.selected.description || qsTr("（无说明）")) : "-"
                        }
                    }
                }
                Text {
                    objectName: "snapshotStatusText"
                    Layout.fillWidth: true
                    color: Tokens.textSecondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                    text: SnapshotCtl ? SnapshotCtl.statusMessage : ""
                    visible: text !== ""
                }
                Item { Layout.fillHeight: true }
                CollapsibleHelp {
                    Layout.fillWidth: true
                    text: qsTr("删除快照不会删除虚拟机；存在子快照时子快照会保留并提升挂接。运行中回滚到不含内存的快照会自动关机。")
                }
            }
        }
    }

    // 回滚/删除二次确认（窗口内遮罩，锚定内容区）
    ModalConfirm {
        id: revertConfirm
        namePrefix: "snapshotRevertConfirm"
        anchors.fill: parent
        titleText: qsTr("回滚快照")
        confirmText: qsTr("确定回滚")
        danger: true
        onAccepted: if (SnapshotCtl && root.revertTarget !== "") SnapshotCtl.revertSnapshot(root.revertTarget)
    }

    ModalConfirm {
        id: deleteConfirm
        namePrefix: "snapshotDeleteConfirm"
        anchors.fill: parent
        titleText: qsTr("删除快照")
        confirmText: qsTr("确定删除")
        danger: true
        onAccepted: if (SnapshotCtl && root.deleteTarget !== "") SnapshotCtl.deleteSnapshot(root.deleteTarget, false)
    }
}
