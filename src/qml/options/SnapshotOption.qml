// 设置 › 选项 › 快照（独立 ScrollView，【方案】§7.3-6；完整能力在快照管理器）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

ScrollView {
    id: root
    objectName: "snapshotSectionScroll"
    contentWidth: availableWidth
    clip: true

    ColumnLayout {
        width: root.availableWidth
        spacing: Tokens.spacing(3)

        PageHeader {
            title: qsTr("快照")
            subtitle: qsTr("快照不是备份；快照链越深性能越差。cdrom/ISO 不参与快照。")
        }

        Banner {
            objectName: "snapshotGateBanner"
            Layout.fillWidth: true
            kind: ConfigCtl && ConfigCtl.snapshotAllowed ? "info" : "warning"
            visible: ConfigCtl && ConfigCtl.loaded
            message: ConfigCtl ? ConfigCtl.snapshotGateReason : ""
        }

        SectionTitle { text: qsTr("最近快照") }
        Column {
            objectName: "snapshotRecentList"
            Layout.fillWidth: true
            spacing: 2
            Repeater {
                model: ConfigCtl ? ConfigCtl.snapshots : []
                delegate: Rectangle {
                    objectName: "snapshotOption_" + (modelData.name || "")
                    visible: index < 5
                    width: parent.width
                    height: 32
                    color: "transparent"
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Tokens.spacing(1)
                        spacing: Tokens.spacing(2)
                        Text {
                            text: (modelData.current ? qsTr("%1（当前）").arg(modelData.name) : modelData.name)
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontLabel
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                        Text {
                            text: modelData.createdAt || ""
                            color: Tokens.textTertiary
                            font.pixelSize: Tokens.fontSmall
                        }
                    }
                }
            }
            Text {
                objectName: "snapshotRecentEmpty"
                visible: !ConfigCtl || ConfigCtl.snapshots.length === 0
                text: qsTr("尚无快照")
                color: Tokens.textTertiary
                font.pixelSize: Tokens.fontLabel
            }
        }

        RowLayout {
            spacing: Tokens.spacing(2)
            D.Button {
                objectName: "openSnapshotManager"
                text: qsTr("打开快照管理器…")
                highlighted: true
                onClicked: if (Shell) {
                    Shell.selectDomain(ConfigCtl ? ConfigCtl.domain : Shell.selectedDomain)
                    Shell.snapshotRequested()
                }
            }
            D.Button {
                objectName: "probeSnapshotOption"
                text: qsTr("检测快照能力")
                enabled: ConfigCtl && ConfigCtl.isShutoff
                onClicked: if (ConfigCtl) ConfigCtl.probeSnapshot()
            }
        }
    }
}
