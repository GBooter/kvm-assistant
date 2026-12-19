// 新建向导第 4 步：名称和位置（域名 / 所属文件夹 / 存储池默认回退 / 磁盘格式）（设计图场景 7-4）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../../components"

Item {
    id: root
    objectName: "wizardLocationStep"

    function folderChoices() {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        var choices = [{ name: "", label: qsTr("未分类") }];
        var folders = (typeof WizardCtl !== "undefined" && WizardCtl) ? WizardCtl.folders : [];
        for (var i = 0; i < folders.length; ++i)
            choices.push({ name: folders[i], label: folders[i] });
        return choices;
    }
    function folderIndex() {
        if (typeof WizardCtl === "undefined" || !WizardCtl)
            return 0;
        var choices = folderChoices();
        for (var i = 0; i < choices.length; ++i) {
            if (choices[i].name === WizardCtl.folder)
                return i;
        }
        return 0;
    }
    function poolIndex() {
        if (typeof WizardCtl === "undefined" || !WizardCtl)
            return 0;
        var pools = WizardCtl.pools;
        for (var i = 0; i < pools.length; ++i) {
            if (pools[i].name === WizardCtl.poolName)
                return i;
        }
        return 0;
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Tokens.spacing(3)

        Text {
            text: qsTr("名称和位置")
            color: Tokens.textPrimary
            font.pixelSize: 16
            font.bold: true
        }

        FormGrid {
            Layout.fillWidth: true
            FieldRow {
                label: qsTr("虚拟机名称")
                TextField {
                    objectName: "wizardName"
                    Layout.fillWidth: true
                    placeholderText: qsTr("字母、数字、点、下划线、连字符")
                    text: WizardCtl ? WizardCtl.name : ""
                    onTextChanged: if (WizardCtl && text !== WizardCtl.name)
                                       WizardCtl.name = text
                }
            }
            FieldRow {
                label: qsTr("所属文件夹")
                ComboBox {
                    objectName: "wizardFolder"
                    Layout.fillWidth: true
                    model: root.folderChoices()
                    textRole: "label"
                    currentIndex: root.folderIndex()
                    onActivated: function(index) {
                        var choices = root.folderChoices();
                        if (index >= 0 && index < choices.length && WizardCtl)
                            WizardCtl.folder = choices[index].name;
                    }
                }
            }
            FieldRow {
                label: qsTr("存储位置")
                ComboBox {
                    objectName: "wizardPool"
                    Layout.fillWidth: true
                    model: WizardCtl ? WizardCtl.pools : []
                    textRole: "name"
                    currentIndex: root.poolIndex()
                    onActivated: function(index) {
                        if (WizardCtl && model && index >= 0 && index < model.length)
                            WizardCtl.poolName = model[index].name;
                    }
                }
            }
            FieldRow {
                label: qsTr("磁盘格式")
                ComboBox {
                    objectName: "wizardDiskFormat"
                    Layout.fillWidth: true
                    model: ["qcow2", "raw"]
                    currentIndex: (WizardCtl && WizardCtl.diskFormat === "raw") ? 1 : 0
                    onActivated: function(index) {
                        if (WizardCtl)
                            WizardCtl.diskFormat = model[index];
                    }
                }
            }
        }

        Text {
            objectName: "wizardPoolHint"
            Layout.fillWidth: true
            text: WizardCtl ? WizardCtl.poolHint : ""
            color: Tokens.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
        CollapsibleHelp {
            Layout.fillWidth: true
            text: qsTr("存储位置默认跟随设置的默认池（缺失时回退 default 或首个可用池）；创建前会校验名称唯一性与可用空间。")
        }
        Item { Layout.fillHeight: true }
    }
}
