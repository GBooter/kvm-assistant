// 电源控制按钮：单一整按钮，点击展开 PowerMenu 选择所需电源操作（危险项仍走二次确认）。
// 文案固定为「电源控制」，不再区分默认动作拆分按钮；动作模型与门控仍来自 Shell.powerActions。
import QtQuick 2.15
import QtQuick.Controls 2.15
import "."
import "../dtk" as D

Item {
    id: root
    objectName: "powerButton"
    // 保留调用方传入的默认动作字段以兼容既有绑定；按钮展示固定为统一的「电源控制」。
    property string defaultLabel: qsTr("启动")
    property string defaultIcon: "power"
    property string defaultActionId: ""
    property bool defaultDanger: false
    property bool enabledAction: true
    property var actions: undefined
    property string vmName: ""
    property string menuObjectName: "powerMenu"
    signal actionTriggered(string actionId)
    signal confirmRequested(string actionId, string message)

    implicitWidth: 112
    implicitHeight: 32

    D.Button {
        objectName: "powerMainButton"
        anchors.fill: parent
        text: qsTr("电源控制")
        iconName: "power"
        iconSize: Tokens.iconLg
        enabled: root.enabledAction
        highlighted: root.enabledAction
        leftPadding: 10
        rightPadding: 10
        onClicked: root.openMenu()
    }

    PowerMenu {
        id: powerMenu
        objectName: root.menuObjectName
        menuObjectName: root.menuObjectName
        actions: root.actions === undefined ? undefined : root.actions
        vmName: root.vmName
        onActionTriggered: function(actionId) { root.actionTriggered(actionId) }
        onConfirmRequested: function(actionId, message) { root.confirmRequested(actionId, message) }
    }
    function defaultConfirmMessage() {
        var n = root.vmName || qsTr("此虚拟机");
        if (root.defaultActionId === "forceoff")
            return qsTr("立即切断电源，客户机未保存数据可能丢失。确定强制关机 %1 吗？").arg(n);
        if (root.defaultActionId === "forcereboot")
            return qsTr("立即重启，未保存数据可能丢失。确定强制重启 %1 吗？").arg(n);
        if (root.defaultActionId === "abortstate")
            return qsTr("将丢弃 %1 已保存的状态且不可恢复。确定放弃保存状态吗？").arg(n);
        return qsTr("确定执行此操作吗？");
    }
    function openMenu() {
        if (!root.enabledAction)
            return;
        powerMenu.openAt(root, 0, root.height);
    }
    function closeMenu() { powerMenu.close(); }

    // 未选择虚拟机时给出明确原因，而不是弹出无意义的空菜单。
    ToolTip.visible: root.enabledAction === false && rootAreaHover.hovered
    ToolTip.text: qsTr("请先选择一台虚拟机")
    ToolTip.delay: 300
    HoverHandler { id: rootAreaHover }
}
