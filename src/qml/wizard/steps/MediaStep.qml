// 新建向导第 2 步：安装介质（本地 ISO / 从 ISO 库选择 / 稍后安装）（设计图场景 7-2）
// 路径变更即通知 WizardCtl.setIsoPath：校验文件、osidentity 自动识别并回填 OS 步骤。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../../components"

Item {
    id: root
    objectName: "wizardMediaStep"
    readonly property var isoEntries: (typeof IsoCtl !== "undefined" && IsoCtl)
                                      ? IsoCtl.entries : []

    ColumnLayout {
        anchors.fill: parent
        spacing: Tokens.spacing(3)

        Text {
            text: qsTr("安装介质")
            color: Tokens.textPrimary
            font.pixelSize: 16
            font.bold: true
        }

        FormGrid {
            Layout.fillWidth: true
            FieldRow {
                label: qsTr("ISO 文件")
                TextField {
                    id: isoField
                    objectName: "wizardIsoPath"
                    Layout.fillWidth: true
                    enabled: !(WizardCtl && WizardCtl.isoLater)
                    placeholderText: qsTr("/path/to/install.iso")
                    text: WizardCtl ? WizardCtl.isoPath : ""
                    onTextChanged: if (WizardCtl && text !== WizardCtl.isoPath)
                                       WizardCtl.isoPath = text
                }
            }
            FieldRow {
                label: qsTr("从 ISO 库选择")
                ComboBox {
                    objectName: "wizardIsoLibrary"
                    Layout.fillWidth: true
                    enabled: !(WizardCtl && WizardCtl.isoLater)
                    model: root.isoEntries
                    textRole: "fileName"
                    onActivated: function(index) {
                        var entry = root.isoEntries[index];
                        if (entry && entry.path && WizardCtl)
                            WizardCtl.isoPath = entry.path;
                    }
                }
            }
        }

        D.Switch {
            objectName: "wizardLaterIso"
            text: qsTr("稍后安装操作系统")
            checked: WizardCtl ? WizardCtl.isoLater : false
            onCheckedChanged: if (WizardCtl && checked !== WizardCtl.isoLater)
                                  WizardCtl.isoLater = checked
        }

        Text {
            objectName: "wizardIsoHint"
            Layout.fillWidth: true
            text: WizardCtl ? WizardCtl.isoHint : ""
            color: Tokens.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
        Text {
            objectName: "wizardDetectedOs"
            Layout.fillWidth: true
            visible: text !== ""
            text: (WizardCtl && WizardCtl.detectedOsLabel !== "")
                  ? qsTr("已识别：%1").arg(WizardCtl.detectedOsLabel) : ""
            color: Tokens.success
            font.pixelSize: 12
        }
        CollapsibleHelp {
            Layout.fillWidth: true
            text: qsTr("支持本地 .iso 文件；若文件对 qemu 用户不可读，创建时会自动导入所选存储池。")
        }
        Item { Layout.fillHeight: true }
    }
}
