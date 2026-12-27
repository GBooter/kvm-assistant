// 虚拟机日志对话框（库右键 › 查看日志；【分配】§2.3/§3.12）。
// 经 VmController::readVmLog → HelperClient(read-vm-log, pkexec) 读取 /var/log/libvirt/qemu/<domain>.log。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

D.DialogWindow {
    id: root
    objectName: "vmLogDialog"
    visible: false
    // 响应式尺寸：不超过可用屏幕，并声明最小尺寸以启用边缘缩放。
    width: Math.min(760, Math.max(520, Screen.width - 48))
    height: Math.min(520, Math.max(360, Screen.height - 48))
    minimumWidth: 520
    minimumHeight: 360
    modality: Qt.ApplicationModal
    title: qsTr("虚拟机日志 - %1").arg(root.domain)

    property string domain: ""

    function openFor(dom) {
        domain = dom
        visible = true
        if (typeof Vm !== "undefined" && Vm)
            Vm.readVmLog(dom)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Tokens.spacing(4)
        spacing: Tokens.spacing(2)

        PageHeader {
            title: qsTr("虚拟机日志")
            subtitle: qsTr("读取 /var/log/libvirt/qemu/%1.log 需要系统授权（polkit）。").arg(root.domain)
        }

        Text {
            objectName: "vmLogLoading"
            Layout.fillWidth: true
            visible: (typeof Vm !== "undefined" && Vm) ? Vm.logLoading : false
            text: qsTr("正在读取日志…（可能需要授权）")
            color: Tokens.textSecondary
            font.pixelSize: Tokens.fontSmall
        }
        Text {
            objectName: "vmLogError"
            Layout.fillWidth: true
            visible: text !== ""
            text: (typeof Vm !== "undefined" && Vm) ? Vm.logError : ""
            color: Tokens.danger
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            TextArea {
                objectName: "vmLogText"
                Accessible.name: qsTr("虚拟机日志")
                readOnly: true
                text: (typeof Vm !== "undefined" && Vm) ? Vm.logText : ""
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontSmall
                wrapMode: TextArea.Wrap
                placeholderText: qsTr("暂无日志内容")
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            D.Button {
                objectName: "vmLogRefresh"
                text: qsTr("刷新")
                onClicked: if (typeof Vm !== "undefined" && Vm) Vm.readVmLog(root.domain)
            }
            Item { Layout.fillWidth: true }
            D.Button {
                objectName: "vmLogClose"
                text: qsTr("关闭")
                highlighted: true
                onClicked: root.visible = false
            }
        }
    }
}
