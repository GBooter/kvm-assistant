// 设置 › 硬件 › 硬盘（独立 ScrollView）。CD/DVD 已拆到 CdromSection.qml（以光驱为中心重设计）。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

Item {
    id: root
    objectName: "diskSectionRoot"
    property string mode: "disk"            // 保留兼容字段；本组件只承载硬盘分节
    property string selectedTarget: ""
    // 本地即时反馈（校验错误/「正在…」/成功）；不直接改 Text.text，保持与 statusMessage 的绑定。
    property string localStatus: ""
    function setStatus(msg) {
        root.localStatus = msg
    }
    readonly property var filteredDisks: {
        if (!ConfigCtl)
            return []
        var out = []
        for (var i = 0; i < ConfigCtl.disks.length; ++i) {
            var d = ConfigCtl.disks[i]
            if (!d.isCdrom)
                out.push(d)
        }
        return out
    }

    function statusTextFor(err, okText) {
        return (err && err !== "") ? err : okText
    }

    ScrollView {
        id: scroll
        objectName: "diskSectionScroll"
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: scroll.availableWidth
            spacing: Tokens.spacing(3)

            PageHeader {
                title: qsTr("硬盘")
                subtitle: qsTr("磁盘增删改需在关机状态下进行；运行中相关操作已置灰。")
            }

            SectionTitle { text: qsTr("磁盘列表") }

            // 设备表（自建 ListView/Repeater，Q3 不引 TreeView/TableView）
            Column {
                objectName: "diskList"
                Layout.fillWidth: true
                spacing: 2
                Repeater {
                    model: root.filteredDisks
                    delegate: Rectangle {
                        objectName: "configDiskRow_" + (modelData.target || "")
                        width: parent.width
                        height: 34
                        radius: Tokens.radiusSm
                        color: root.selectedTarget === modelData.target ? Tokens.surface3 : "transparent"
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Tokens.spacing(2)
                            anchors.rightMargin: Tokens.spacing(2)
                            spacing: Tokens.spacing(2)
                            Text { text: modelData.target || "-"; color: Tokens.textPrimary; font.pixelSize: Tokens.fontLabel; Layout.preferredWidth: 52 }
                            Text { text: modelData.bus || "-"; color: Tokens.textSecondary; font.pixelSize: Tokens.fontLabel; Layout.preferredWidth: 52 }
                            Text { text: (modelData.capacityGiB || 0) + " GiB"; color: Tokens.textPrimary; font.pixelSize: Tokens.fontLabel; Layout.preferredWidth: 70 }
                            Text { text: modelData.format || "-"; color: Tokens.textTertiary; font.pixelSize: Tokens.fontSmall; Layout.preferredWidth: 46 }
                            Text {
                                text: modelData.path || "-"
                                color: Tokens.textTertiary
                                font.pixelSize: Tokens.fontSmall
                                elide: Text.ElideMiddle
                                Layout.fillWidth: true
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: root.selectedTarget = modelData.target || ""
                        }
                    }
                }
                Text {
                    objectName: "diskEmptyText"
                    visible: root.filteredDisks.length === 0
                    text: qsTr("没有磁盘")
                    color: Tokens.textTertiary
                    font.pixelSize: Tokens.fontLabel
                }
            }

            // 状态反馈（错误/提示）
            Text {
                id: diskSectionStatus
                objectName: "diskSectionStatus"
                Layout.fillWidth: true
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontSmall
                wrapMode: Text.Wrap
                text: root.localStatus !== "" ? root.localStatus
                                              : (ConfigCtl ? ConfigCtl.statusMessage : "")
                visible: text !== ""
            }
            Connections {
                target: (typeof ConfigCtl !== "undefined" && ConfigCtl) ? ConfigCtl : null
                function onStatusMessageChanged() { root.localStatus = "" }
            }

            // ---- 硬盘动作 ----
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Tokens.spacing(2)

                SectionTitle { text: qsTr("添加磁盘") }
                FormGrid {
                    FieldRow {
                        label: qsTr("存储池")
                        ComboBox {
                            objectName: "diskAddPool"
                            Accessible.name: qsTr("存储池")
                            Layout.fillWidth: true
                            enabled: ConfigCtl && ConfigCtl.isShutoff
                            opacity: enabled ? 1.0 : Tokens.disabledOpacity
                            model: ConfigCtl ? ConfigCtl.pools : []
                            textRole: "name"
                        }
                    }
                    FieldRow {
                        label: qsTr("容量")
                        SizeField {
                            objectName: "diskAddSize"
                            unitObjectName: "diskAddUnitCombo"
                            Layout.fillWidth: true
                            editable: ConfigCtl && ConfigCtl.isShutoff
                            baseUnit: "GB"
                            units: ["MB", "GB", "TB"]
                            minimum: 1
                            maximum: 2048
                            step: 1
                            quantum: 1
                            value: 20
                        }
                    }
                    FieldRow {
                        label: qsTr("操作")
                        RowLayout {
                            spacing: Tokens.spacing(2)
                            D.Button {
                                objectName: "addDiskButton"
                                text: qsTr("添加磁盘…")
                                enabled: ConfigCtl && ConfigCtl.isShutoff
                                onClicked: {
                                    var pool = diskAddPool.currentText
                                    var err = ConfigCtl.addDisk(pool, Math.round(diskAddSize.value))
                                    root.setStatus(root.statusTextFor(err, qsTr("正在添加磁盘…")))
                                }
                            }
                            D.Button {
                                objectName: "resizeDiskButton"
                                text: qsTr("扩容所选 +8 GiB")
                                enabled: ConfigCtl && ConfigCtl.isShutoff && root.selectedTarget !== ""
                                onClicked: {
                                    var cur = 0
                                    for (var i = 0; i < ConfigCtl.disks.length; ++i)
                                        if (ConfigCtl.disks[i].target === root.selectedTarget)
                                            cur = ConfigCtl.disks[i].capacityGiB
                                    var err = ConfigCtl.resizeDisk(root.selectedTarget, cur + 8)
                                    root.setStatus(root.statusTextFor(err, qsTr("正在扩容磁盘…")))
                                }
                            }
                            D.Button {
                                objectName: "migrateDiskButton"
                                text: qsTr("迁移存储…")
                                enabled: ConfigCtl && ConfigCtl.isShutoff
                                         && root.selectedTarget !== "" && diskAddPool.currentText !== ""
                                onClicked: root.setStatus(root.statusTextFor(
                                    ConfigCtl.migrateDisks(diskAddPool.currentText, false), qsTr("正在迁移磁盘…")))
                            }
                            D.Button {
                                objectName: "removeDiskButton"
                                text: qsTr("移除磁盘")
                                enabled: ConfigCtl && ConfigCtl.isShutoff && root.selectedTarget !== ""
                                onClicked: diskRemoveConfirm.open()
                            }
                        }
                    }
                }
                CollapsibleHelp {
                    text: qsTr("扩容后需在客户机内扩展分区/文件系统（Linux：growpart + resize2fs/xfs_growfs；Windows：磁盘管理）。")
                    Layout.fillWidth: true
                }
            }
        }
    }

    // 设置窗口内二次确认用覆盖层（避免在子页 Loader 内嵌独立 DialogWindow 带来生命周期问题）。
    ModalConfirm {
        id: diskRemoveConfirm
        namePrefix: "diskRemoveConfirm"
        anchors.fill: parent
        titleText: qsTr("移除磁盘")
        message: qsTr("确定移除磁盘 %1 吗？磁盘卷默认保留，可在存储池中手动清理。").arg(root.selectedTarget)
        danger: true
        onAccepted: root.setStatus(root.statusTextFor(
            ConfigCtl.removeDisk(root.selectedTarget, false), qsTr("正在移除磁盘…")))
    }
}
