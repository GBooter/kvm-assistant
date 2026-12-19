// 虚拟机标签（已关机 / 已暂停 / 已保存状态，【分配】§3.3；控制台画面 P6 填充）：
// 状态卡（名 + 徽标）+ 首选动作 + 摘要网格（8 项 4×2）+ 状态栏 + 控制台占位。
// 门控与工具栏/菜单/库右键同源：Shell.powerActions / Shell.activeVmPowerState（Q2 归一）。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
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

    // 运行态主按钮：运行中→关机，已暂停→继续，其余→启动（与工具栏默认动作/门控一致）。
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

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Tokens.spacing(4)
        spacing: Tokens.spacing(3)

        // 状态卡
        Card {
            Layout.fillWidth: true
            implicitHeight: 96
            RowLayout {
                anchors.fill: parent
                spacing: Tokens.spacing(3)
                Rectangle {
                    width: 48; height: 48; radius: 24
                    color: Tokens.surface3
                }
                ColumnLayout {
                    spacing: 4
                    Text {
                        objectName: "vmTabTitle"
                        text: root.domain
                        color: Tokens.textPrimary
                        font.pixelSize: 20
                        font.bold: true
                    }
                    StatusBadge {
                        objectName: "vmTabBadge"
                        state: root.badgeState(root.stateKey)
                    }
                }
                Item { Layout.fillWidth: true }

                // 首选动作（随状态变化，门控与工具栏/菜单一致）
                RowLayout {
                    spacing: Tokens.spacing(2)
                    D.Button {
                        objectName: "vmTabPrimaryAction"
                        visible: root.stateKey !== "saved"
                        text: root.primaryActionLabel
                        highlighted: true
                        onClicked: if (Shell) Shell.invokePowerAction(root.primaryActionId, root.domain)
                    }
                    D.Button {
                        objectName: "vmTabRestore"
                        visible: root.stateKey === "saved"
                        text: qsTr("恢复状态")
                        highlighted: true
                        onClicked: if (Shell) Shell.invokePowerAction("restorestate", root.domain)
                    }
                    D.Button {
                        objectName: "vmTabAbortSaved"
                        visible: root.stateKey === "saved"
                        text: qsTr("放弃保存状态")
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
                        onClicked: if (Shell) Shell.configRequested()
                    }
                    D.Button {
                        objectName: "vmTabSnapshot"
                        text: qsTr("快照管理器")
                        onClicked: if (Shell) Shell.snapshotRequested()
                    }
                }
            }
        }

        // 摘要网格（4×2）
        GridLayout {
            objectName: "vmSummaryGrid"
            Layout.fillWidth: true
            columns: 4
            rowSpacing: Tokens.spacing(2)
            columnSpacing: Tokens.spacing(2)
            Repeater {
                model: root.summaryItems
                delegate: Rectangle {
                    objectName: "vmSummary_" + modelData.key
                    Layout.fillWidth: true
                    implicitHeight: 68
                    radius: Tokens.radius(8)
                    color: Tokens.surface
                    border.color: Tokens.surface3
                    border.width: 1
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Tokens.spacing(2)
                        spacing: 2
                        Text {
                            text: modelData.title
                            color: Tokens.textSecondary
                            font.pixelSize: 11
                        }
                        Text {
                            objectName: "vmSummaryValue_" + modelData.key
                            text: root.summaryValue(modelData.key)
                            color: Tokens.textPrimary
                            font.pixelSize: 13
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }

        // 控制台（P6）：运行中/暂停时载入内嵌画面；关机/其他状态保留占位提示。
        Loader {
            objectName: "vmConsoleLoader"
            Layout.fillWidth: true
            Layout.fillHeight: true
            active: root.consoleActive
            sourceComponent: consoleComp
        }
        Rectangle {
            objectName: "vmTabConsolePlaceholder"
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !root.consoleActive
            radius: Tokens.radius(8)
            color: Tokens.surface2
            border.color: Tokens.surface3
            border.width: 1
            Text {
                anchors.centerIn: parent
                text: qsTr("控制台画面将在虚拟机启动后显示")
                color: Tokens.textTertiary
                font.pixelSize: 13
            }
        }

        // 状态栏文案（随电源态变化）
        Text {
            objectName: "vmTabStatusText"
            text: {
                switch (root.stateKey) {
                case "running": return qsTr("虚拟机运行中")
                case "paused":  return qsTr("虚拟机已暂停")
                case "saved":   return qsTr("虚拟机已保存状态")
                default:        return qsTr("虚拟机未运行")
                }
            }
            color: Tokens.textTertiary
            font.pixelSize: 12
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
