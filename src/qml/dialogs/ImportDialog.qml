// 导入虚拟机（备份目录恢复）模态（【分配】§3.1 导入流程 / 原 VmListPage::importBackup）：
// 备份目录 → 检查备份（domain.xml + 磁盘文件）→ 新名称/目标存储池 → 导入进度与结果。
// 逻辑在 VmController（inspectBackup/importBackup/importing/importPercent/importMessage），
// 目标池列表复用 StorageCtl.pools（默认选中配置的默认池）。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

D.DialogWindow {
    id: root
    objectName: "importDialog"
    visible: false
    title: qsTr("导入虚拟机")
    // 响应式尺寸：不超过可用屏幕，并声明最小尺寸以启用边缘缩放。
    width: Math.min(620, Math.max(480, Screen.width - 48))
    height: Math.min(480, Math.max(360, Screen.height - 48))
    minimumWidth: 480
    minimumHeight: 360
    modality: Qt.ApplicationModal

    property var backupInfo: ({})
    property string errorText: ""
    // deepin 目录选择进行中标记（备份目录浏览）。
    property bool dirPickPending: false

    readonly property var pools: (typeof StorageCtl !== "undefined" && StorageCtl) ? StorageCtl.pools : []

    function openFor() {
        backupInfo = ({});
        errorText = "";
        dirField.text = "";
        nameField.text = "";
        root.dirPickPending = false;
        root.visible = true;
        if (typeof StorageCtl !== "undefined" && StorageCtl)
            StorageCtl.refresh();
    }

    function browseBackupDir() {
        if (typeof ConfigCtl === "undefined" || !ConfigCtl)
            return
        var cur = dirField.text.trim()
        var start = (cur !== "" && cur.charAt(0) === "/") ? cur : ""
        root.dirPickPending = true
        ConfigCtl.browseDirectory(qsTr("选择备份目录"), start)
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

        // 表单与进度可滚动：缩到最小高度或英文长文案时不裁切字段
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: parent.width
                spacing: Tokens.spacing(3)

                FormGrid {
                    FieldRow {
                        label: qsTr("备份目录")
                        RowLayout {
                            spacing: Tokens.spacing(2)
                            TextField {
                                id: dirField
                                objectName: "importDirField"
                                Accessible.name: qsTr("备份目录")
                                Layout.fillWidth: true
                                placeholderText: qsTr("/path/to/backup")
                                enabled: !(Vm && Vm.importing)
                            }
                            D.Button {
                                objectName: "importBrowseButton"
                                text: qsTr("浏览…")
                                enabled: !(Vm && Vm.importing)
                                onClicked: root.browseBackupDir()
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
                            font.pixelSize: Tokens.fontLabel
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
                            Accessible.name: qsTr("新名称")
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
                            Accessible.name: qsTr("目标存储池")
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
                    font.pixelSize: Tokens.fontSmall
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
                        radius: height / 2
                        color: Tokens.surface3
                        Rectangle {
                            objectName: "importProgressFill"
                            height: parent.height
                            radius: height / 2
                            color: Tokens.brand
                            width: parent.width * Math.min(100, (typeof Vm !== "undefined" && Vm) ? Vm.importPercent : 0) / 100
                        }
                    }
                    Text {
                        objectName: "importProgressText"
                        Layout.fillWidth: true
                        color: Tokens.textSecondary
                        font.pixelSize: Tokens.fontSmall
                        text: (typeof Vm !== "undefined" && Vm) ? Vm.importMessage : ""
                        wrapMode: Text.Wrap
                    }
                }
            }
        }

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
        // deepin 系统目录选择回调（ConfigCtl.browseDirectory → dde-file-dialog 目录模式）。
        // dirPickPending 守卫：仅本对话框发起的浏览才接收结果。
        Connections {
            target: (typeof ConfigCtl !== "undefined") ? ConfigCtl : null
            function onDirectoryDialogSelected(path) {
                if (!root.dirPickPending)
                    return
                root.dirPickPending = false
                var chosen = String(path || "")
                if (chosen !== "")
                    dirField.text = chosen
            }
            function onDirectoryDialogRejected() {
                root.dirPickPending = false
            }
            function onDirectoryDialogFailed(message) {
                root.dirPickPending = false
                root.errorText = message ? String(message) : qsTr("无法打开 deepin 文件选择器。")
            }
        }
    }
}
