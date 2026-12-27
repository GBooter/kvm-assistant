// 快照管理器模态（【方案】§7.3-7、【分配】§3.6）：
// 顶部动作条（拍摄/转到/克隆/删除/关闭）+ 左侧快照树（根「你在这里」/缩进/展开）
// + 右侧详情 + 分钟级确认（转到/删除二次确认）。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

D.DialogWindow {
    id: root
    objectName: "snapshotManager"
    visible: false
    // 响应式尺寸：不超过可用屏幕，并声明最小尺寸以启用边缘缩放。
    width: Math.min(880, Math.max(720, Screen.width - 48))
    height: Math.min(600, Math.max(480, Screen.height - 48))
    minimumWidth: 720
    minimumHeight: 480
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
        spacing: 0

        // 顶部动作条（设计稿 snap-tool：surface 底 + 底部描边）
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 44
            color: Tokens.surface
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.border }
            RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 6
            D.Button {
                objectName: "snapshotCreateButton"
                height: Tokens.controlHeightSm
                text: qsTr("拍摄快照")
                highlighted: true
                onClicked: { root.createVisible = !root.createVisible; snapCreateError.text = "" }
            }
            D.Button {
                objectName: "snapshotRevertButton"
                height: Tokens.controlHeightSm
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
                height: Tokens.controlHeightSm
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
                height: Tokens.controlHeightSm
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
                height: Tokens.controlHeightSm
                text: qsTr("刷新")
                flat: true
                onClicked: if (SnapshotCtl) SnapshotCtl.refresh()
            }
            Item { Layout.fillWidth: true }
            D.Button {
                objectName: "snapshotCloseButton"
                text: qsTr("关闭")
                flat: true
                height: Tokens.controlHeightSm
                onClicked: root.visible = false
            }
            }
        }

        // 快照能力门控提示
        Banner {
            objectName: "snapshotGateBanner"
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.topMargin: 8
            kind: (SnapshotCtl && SnapshotCtl.gateAllowed) ? "info" : "warning"
            visible: SnapshotCtl && SnapshotCtl.loaded
            message: SnapshotCtl ? SnapshotCtl.gateReason : ""
        }

        // 拍摄快照表单（名称/说明/含内存状态）
        Rectangle {
            objectName: "snapshotCreatePane"
            visible: root.createVisible
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            color: Tokens.surface2
            radius: Tokens.radiusMd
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
                            Accessible.name: qsTr("名称")
                            Layout.fillWidth: true
                        }
                    }
                    FieldRow {
                        label: qsTr("说明")
                        TextField {
                            id: snapCreateDesc
                            objectName: "snapshotCreateDescription"
                            Accessible.name: qsTr("说明")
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
                                font.pixelSize: Tokens.fontSmall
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
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            color: Tokens.surface2
            radius: Tokens.radiusMd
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
                            Accessible.name: qsTr("新名称")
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
                    Text {
                        visible: cloneLinked.checked
                        Layout.fillWidth: true
                        color: Tokens.warning
                        font.pixelSize: Tokens.fontCaption
                        wrapMode: Text.Wrap
                        text: qsTr("链接克隆与源虚拟机共用可写基础盘，不能同时开机；需要同时运行请选择完整克隆。")
                    }
                    FieldRow {
                        label: qsTr("目标存储池")
                        ComboBox {
                            id: clonePoolCombo
                            objectName: "snapshotClonePool"
                            Accessible.name: qsTr("目标存储池")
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
                                font.pixelSize: Tokens.fontSmall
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
            Layout.topMargin: 8
            spacing: 0

            // 左侧：快照树（设计稿 snap-body 左栏 330px surface + 右边框；对话框变窄时为详情让位）
            Rectangle {
                Layout.preferredWidth: Math.max(240, Math.min(330, root.width - 550))
                Layout.minimumWidth: 240
                Layout.maximumWidth: 330
                Layout.fillHeight: true
                color: Tokens.surface
                Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Tokens.border }
                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 8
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
            }

            // 右侧：选中快照详情
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                Layout.topMargin: 14
                Layout.bottomMargin: 12
                spacing: 10

                PageHeader {
                    titleSize: 15
                    title: qsTr("快照详情")
                    subtitle: ""
                }
                FormGrid {
                    FieldRow {
                        label: qsTr("名称")
                        Text {
                            objectName: "snapshotDetailName"
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontLabel
                            text: (SnapshotCtl && SnapshotCtl.selectedName !== "") ? SnapshotCtl.selected.name : qsTr("未选择快照")
                        }
                    }
                    FieldRow {
                        label: qsTr("创建时间")
                        Text {
                            objectName: "snapshotDetailTime"
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontLabel
                            text: (SnapshotCtl && SnapshotCtl.selectedName !== "") ? (SnapshotCtl.selected.createdAt || "-") : "-"
                        }
                    }
                    FieldRow {
                        label: qsTr("所属虚拟机")
                        Text {
                            objectName: "snapshotDetailVm"
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontLabel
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
                            font.pixelSize: Tokens.fontLabel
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
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                    text: SnapshotCtl ? SnapshotCtl.statusMessage : ""
                    visible: text !== ""
                }
                Item { Layout.fillHeight: true }
                CollapsibleHelp {
                    Layout.fillWidth: true
                    // 阶段 4：底部安全说明默认完整展开，避免长句被单行 elide 截断；用户仍可手动收起。
                    expanded: true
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
