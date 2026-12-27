// 串口控制台：直接经 libvirt 串口流显示客户机文本输出，不依赖客户机图形栈。
// 系统升级时 Xorg/gdm 会重启导致 SPICE 画面全黑，但 apt/dnf 的日志仍可从这里看到。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

Item {
    id: root
    objectName: "serialConsoleView"

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Tokens.spacing(3)
        spacing: Tokens.spacing(2)

        RowLayout {
            Layout.fillWidth: true
            Text {
                text: qsTr("串口控制台")
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontSubtitle
                font.bold: true
                Layout.fillWidth: true
            }
            ComboBox {
                id: domainCombo
                objectName: "serialDomainCombo"
                Accessible.name: qsTr("目标虚拟机")
                Layout.fillWidth: true
                Layout.preferredWidth: 220
                Layout.minimumWidth: 140
                Layout.maximumWidth: 280
                model: (typeof SerialCtl !== "undefined" && SerialCtl) ? SerialCtl.domains : []
                enabled: !(typeof SerialCtl !== "undefined" && SerialCtl && SerialCtl.connected)
            }
            D.Button {
                id: openBtn
                objectName: "serialOpenButton"
                text: qsTr("打开")
                enabled: typeof SerialCtl !== "undefined" && SerialCtl && !SerialCtl.connected && domainCombo.currentText !== ""
                onClicked: SerialCtl.open(domainCombo.currentText)
            }
            D.Button {
                objectName: "serialCloseButton"
                text: qsTr("断开")
                enabled: typeof SerialCtl !== "undefined" && SerialCtl && SerialCtl.connected
                onClicked: SerialCtl.close()
            }
        }

        Text {
            objectName: "serialStatus"
            Layout.fillWidth: true
            text: (typeof SerialCtl !== "undefined" && SerialCtl) ? SerialCtl.status : ""
            color: Tokens.textSecondary
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: Tokens.menuBg
            border.color: Tokens.border
            border.width: 1
            radius: Tokens.radiusSm

            ScrollView {
                anchors.fill: parent
                anchors.margins: 8
                TextArea {
                    id: outputArea
                    objectName: "serialOutput"
                    Accessible.name: qsTr("串口输出")
                    readOnly: true
                    text: (typeof SerialCtl !== "undefined" && SerialCtl) ? SerialCtl.output : ""
                    color: Tokens.textPrimary
                    font.family: "monospace"
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: TextEdit.WrapAnywhere
                    selectByMouse: true
                    onTextChanged: cursorPosition = length
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            TextField {
                id: commandField
                objectName: "serialCommand"
                Accessible.name: qsTr("串口命令")
                Layout.fillWidth: true
                placeholderText: qsTr("输入命令后回车发送到客户机串口…")
                enabled: typeof SerialCtl !== "undefined" && SerialCtl && SerialCtl.connected
                onAccepted: {
                    if (typeof SerialCtl !== "undefined" && SerialCtl && text !== "") {
                        SerialCtl.send(text)
                        text = ""
                    }
                }
            }
        }
    }
}
