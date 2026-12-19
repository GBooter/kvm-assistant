// 导入虚拟机（备份目录恢复）模态（【分配】§3.1 导入流程 / 原 VmListPage::importBackup）：
// 备份目录 → 检查备份（domain.xml + 磁盘文件）→ 新名称/目标存储池 → 导入进度与结果。
// 逻辑在 VmController（inspectBackup/importBackup/importing/importPercent/importMessage），
// 目标池列表复用 StorageCtl.pools（默认选中配置的默认池）。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../components"

D.DialogWindow {
    id: root
    objectName: "importDialog"
    visible: false
    title: qsTr("导入虚拟机")
    width: 620; height: 480
    modality: Qt.ApplicationModal

    property var backupInfo: ({})
    property string errorText: ""

    readonly property var pools: (typeof StorageCtl !== "undefined" && StorageCtl) ? StorageCtl.pools : []

    function openFor() {
        backupInfo = ({});
        errorText = "";
        dirField.text = "";
        nameField.text = "";
        root.visible = true;
        if (typeof StorageCtl !== "undefined" && StorageCtl)
            StorageCtl.refresh();
    }

    function inspect() {
        errorText = "";
        backupInfo = ({});
        var dir = dirField.text.trim();
        if (dir === "") {
            errorText = qsTr("请选择或输入备份目录");
            return;
        }
        if (typeof Vm === "undefined" || !Vm)
            return;
        var info = Vm.inspectBackup(dir);
        backupInfo = info;
        if (!info.ok) {
            errorText = info.error || qsTr("备份目录无效");
            return;
        }
        nameField.text = info.defaultName || "";
        // 默认选中配置的默认池（存在时），否则选第一个池。
        var wanted = (typeof StorageCtl !== "undefined" && StorageCtl) ? StorageCtl.defaultPool : "";
        var idx = 0;
        for (var i = 0; i < pools.length; ++i) {
            if (pools[i].name === wanted) {
                idx = i;
                break;
            }
        }
        poolCombo.currentIndex = pools.length > 0 ? idx : -1;
    }

    function startImport() {
        errorText = "";
        if (!backupInfo.ok) {
            inspect();
            if (!backupInfo.ok)
                return;
        }
        var pool = "";
        if (poolCombo.currentIndex >= 0 && pools.length > poolCombo.currentIndex)
            pool = pools[poolCombo.currentIndex].name || "";
        var err = Vm.importBackup(dirField.text.trim(), nameField.text.trim(), pool);
        if (err !== "")
            errorText = err;
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Tokens.spacing(4)
        spacing: Tokens.spacing(3)

        PageHeader {
            title: qsTr("从备份目录导入")
            subtitle: qsTr("备份磁盘会复制到所选存储池，并生成新的 UUID、MAC 与磁盘路径；恢复后需手动开机。")
        }

        FormGrid {
            FieldRow {
                label: qsTr("备份目录")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    TextField {
                        id: dirField
                        objectName: "importDirField"
                        Layout.fillWidth: true
                        placeholderText: qsTr("/path/to/backup")
                        enabled: !(Vm && Vm.importing)
                    }
                    D.Button {
                        objectName: "importInspectButton"
                        text: qsTr("检查备份")
                        enabled: !(Vm && Vm.importing)
                        onClicked: root.inspect()
                    }
                }
            }
            FieldRow {
                label: qsTr("来源虚拟机")
                Text {
                    objectName: "importSourceText"
                    color: Tokens.textPrimary
                    font.pixelSize: 13
                    text: root.backupInfo.ok
                          ? qsTr("%1 · %2 块磁盘%3")
                                .arg(root.backupInfo.domainName || "")
                                .arg(root.backupInfo.diskCount || 0)
                                .arg(root.backupInfo.uefi ? qsTr(" · UEFI") : "")
                          : "—"
                }
            }
            FieldRow {
                label: qsTr("新名称")
                TextField {
                    id: nameField
                    objectName: "importNameField"
                    Layout.fillWidth: true
                    placeholderText: qsTr("导入后的虚拟机名称")
                    enabled: !(Vm && Vm.importing)
                }
            }
            FieldRow {
                label: qsTr("目标存储池")
                ComboBox {
                    id: poolCombo
                    objectName: "importPoolCombo"
                    Layout.fillWidth: true
                    model: root.pools
                    textRole: "name"
                    enabled: root.pools.length > 0 && !(Vm && Vm.importing)
                }
            }
        }

        Text {
            objectName: "importError"
            Layout.fillWidth: true
            visible: root.errorText !== ""
            text: root.errorText
            color: Tokens.danger
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }

        // 导入进度
        ColumnLayout {
            objectName: "importProgressPanel"
            Layout.fillWidth: true
            visible: (typeof Vm !== "undefined" && Vm) ? Vm.importing : false
            spacing: Tokens.spacing(1)
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 6
                radius: 3
                color: Tokens.surface3
                Rectangle {
                    objectName: "importProgressFill"
                    height: parent.height
                    radius: 3
                    color: Tokens.brand
                    width: parent.width * Math.min(100, (typeof Vm !== "undefined" && Vm) ? Vm.importPercent : 0) / 100
                }
            }
            Text {
                objectName: "importProgressText"
                Layout.fillWidth: true
                color: Tokens.textSecondary
                font.pixelSize: 12
                text: (typeof Vm !== "undefined" && Vm) ? Vm.importMessage : ""
                wrapMode: Text.Wrap
            }
        }

        Item { Layout.fillHeight: true }

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            D.Button {
                objectName: "importCancel"
                text: qsTr("取消")
                enabled: !(Vm && Vm.importing)
                onClicked: root.visible = false
            }
            Item { Layout.fillWidth: true }
            D.Button {
                objectName: "importOk"
                text: qsTr("开始导入")
                highlighted: true
                enabled: (Vm && !Vm.importing && root.backupInfo.ok === true && root.pools.length > 0)
                onClicked: root.startImport()
            }
        }
    }

    // D.DialogWindow content 列表不能直接嵌非可视对象，Connections 挂在隐藏 Item 内（与 CreateWizard 同约定）。
    Item {
        visible: false
        width: 0
        height: 0
        Connections {
            target: (typeof Vm !== "undefined") ? Vm : null
            function onImportFinished(ok, message) {
                if (ok) {
                    root.visible = false;
                } else {
                    root.errorText = message;
                }
            }
        }
    }
}
