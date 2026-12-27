// 底部设备状态栏（对齐设计稿 27px chrome 条）：VM 标签显示设备项；右侧提示随电源态变化
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "components"

Item {
    id: root
    objectName: "statusBar"
    height: 27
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
    // 窄窗口（最小 900px）或大字号时，次要设备项（USB / 显示 / SPICE 会话）让位给硬盘与光驱；
    // 文本值仍持续更新（对象仍存在），仅在空间不足时隐藏。
    readonly property bool roomy: root.width <= 0 || root.width >= Math.ceil(1000 * Math.max(1.0, Tokens.fontScale))
    readonly property real textCapScale: Math.max(1.0, Tokens.fontScale)

    Rectangle {
        anchors.fill: parent
        z: -1
        color: Tokens.chrome
        Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Tokens.border }
    }

    RowLayout {
        objectName: "statusDeviceRow"
        anchors.fill: parent
        anchors.leftMargin: 12; anchors.rightMargin: 12
        spacing: 14
        visible: root.onVmTab

        Row {
            spacing: 4
            Icon { anchors.verticalCenter: parent.verticalCenter; name: "disk"; size: Tokens.iconSm; color: Tokens.textTertiary }
            Text {
                objectName: "statusDisk"
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("硬盘: %1").arg(!root.status.hasDetail
                                           ? "—"
                                           : (root.status.diskOk ? qsTr("就绪") : qsTr("异常")))
                color: (root.status.hasDetail && root.status.diskOk === false)
                       ? Tokens.warning : Tokens.textSecondary
                font.pixelSize: Tokens.fontSmall
                elide: Text.ElideMiddle
                width: Math.min(implicitWidth, Math.max(105, Math.round(150 * root.textCapScale)))
            }
        }
        Row {
            spacing: 4
            Icon { anchors.verticalCenter: parent.verticalCenter; name: "disc"; size: Tokens.iconSm; color: Tokens.textTertiary }
            Text {
                objectName: "statusCd"
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("CD-DVD: %1").arg(root.status.cdrom ? root.status.cdrom : qsTr("空"))
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontSmall
                elide: Text.ElideMiddle
                width: Math.min(implicitWidth, Math.max(120, Math.round(220 * Math.max(1.0, Tokens.fontScale))))
            }
        }
        Row {
            spacing: 4
            Icon { anchors.verticalCenter: parent.verticalCenter; name: "net"; size: Tokens.iconSm; color: Tokens.textTertiary }
            Text {
                objectName: "statusNet"
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("网络: %1").arg(root.networkText())
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontSmall
                elide: Text.ElideMiddle
                width: Math.min(implicitWidth, Math.max(100, Math.round(180 * Math.max(1.0, Tokens.fontScale))))
            }
        }
        Row {
            visible: root.roomy
            spacing: 4
            Icon { anchors.verticalCenter: parent.verticalCenter; name: "usb"; size: Tokens.iconSm; color: Tokens.textTertiary }
            Text {
                objectName: "statusUsb"
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("USB: %1").arg(!root.status.hasDetail
                                         ? "—"
                                         : (root.status.usb ? qsTr("有设备") : qsTr("无设备")))
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontSmall
                elide: Text.ElideMiddle
                width: Math.min(implicitWidth, Math.max(80, Math.round(130 * Math.max(1.0, Tokens.fontScale))))
            }
        }
        Row {
            visible: root.roomy
            spacing: 4
            Icon { anchors.verticalCenter: parent.verticalCenter; name: "monitor"; size: Tokens.iconSm; color: Tokens.textTertiary }
            Text {
                objectName: "statusDisplay"
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("显示: %1").arg(root.displayText())
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontSmall
                elide: Text.ElideMiddle
                width: Math.min(implicitWidth, Math.max(90, Math.round(150 * Math.max(1.0, Tokens.fontScale))))
            }
        }
        Text {
            objectName: "statusConsole"
            visible: root.roomy && text !== ""
            text: (typeof ConsoleCtl !== "undefined" && ConsoleCtl && ConsoleCtl.connected)
                  ? qsTr("SPICE %1").arg(ConsoleCtl.peer) : ""
            color: Tokens.textSecondary
            font.pixelSize: Tokens.fontSmall
            elide: Text.ElideMiddle
            Layout.fillWidth: false
            Layout.preferredWidth: Math.min(implicitWidth, Math.max(90, Math.round(160 * root.textCapScale)))
            Layout.maximumWidth: Math.max(90, Math.round(160 * root.textCapScale))
            Layout.minimumWidth: 0
        }
        Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }
        Text {
            objectName: "statusHint"
            text: root.hintText()
            color: Tokens.textTertiary
            font.pixelSize: Tokens.fontSmall
            // 窄窗口 + 英文长文案时收缩省略，不挤压左侧设备信息
            Layout.fillWidth: false
            Layout.preferredWidth: Math.min(implicitWidth, Math.round(260 * root.textCapScale))
            Layout.maximumWidth: Math.round(260 * root.textCapScale)
            Layout.minimumWidth: 0
            elide: Text.ElideRight
        }
    }
}
