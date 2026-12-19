// 关于对话框（帮助 › 关于；【分配】§2.1/§3.11）：应用名、版本、许可证与主页。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../components"

D.DialogWindow {
    id: root
    objectName: "aboutDialog"
    visible: false
    title: qsTr("关于 KVM 助手")
    width: 460; height: 300
    modality: Qt.ApplicationModal

    function open() { visible = true }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Tokens.spacing(4)
        spacing: Tokens.spacing(2)

        Text {
            objectName: "aboutTitle"
            text: qsTr("KVM 助手")
            color: Tokens.textPrimary
            font.pixelSize: 20
            font.bold: true
        }
        Text {
            objectName: "aboutVersion"
            text: qsTr("版本 %1").arg(Qt.application.version || "—")
            color: Tokens.textSecondary
            font.pixelSize: 13
        }
        Text {
            objectName: "aboutDescription"
            Layout.fillWidth: true
            text: qsTr("deepin 上的 KVM 虚拟机助手：环境检查、虚拟机生命周期管理、向导安装、存储池与 ISO 镜像管理。")
            color: Tokens.textPrimary
            font.pixelSize: 13
            wrapMode: Text.Wrap
        }
        Text {
            objectName: "aboutLicense"
            text: qsTr("许可证：GPL-3.0-or-later")
            color: Tokens.textSecondary
            font.pixelSize: 12
        }
        Text {
            objectName: "aboutHomepage"
            text: qsTr("主页：%1").arg("https://github.com/kvmassistant/kvm-assistant")
            color: Tokens.textSecondary
            font.pixelSize: 12
        }
        Item { Layout.fillHeight: true }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            D.Button {
                objectName: "aboutClose"
                text: qsTr("关闭")
                highlighted: true
                onClicked: root.visible = false
            }
        }
    }
}
