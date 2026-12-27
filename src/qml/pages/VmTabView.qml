// 虚拟机标签（对齐设计稿）：
// - 运行中/暂停：整页内嵌 SPICE 控制台；
// - 关机/已保存/异常：居中状态卡（图标 + 名称 + 徽标 + 说明 + 操作 + 8 项摘要 4×2）。
// 门控与工具栏/菜单/库右键同源：Shell.powerActions / Shell.activeVmPowerState。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"
import "."

Item {
    id: root
    objectName: "vmTabView"
    property string domain: ""
    // 绑定 Shell.activeVmPowerState 与 Vm.detailRevision 触发 info 刷新（Vm.info 本身非响应式）。
    property var info: {
        var _trigger = (typeof Shell !== "undefined" && Shell) ? Shell.activeVmPowerState : "";
        var _rev = (typeof Vm !== "undefined" && Vm) ? Vm.detailRevision : 0;
        if (typeof Vm === "undefined" || !Vm)
            return ({});
        var m = Vm.info(root.domain);
        return m ? m : ({});
    }
    property string stateKey: {
        if (typeof Shell !== "undefined" && Shell && Shell.selectedDomain === root.domain
            && Shell.activeVmPowerState !== "" && Shell.activeVmPowerState !== "none")
            return Shell.activeVmPowerState;
        var k = info && info.stateKey ? info.stateKey : "unknown";
        if (k === "shutoff" && info && info.hasSavedState)
            return "saved";
        return k;
    }

    readonly property bool consoleActive: root.stateKey === "running" || root.stateKey === "paused"

    // 摘要 8 项（4×2）
    readonly property var summaryItems: {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        return [
            { key: "os",       title: qsTr("客户机系统") },
            { key: "memory",   title: qsTr("内存") },
            { key: "cpu",      title: qsTr("处理器") },
            { key: "disk",     title: qsTr("磁盘") },
            { key: "network",  title: qsTr("网络适配器") },
            { key: "display",  title: qsTr("显示") },
            { key: "firmware", title: qsTr("固件") },
            { key: "snapshot", title: qsTr("最近快照") }
        ];
    }

    readonly property string primaryActionId: {
        if (root.stateKey === "running")
            return "shutdown";
        if (root.stateKey === "paused")
            return "resume";
        return "start";
    }
    readonly property string primaryActionLabel: {
        if (root.primaryActionId === "shutdown")
            return qsTr("关机");
        if (root.primaryActionId === "resume")
            return qsTr("继续");
        return qsTr("启动");
    }

    // 摘要 8 项：os/memory/cpu/network 来自快照与元数据；disk/display/firmware/snapshot 来自域详情缓存。
    function summaryValue(key) {
        if (!root.info)
            return "—";
        var hasDetail = root.info.hasDetail === true;
        switch (key) {
        case "os":      return root.info.osName || "—";
        case "memory":  return root.info.memoryText || "—";
        case "cpu":     return root.info.vcpuText || "—";
        case "disk": {
            if (!hasDetail || !(root.info.diskCount > 0))
                return "—";
            var total = root.info.diskCapacityGiB || 0;
            if (root.info.diskCount > 1)
                return qsTr("%1 块 · %2 GiB").arg(root.info.diskCount).arg(total);
            var bus = (root.info.diskBus || "").toUpperCase();
            return bus !== "" ? (bus + " · " + total + " GiB") : qsTr("%1 GiB").arg(total);
        }
        case "network": {
            if (hasDetail && root.info.nicCount > 0) {
                var src = root.info.nicSource || "";
                if (src === "default")
                    return "NAT";
                return src !== "" ? src : (root.info.network || "—");
            }
            return root.info.network || "—";
        }
        case "display":
            return (hasDetail && root.info.videoModel) ? root.info.videoModel.toUpperCase() : "—";
        case "firmware":
            if (!hasDetail)
                return "—";
            return root.info.uefi ? "UEFI" : "BIOS";
        case "snapshot":
            if (!hasDetail)
                return "—";
            return root.info.snapshotCount > 0
                    ? qsTr("%1 个快照").arg(root.info.snapshotCount)
                    : qsTr("无快照");
        default:
            return "—";
        }
    }

    function offMessage() {
        switch (root.stateKey) {
        case "saved":   return qsTr("虚拟机已保存运行状态，恢复后可继续使用。");
        case "crashed": return qsTr("虚拟机处于异常状态，请打开设置或查看日志排查。");
        case "unknown": return qsTr("正在读取虚拟机状态…");
        default:        return qsTr("此虚拟机当前处于关机状态。启动后将在内嵌控制台中显示画面。");
        }
    }

    // 运行中/暂停：整页内嵌控制台。
    Loader {
        objectName: "vmConsoleLoader"
        anchors.fill: parent
        active: root.consoleActive
        sourceComponent: consoleComp
    }

    // 关机/已保存/异常：设计稿居中状态卡。
    Item {
        anchors.fill: parent
        visible: !root.consoleActive

        Rectangle {
            id: card
            width: Math.min(660, parent.width - 48)
            height: Math.min(parent.height - 32, contentCol.implicitHeight + 56)
            anchors.centerIn: parent
            radius: Tokens.radiusMd
            color: Tokens.surface
            border.color: Tokens.border
            border.width: 1

            ColumnLayout {
                id: contentCol
                anchors.fill: parent
                anchors.leftMargin: 26
                anchors.rightMargin: 26
                anchors.topMargin: 26
                anchors.bottomMargin: 24
                spacing: 9

                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    width: 52; height: 52; radius: Tokens.radiusLg
                    color: Tokens.surface2
                    border.color: Tokens.border
                    border.width: 1
                    Icon {
                        anchors.centerIn: parent
                        name: root.stateKey === "saved" ? "save" : "power"
                        size: Tokens.iconHero
                        color: Tokens.textTertiary
                    }
                }
                Text {
                    objectName: "vmTabTitle"
                    Layout.alignment: Qt.AlignHCenter
                    text: root.domain
                    color: Tokens.textPrimary
                    font.pixelSize: Tokens.fontTitle
                    font.bold: true
                }
                StatusBadge {
                    objectName: "vmTabBadge"
                    Layout.alignment: Qt.AlignHCenter
                    state: root.badgeState(root.stateKey)
                }
                Text {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignHCenter
                    horizontalAlignment: Text.AlignHCenter
                    text: root.offMessage()
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.WordWrap
                }

                // 首选动作与辅助操作
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 2
                    spacing: 8
                    D.Button {
                        objectName: "vmTabPrimaryAction"
                        visible: root.stateKey !== "saved"
                        text: root.primaryActionLabel
                        iconName: "play"
                        highlighted: true
                        height: Tokens.controlHeightMd
                        leftPadding: 16; rightPadding: 16
                        onClicked: if (Shell) Shell.invokePowerAction(root.primaryActionId, root.domain)
                    }
                    D.Button {
                        objectName: "vmTabRestore"
                        visible: root.stateKey === "saved"
                        text: qsTr("恢复状态")
                        iconName: "refresh"
                        highlighted: true
                        height: Tokens.controlHeightMd
                        leftPadding: 16; rightPadding: 16
                        onClicked: if (Shell) Shell.invokePowerAction("restorestate", root.domain)
                    }
                    D.Button {
                        objectName: "vmTabAbortSaved"
                        visible: root.stateKey === "saved"
                        text: qsTr("放弃保存状态")
                        height: Tokens.controlHeightMd
                        onClicked: {
                            if (typeof Settings !== "undefined" && Settings
                                && Settings.confirmForceOff === false) {
                                if (Shell) Shell.invokePowerAction("abortstate", root.domain)
                            } else {
                                abortConfirm.open()
                            }
                        }
                    }
                    D.Button {
                        objectName: "vmTabConfig"
                        text: qsTr("虚拟机设置")
                        iconName: "gear"
                        height: Tokens.controlHeightMd
                        onClicked: if (Shell) Shell.configRequested()
                    }
                    D.Button {
                        objectName: "vmTabSnapshot"
                        text: qsTr("快照管理器")
                        iconName: "camera"
                        height: Tokens.controlHeightMd
                        onClicked: if (Shell) Shell.snapshotRequested()
                    }
                }

                // 摘要网格（4×2）
                GridLayout {
                    objectName: "vmSummaryGrid"
                    Layout.fillWidth: true
                    Layout.topMargin: 6
                    columns: 4
                    rowSpacing: 8
                    columnSpacing: 8
                    Repeater {
                        model: root.summaryItems
                        delegate: Rectangle {
                            objectName: "vmSummary_" + modelData.key
                            Layout.fillWidth: true
                            Layout.preferredHeight: 52
                            radius: Tokens.radiusMd
                            color: Tokens.surface2
                            border.color: Tokens.border
                            border.width: 1
                            ColumnLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                anchors.topMargin: 8
                                anchors.bottomMargin: 8
                                spacing: 2
                                Text {
                                    text: modelData.title
                                    color: Tokens.textTertiary
                                    font.pixelSize: Tokens.fontCaption
                                }
                                Text {
                                    objectName: "vmSummaryValue_" + modelData.key
                                    text: root.summaryValue(modelData.key)
                                    color: Tokens.textPrimary
                                    font.pixelSize: Tokens.fontLabel
                                    font.bold: true
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // 占位对象与状态文案（保持既有对象树契约，不占视觉空间）。
    Rectangle {
        objectName: "vmTabConsolePlaceholder"
        visible: false
        width: 0; height: 0
    }
    Text {
        objectName: "vmTabStatusText"
        visible: false
        text: {
            switch (root.stateKey) {
            case "running": return qsTr("虚拟机运行中")
            case "paused":  return qsTr("虚拟机已暂停")
            case "saved":   return qsTr("虚拟机已保存状态")
            default:        return qsTr("虚拟机未运行")
            }
        }
    }

    Component {
        id: consoleComp
        ConsoleView {
            domain: root.domain
            active: root.consoleActive
        }
    }

    ConfirmDialog {
        id: abortConfirm
        objectName: "vmTabAbortConfirm"
        titleText: qsTr("放弃保存状态")
        message: qsTr("将丢弃 %1 已保存的状态且不可恢复。确定放弃保存状态吗？").arg(root.domain)
        confirmText: qsTr("确定")
        danger: true
        onAccepted: if (Shell) Shell.invokePowerAction("abortstate", root.domain)
    }

    function badgeState(key) {
        switch (key) {
        case "running": return "running";
        case "paused":  return "paused";
        case "saved":   return "saved";
        case "crashed": return "error";
        case "unknown": return "notready";
        default:        return "off";
        }
    }
}
