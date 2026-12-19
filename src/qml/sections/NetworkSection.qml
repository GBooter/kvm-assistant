// 设置 › 硬件 › 网络适配器（独立 ScrollView，【方案】§7.3-6）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../components"

ScrollView {
    id: root
    objectName: "networkSectionScroll"
    property string selectedMac: ""
    contentWidth: availableWidth
    clip: true

    ColumnLayout {
        width: root.availableWidth
        spacing: Tokens.spacing(3)

        PageHeader {
            title: qsTr("网络适配器")
            subtitle: qsTr("选择上网方式或管理多块网卡；新增/移除为即时操作。")
        }

        SectionTitle { text: qsTr("上网方式") }
        FormGrid {
            FieldRow {
                label: qsTr("NAT 网络")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    D.Button {
                        objectName: "connectNatButton"
                        text: qsTr("一键接入 NAT（能上网，推荐）")
                        onClicked: ConfigCtl.connectNat()
                    }
                    D.Button {
                        objectName: "connectHostOnlyButton"
                        text: qsTr("接入仅主机（Host-Only，不能上外网）")
                        onClicked: ConfigCtl.connectHostOnly()
                    }
                }
            }
            FieldRow {
                label: qsTr("桥接网络")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    D.Button {
                        objectName: "bridgeButton"
                        text: qsTr("桥接（局域网可见）")
                        enabled: false
                    }
                    Text {
                        text: qsTr("宿主仅无线网卡，桥接入口灰置，二期提供。")
                        color: Tokens.textTertiary
                        font.pixelSize: 12
                    }
                }
            }
            FieldRow {
                label: qsTr("IP 地址")
                Text {
                    objectName: "configIpLabel"
                    color: Tokens.textPrimary
                    font.pixelSize: 13
                    text: (ConfigCtl && ConfigCtl.detail.ip) ? ConfigCtl.detail.ip : "-"
                }
            }
        }

        SectionTitle { text: qsTr("网卡列表") }

        Column {
            objectName: "nicList"
            Layout.fillWidth: true
            spacing: 2
            Repeater {
                model: ConfigCtl ? ConfigCtl.nics : []
                delegate: Rectangle {
                    objectName: "configNicRow_" + (modelData.mac || "")
                    width: parent.width
                    height: 34
                    radius: Tokens.radius(6)
                    color: root.selectedMac === modelData.mac ? Tokens.surface3 : "transparent"
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Tokens.spacing(2)
                        anchors.rightMargin: Tokens.spacing(2)
                        spacing: Tokens.spacing(2)
                        Text { text: modelData.mac || "-"; color: Tokens.textPrimary; font.pixelSize: 12; Layout.preferredWidth: 150 }
                        Text { text: modelData.model || "-"; color: Tokens.textSecondary; font.pixelSize: 12; Layout.preferredWidth: 70 }
                        Text { text: modelData.type || "-"; color: Tokens.textSecondary; font.pixelSize: 12; Layout.preferredWidth: 70 }
                        Text { text: modelData.source || "-"; color: Tokens.textPrimary; font.pixelSize: 12; Layout.preferredWidth: 90 }
                        Text { text: modelData.ip || "-"; color: Tokens.textTertiary; font.pixelSize: 12; Layout.fillWidth: true }
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: root.selectedMac = modelData.mac || ""
                    }
                }
            }
            Text {
                objectName: "nicEmptyText"
                visible: !ConfigCtl || ConfigCtl.nics.length === 0
                text: qsTr("没有网卡")
                color: Tokens.textTertiary
                font.pixelSize: 13
            }
        }

        Text {
            id: networkStatus
            objectName: "networkStatus"
            Layout.fillWidth: true
            color: Tokens.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
            text: ConfigCtl ? ConfigCtl.statusMessage : ""
        }

        SectionTitle { text: qsTr("添加 / 移除网卡") }
        FormGrid {
            FieldRow {
                label: qsTr("网卡型号")
                ComboBox {
                    objectName: "nicModelCombo"
                    Layout.fillWidth: true
                    model: ConfigCtl ? ConfigCtl.nicModels : []
                }
            }
            FieldRow {
                label: qsTr("网络")
                TextField {
                    objectName: "nicNetworkField"
                    Layout.fillWidth: true
                    text: qsTr("default")
                }
            }
            FieldRow {
                label: qsTr("MAC（可空）")
                TextField {
                    objectName: "nicMacField"
                    Layout.fillWidth: true
                    placeholderText: qsTr("留空自动生成")
                }
            }
            FieldRow {
                label: qsTr("操作")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    D.Button {
                        objectName: "addNicButton"
                        text: qsTr("添加网卡…")
                        onClicked: networkStatus.text = ConfigCtl.addNic(nicModelCombo.currentText,
                                                                         nicMacField.text, nicNetworkField.text)
                    }
                    D.Button {
                        objectName: "removeNicButton"
                        text: qsTr("移除网卡")
                        enabled: root.selectedMac !== ""
                        onClicked: networkStatus.text = ConfigCtl.removeNic(root.selectedMac)
                    }
                }
            }
        }
    }
}
