// 新建向导第 3 步：客户机操作系统（osidentity 自动识别 + 手动选择 + UEFI/TPM 提示）（设计图场景 7-3）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../../components"

Item {
    id: root
    objectName: "wizardOsStep"

    ColumnLayout {
        anchors.fill: parent
        spacing: Tokens.spacing(3)

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            Text {
                text: qsTr("客户机操作系统")
                color: Tokens.textPrimary
                font.pixelSize: 16
                font.bold: true
                Layout.fillWidth: true
            }
            StatusBadge {
                objectName: "wizardFirmwareBadge"
                state: "saved"
                customText: qsTr("固件：%1").arg(WizardCtl ? WizardCtl.firmwareLabel : "")
            }
        }
        Text {
            objectName: "wizardOsHint"
            Layout.fillWidth: true
            text: WizardCtl ? WizardCtl.osHint : ""
            color: Tokens.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }

        ScrollView {
            id: osScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            GridLayout {
                width: osScroll.availableWidth
                columns: 2
                columnSpacing: Tokens.spacing(2)
                rowSpacing: Tokens.spacing(2)
                Repeater {
                    model: WizardCtl ? WizardCtl.osOptions : []
                    delegate: D.Button {
                        objectName: "wizardOs_" + (modelData.id || "")
                        Layout.fillWidth: true
                        text: modelData.label || ""
                        checked: WizardCtl ? WizardCtl.os === modelData.id : false
                        onClicked: if (WizardCtl) WizardCtl.os = modelData.id
                    }
                }
            }
        }
    }
}
