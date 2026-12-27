// 新建向导第 1 步：配置类型（典型 / 自定义）（设计图场景 7-1）
// 典型：仅关键项；自定义：额外暴露显卡/磁盘格式等高级项（HardwareStep 按 WizardCtl.configType 切换）。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "../../dtk" as D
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
            font.pixelSize: Tokens.fontSubtitle
            font.bold: true
        }
        Text {
            Layout.fillWidth: true
            text: qsTr("典型配置只需填写关键项即可创建；自定义配置可额外调整显卡、磁盘格式、固件与网络等选项。")
            color: Tokens.textSecondary
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
        }

        // 阶段 4：两张等宽等高选项卡片铺满内容区，消除首步顶部密集、下方大片空白的失衡感。
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Tokens.spacing(3)

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: Tokens.radiusLg
                color: WizardCtl && WizardCtl.configType === "typical" ? Tokens.selectedBg : Tokens.surface
                border.color: WizardCtl && WizardCtl.configType === "typical" ? Tokens.selectedBorder : Tokens.border
                border.width: 1
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Tokens.spacing(4)
                    spacing: Tokens.spacing(2)
                    Rectangle {
                        Layout.preferredWidth: 40
                        Layout.preferredHeight: 40
                        radius: Tokens.radiusLg
                        color: WizardCtl && WizardCtl.configType === "typical" ? Tokens.selectedBgHover : Tokens.surface2
                        Icon {
                            anchors.centerIn: parent
                            name: "check"
                            size: Tokens.iconHero
                            color: Tokens.brand
                            Accessible.ignored: true
                        }
                    }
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
                        font.pixelSize: Tokens.fontSmall
                        wrapMode: Text.Wrap
                    }
                    Item { Layout.fillHeight: true }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: Tokens.radiusLg
                color: WizardCtl && WizardCtl.configType === "custom" ? Tokens.selectedBg : Tokens.surface
                border.color: WizardCtl && WizardCtl.configType === "custom" ? Tokens.selectedBorder : Tokens.border
                border.width: 1
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Tokens.spacing(4)
                    spacing: Tokens.spacing(2)
                    Rectangle {
                        Layout.preferredWidth: 40
                        Layout.preferredHeight: 40
                        radius: Tokens.radiusLg
                        color: WizardCtl && WizardCtl.configType === "custom" ? Tokens.selectedBgHover : Tokens.surface2
                        Icon {
                            anchors.centerIn: parent
                            name: "gear"
                            size: Tokens.iconHero
                            color: Tokens.brand
                            Accessible.ignored: true
                        }
                    }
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
                        font.pixelSize: Tokens.fontSmall
                        wrapMode: Text.Wrap
                    }
                    Item { Layout.fillHeight: true }
                }
            }
        }
    }
}
