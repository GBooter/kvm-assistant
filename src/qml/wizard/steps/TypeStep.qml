// 新建向导第 1 步：配置类型（典型 / 自定义）（设计图场景 7-1）
// 典型：仅关键项；自定义：额外暴露显卡/磁盘格式等高级项（HardwareStep 按 WizardCtl.configType 切换）。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../../components"

Item {
    id: root
    objectName: "wizardTypeStep"

    ColumnLayout {
        anchors.fill: parent
        spacing: Tokens.spacing(3)

        Text {
            text: qsTr("选择配置类型")
            color: Tokens.textPrimary
            font.pixelSize: 16
            font.bold: true
        }
        Text {
            Layout.fillWidth: true
            text: qsTr("典型配置只需填写关键项即可创建；自定义配置可额外调整显卡、磁盘格式、固件与网络等选项。")
            color: Tokens.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(3)

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Tokens.spacing(2)
                D.Button {
                    objectName: "wizardTypeTypical"
                    Layout.fillWidth: true
                    text: qsTr("典型（推荐）")
                    checked: WizardCtl ? WizardCtl.configType === "typical" : true
                    onClicked: if (WizardCtl) WizardCtl.configType = "typical"
                }
                Text {
                    Layout.fillWidth: true
                    text: qsTr("仅配置关键项：安装介质、系统类型、名称和位置、CPU/内存/磁盘。")
                    color: Tokens.textSecondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Tokens.spacing(2)
                D.Button {
                    objectName: "wizardTypeCustom"
                    Layout.fillWidth: true
                    text: qsTr("自定义（高级）")
                    checked: WizardCtl ? WizardCtl.configType === "custom" : false
                    onClicked: if (WizardCtl) WizardCtl.configType = "custom"
                }
                Text {
                    Layout.fillWidth: true
                    text: qsTr("在典型配置基础上，额外显示显卡型号、磁盘格式与网络适配器等高级项。")
                    color: Tokens.textSecondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }
        }
        Item { Layout.fillHeight: true }
    }
}
