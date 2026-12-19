// 底部设备状态栏（【方案】§4.1/§5；【分配】§2.4）：
// 仅 VM 标签显示设备项：硬盘（就绪/异常）、CD/DVD（空/已挂载 ISO）、网络（NAT/仅主机/桥接）、USB（有/无设备）、显示（分辨率或显卡）；
// 右侧提示随电源态变化；数据来自 Shell.currentDeviceStatus（VmController 由域详情生成）与 ConsoleCtl。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "components"

Item {
    id: root
    objectName: "statusBar"
    height: 28
    property var status: (Shell && Shell.currentDeviceStatus) ? Shell.currentDeviceStatus : ({})
    property bool onVmTab: (typeof Shell !== "undefined" && Shell && Shell.currentTab
                            && String(Shell.currentTab).indexOf("vm:") === 0)
    property string powerState: (typeof Shell !== "undefined" && Shell) ? Shell.activeVmPowerState : "none"

    function networkText() {
        if (!root.status)
            return "—";
        if (!root.status.hasDetail) {
            var meta = root.status.network || "";
            return (meta !== "" && meta !== "—") ? meta : "—";
        }
        var src = root.status.network || "";
        if (src === "default")
            return qsTr("NAT");
        if (src.indexOf("hostonly") === 0)
            return qsTr("仅主机");
        return src !== "" ? src : "—";
    }
    function displayText() {
        if (typeof ConsoleCtl !== "undefined" && ConsoleCtl && ConsoleCtl.connected
            && ConsoleCtl.frameSize && ConsoleCtl.frameSize.width > 0)
            return ConsoleCtl.frameSize.width + "×" + ConsoleCtl.frameSize.height;
        var model = (root.status && root.status.display) ? String(root.status.display) : "";
        return model !== "" ? model.toUpperCase() : "—";
    }
    function hintText() {
        switch (root.powerState) {
        case "running": return qsTr("按 Ctrl+Alt 将鼠标和键盘释放回本机")
        case "paused":  return qsTr("虚拟机已暂停")
        case "saved":   return qsTr("虚拟机已保存状态")
        case "crashed": return qsTr("虚拟机已崩溃")
        default:        return qsTr("虚拟机未运行")
        }
    }

    RowLayout {
        objectName: "statusDeviceRow"
        anchors.fill: parent
        anchors.leftMargin: 10; anchors.rightMargin: 10
        spacing: Tokens.spacing(3)
        visible: root.onVmTab
        Text {
            objectName: "statusDisk"
            text: qsTr("硬盘: %1").arg(!root.status.hasDetail
                                       ? "—"
                                       : (root.status.diskOk ? qsTr("就绪") : qsTr("异常")))
            color: (root.status.hasDetail && root.status.diskOk === false)
                   ? Tokens.warning : Tokens.textSecondary
            font.pixelSize: 11
        }
        Text {
            objectName: "statusCd"
            text: qsTr("CD-DVD: %1").arg(root.status.cdrom ? root.status.cdrom : qsTr("空"))
            color: Tokens.textSecondary
            font.pixelSize: 11
            elide: Text.ElideMiddle
            Layout.maximumWidth: 220
        }
        Text {
            objectName: "statusNet"
            text: qsTr("网络: %1").arg(root.networkText())
            color: Tokens.textSecondary
            font.pixelSize: 11
        }
        Text {
            objectName: "statusUsb"
            text: qsTr("USB: %1").arg(!root.status.hasDetail
                                     ? "—"
                                     : (root.status.usb ? qsTr("有设备") : qsTr("无设备")))
            color: Tokens.textSecondary
            font.pixelSize: 11
        }
        Text {
            objectName: "statusDisplay"
            text: qsTr("显示: %1").arg(root.displayText())
            color: Tokens.textSecondary
            font.pixelSize: 11
        }
        Text {
            objectName: "statusConsole"
            visible: text !== ""
            text: (typeof ConsoleCtl !== "undefined" && ConsoleCtl && ConsoleCtl.connected)
                  ? qsTr("SPICE %1").arg(ConsoleCtl.peer) : ""
            color: Tokens.textSecondary
            font.pixelSize: 11
        }
        Item { Layout.fillWidth: true }
        Text {
            objectName: "statusHint"
            text: root.hintText()
            color: Tokens.textTertiary
            font.pixelSize: 11
        }
    }
}
