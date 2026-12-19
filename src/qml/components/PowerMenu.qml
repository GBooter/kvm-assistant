// 电源下拉完整动作列表（【分配】§2.2.1，【方案】§5 PowerMenu）
// 四入口共用（主工具栏 / 控制台工具栏 / 虚拟机菜单 / 库右键）：同一 actions 模型 + 同一门控。
// C++ 注入：Shell.powerActions（QAbstractListModel，角色 itemId/label/danger/separator/enabled）。
// 未注入时用下方 ListModel 作为 9 项默认（Q1 定案：6 原有 + 保存/恢复/放弃 3 项）。
// 危险项（forceoff/forcereboot/abortstate）走 ConfirmDialog，任一入口都必须二次确认。
// 用标准 Popup + Repeater 渲染，objectName=powerAction_<id> 便于 §7.3 对象树断言。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "."

Popup {
    id: root
    objectName: root.menuObjectName
    property string menuObjectName: "powerMenu"   // P6：控制台工具栏可注入 consolePowerMenu
    property var actions: defaultActions
    property string vmName: ""
    signal actionTriggered(string actionId)

    width: 232
    padding: Tokens.spacing(1)
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    ListModel {
        id: defaultActions
        ListElement { itemId: "start";        label: QT_TR_NOOP("启动");         danger: false; separator: false; enabled: true }
        ListElement { itemId: "shutdown";     label: QT_TR_NOOP("正常关机");     danger: false; separator: false; enabled: true }
        ListElement { itemId: "forceoff";     label: QT_TR_NOOP("强制关机…");   danger: true;  separator: false; enabled: true }
        ListElement { itemId: "reboot";       label: QT_TR_NOOP("重启");         danger: false; separator: false; enabled: true }
        ListElement { itemId: "forcereboot";  label: QT_TR_NOOP("强制重启…");   danger: true;  separator: false; enabled: true }
        ListElement { itemId: "pause";        label: QT_TR_NOOP("暂停");         danger: false; separator: true;  enabled: true }
        ListElement { itemId: "resume";       label: QT_TR_NOOP("继续");         danger: false; separator: false; enabled: true }
        ListElement { itemId: "savestate";    label: QT_TR_NOOP("保存状态");     danger: false; separator: false; enabled: true }
        ListElement { itemId: "restorestate"; label: QT_TR_NOOP("恢复状态");     danger: false; separator: false; enabled: true }
        ListElement { itemId: "abortstate";   label: QT_TR_NOOP("放弃保存状态"); danger: true;  separator: false; enabled: true }
    }

    Column {
        id: list
        anchors.fill: parent
        Repeater {
            model: root.actions
            delegate: Column {
                width: list.width
                Rectangle {
                    visible: model.separator === true
                    width: parent.width; height: 1; color: Tokens.surface3
                }
                Item {
                    objectName: "powerAction_" + (model.itemId || "")
                    width: parent.width
                    height: 32
                    property bool isEnabled: model.enabled !== undefined ? model.enabled : true
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: Tokens.spacing(2)
                        text: qsTranslate("PowerMenu", model.label || "")
                        color: !parent.isEnabled ? Tokens.textTertiary
                             : (model.danger === true ? Tokens.danger : Tokens.textPrimary)
                        font.pixelSize: 13
                    }
                    MouseArea {
                        anchors.fill: parent
                        enabled: parent.isEnabled
                        onClicked: requestAction(model.itemId || "", model.danger === true)
                    }
                }
            }
        }
    }

    // 危险项确认宿主为 AppShell 的全局 ConfirmDialog：发 confirmRequested，宿主弹框后回调 actionTriggered。
    // 首选项 confirmForceOff 关闭时，危险项直接执行（1.4.1 语义：强制操作统一二次确认可配置）。
    signal confirmRequested(string actionId, string message)
    function requestAction(id, isDanger) {
        var mustConfirm = isDanger === true
            && !(typeof Settings !== "undefined" && Settings && Settings.confirmForceOff === false);
        if (mustConfirm) {
            confirmRequested(id, confirmMessage(id));
            root.close();
        } else {
            root.actionTriggered(id);
            root.close();
        }
    }
    function confirmMessage(id) {
        var n = vmName || qsTr("此虚拟机");
        if (id === "forceoff")
            return qsTr("立即切断电源，客户机未保存数据可能丢失。确定强制关机 %1 吗？").arg(n);
        if (id === "forcereboot")
            return qsTr("立即重启，未保存数据可能丢失。确定强制重启 %1 吗？").arg(n);
        if (id === "abortstate")
            return qsTr("将丢弃 %1 已保存的状态且不可恢复。确定放弃保存状态吗？").arg(n);
        return qsTr("确定执行此操作吗？");
    }
    function openAt(item, x, y) { root.x = x; root.y = y; root.open(); }
}
