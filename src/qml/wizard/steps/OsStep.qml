// 新建向导第 3 步：客户机操作系统（osidentity 自动识别 + 手动选择 + UEFI/TPM 提示）（设计图场景 7-3）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../../dtk" as D
import "../../components"

Item {
    id: root
    objectName: "wizardOsStep"

    readonly property int firmwareIndex: {
        var list = (typeof WizardCtl !== "undefined" && WizardCtl) ? WizardCtl.firmwareOptions : [];
        var current = (typeof WizardCtl !== "undefined" && WizardCtl) ? WizardCtl.firmware : "BIOS";
        for (var i = 0; i < list.length; ++i) {
            if (list[i].value === current)
                return i;
        }
        return 0;
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Tokens.spacing(3)

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            Text {
                text: qsTr("客户机操作系统")
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontSubtitle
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
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            Text {
                text: qsTr("固件")
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontSmall
            }
            ComboBox {
                id: firmwareCombo
                objectName: "wizardFirmwareCombo"
                Accessible.name: qsTr("固件")
                Layout.fillWidth: true
                Layout.preferredWidth: 260
                Layout.minimumWidth: 180
                Layout.maximumWidth: 320
                model: WizardCtl ? WizardCtl.firmwareOptions : []
                textRole: "label"
                currentIndex: root.firmwareIndex
                onActivated: function(index) {
                    var option = model[index];
                    if (option && option.enabled === true && WizardCtl)
                        WizardCtl.firmware = option.value;
                    firmwareCombo.currentIndex = root.firmwareIndex;
                }
            }
        }
        Text {
            objectName: "wizardFirmwareHint"
            Layout.fillWidth: true
            text: WizardCtl ? WizardCtl.firmwareHint : ""
            color: Tokens.textSecondary
            font.pixelSize: Tokens.fontCaption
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
