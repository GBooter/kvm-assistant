// 电源下拉菜单（分组、按当前状态筛选）：与主工具栏 / 控制台 / 虚拟机菜单 / 库右键共用同一 actions 模型。
// C++ 注入 Shell.powerActions（QAbstractListModel）；本组件只做展示分组，不改变动作模型与门控。
// 危险项（forceoff/forcereboot/abortstate）仍走 ConfirmDialog 二次确认。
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
    property int revision: 0
    signal actionTriggered(string actionId)
    signal confirmRequested(string actionId, string message)

    width: 244
    padding: 6
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    background: Rectangle {
        color: Tokens.menuBg
        border.color: Tokens.borderStrong
        border.width: 1
        radius: Tokens.radiusMd
    }

    // 未注入外部模型时的兜底列表（预览/独立运行）。
    ListModel {
        id: defaultActions
        ListElement { itemId: "start";        label: QT_TR_NOOP("开机");     danger: false; separator: false; enabled: true }
        ListElement { itemId: "shutdown";     label: QT_TR_NOOP("关机");     danger: false; separator: false; enabled: true }
        ListElement { itemId: "reboot";       label: QT_TR_NOOP("重启");     danger: false; separator: false; enabled: true }
        ListElement { itemId: "pause";        label: QT_TR_NOOP("暂停");     danger: false; separator: false; enabled: true }
        ListElement { itemId: "forceoff";     label: QT_TR_NOOP("强制关机"); danger: true;  separator: true;  enabled: true }
        ListElement { itemId: "forcereboot";  label: QT_TR_NOOP("强制重启"); danger: true;  separator: false; enabled: true }
        ListElement { itemId: "savestate";    label: QT_TR_NOOP("保存状态"); danger: false; separator: false; enabled: true }
        ListElement { itemId: "restorestate"; label: QT_TR_NOOP("恢复状态"); danger: false; separator: false; enabled: true }
        ListElement { itemId: "abortstate";   label: QT_TR_NOOP("放弃状态"); danger: true;  separator: true;  enabled: true }
    }

    function fallbackLabel(id) {
        var map = ({
            "start": qsTr("开机"), "shutdown": qsTr("关机"), "reboot": qsTr("重启"),
            "pause": qsTr("暂停"), "forceoff": qsTr("强制关机"), "forcereboot": qsTr("强制重启"),
            "savestate": qsTr("保存状态"), "restorestate": qsTr("恢复状态"), "abortstate": qsTr("放弃状态")
        });
        return map[id] || id;
    }
    function infoFor(id) {
        var a = root.actions;
        if (a && typeof a.enabledFor === "function") {
            return {
                label: a.labelFor(id),
                enabled: a.enabledFor(id) === true,
                danger: a.dangerFor(id) === true
            };
        }
        return {
            label: fallbackLabel(id),
            enabled: true,
            danger: id === "forceoff" || id === "forcereboot" || id === "abortstate"
        };
    }
    function iconFor(id) {
        if (id === "start") return "play";
        if (id === "shutdown") return "power";
        if (id === "reboot" || id === "forcereboot") return "restart";
        if (id === "pause") return "pause";
        if (id === "savestate") return "save";
        if (id === "restorestate") return "refresh";
        if (id === "forceoff" || id === "abortstate") return "warn";
        return "power";
    }
    // 将 9 项模型按语义分组，仅展示当前状态可执行的动作，减少无效项与误触风险。
    function menuRows() {
        var result = [];
        var groups = [
            { title: qsTr("电源操作"), ids: ["start", "shutdown", "reboot", "pause"] },
            { title: qsTr("状态管理"), ids: ["savestate", "restorestate"] },
            { title: qsTr("危险操作"), ids: ["forceoff", "forcereboot", "abortstate"] }
        ];
        var firstGroup = true;
        for (var g = 0; g < groups.length; ++g) {
            var actions = [];
            for (var i = 0; i < groups[g].ids.length; ++i) {
                var id = groups[g].ids[i];
                var info = infoFor(id);
                if (!info.enabled)
                    continue;
                actions.push({
                    type: "action", id: id, label: info.label,
                    danger: info.danger, icon: iconFor(id)
                });
            }
            if (actions.length === 0)
                continue;
            if (!firstGroup)
                result.push({ type: "sep" });
            result.push({ type: "section", label: groups[g].title });
            for (var j = 0; j < actions.length; ++j)
                result.push(actions[j]);
            firstGroup = false;
        }
        if (result.length === 0)
            result.push({ type: "empty", label: qsTr("当前状态没有可用的电源操作") });
        return result;
    }

    // 阶段 4：方向键导航（↑/↓/Home/End 在可执行动作间移动，Enter/Space 触发，Esc 由 closePolicy 关闭）
    property int _navIndex: -1
    function _actionPos(rowIndex) {
        var rows = root.menuRows();
        var n = 0;
        for (var k = 0; k <= rowIndex && k < rows.length; ++k)
            if (rows[k].type === "action") ++n;
        return n - 1;
    }
    function _activeDelegates() {
        var arr = [];
        for (var i = 0; i < rowRepeater.count; ++i) {
            var d = rowRepeater.itemAt(i);
            if (d && d.isAction) arr.push(d);
        }
        return arr;
    }
    function _move(delta) {
        var n = _activeDelegates().length;
        if (n === 0) return;
        root._navIndex = Math.max(0, Math.min(n - 1, root._navIndex + delta));
    }
    function _activate() {
        var list = _activeDelegates();
        if (root._navIndex >= 0 && root._navIndex < list.length)
            list[root._navIndex].activated();
    }
    onOpened: { root._navIndex = 0; contentItem.forceActiveFocus() }
    onClosed: root._navIndex = -1

    contentItem: Item {
        implicitHeight: contentCol.implicitHeight
        Keys.onDownPressed: function(event) { root._move(1); event.accepted = true }
        Keys.onUpPressed: function(event) { root._move(-1); event.accepted = true }
        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Home) { root._navIndex = 0; event.accepted = true }
            else if (event.key === Qt.Key_End) { root._navIndex = root._activeDelegates().length - 1; event.accepted = true }
        }
        Keys.onReturnPressed: function(event) { root._activate(); event.accepted = true }
        Keys.onEnterPressed: function(event) { root._activate(); event.accepted = true }
        Keys.onSpacePressed: function(event) { root._activate(); event.accepted = true }
        Column {
            id: contentCol
            width: parent.width
            spacing: 0

            // 顶部目标提示：明确当前操作对象，避免误操作其他虚拟机。
            Rectangle {
                visible: root.vmName !== ""
                width: parent.width
                height: visible ? 34 : 0
                color: "transparent"
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.leftMargin: 8
                    spacing: 7
                    Icon { anchors.verticalCenter: parent.verticalCenter; name: "monitor"; size: Tokens.iconMd; color: Tokens.textSecondary }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, contentCol.width - 60)
                        text: root.vmName
                        color: Tokens.textPrimary
                        font.pixelSize: Tokens.fontLabel
                        font.weight: Font.Normal
                        elide: Text.ElideRight
                    }
                }
            }
            Rectangle {
                visible: root.vmName !== ""
                width: parent.width
                height: visible ? 1 : 0
                color: Tokens.border
            }

            Repeater {
                id: rowRepeater
                model: { root.revision; return root.menuRows(); }
                delegate: Item {
                    width: contentCol.width
                    height: modelData.type === "sep" ? 9
                          : (modelData.type === "section" ? 24
                          : (modelData.type === "empty" ? 34 : Tokens.menuItemHeight))
                    readonly property bool isAction: modelData.type === "action"
                    property bool keyboardHighlighted: isAction
                                                       && root._navIndex >= 0
                                                       && root._navIndex === root._actionPos(index)
                    signal activated()
                    Rectangle {
                        visible: modelData.type === "sep"
                        x: 8; anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 16
                        height: 1
                        color: Tokens.border
                    }
                    Text {
                        visible: modelData.type === "section" || modelData.type === "empty"
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        text: modelData.label || ""
                        color: Tokens.textSecondary
                        font.pixelSize: modelData.type === "section" ? Tokens.fontCaption : Tokens.fontLabel
                        font.weight: Font.Normal
                    }
                    Rectangle {
                        visible: modelData.type === "action"
                        anchors.fill: parent
                        anchors.leftMargin: 2
                        anchors.rightMargin: 2
                        radius: Tokens.radiusSm
                        color: actionMouse.pressed ? Tokens.pressed
                             : ((actionMouse.containsMouse || keyboardHighlighted) ? Tokens.active : "transparent")
                    }
                    Row {
                        visible: modelData.type === "action"
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        spacing: 9
                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: modelData.icon || "power"
                            size: Tokens.iconLg
                            color: modelData.danger === true ? Tokens.danger
                                 : ((actionMouse.containsMouse || keyboardHighlighted) ? Tokens.brand : Tokens.textSecondary)
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.danger === true
                                  ? ((modelData.label || "") + "…")
                                  : (modelData.label || "")
                            color: modelData.danger === true ? Tokens.danger
                                 : ((actionMouse.containsMouse || keyboardHighlighted) ? Tokens.brandText : Tokens.menuText)
                            font.pixelSize: Tokens.menuFontSize
                            font.weight: Font.Normal
                        }
                    }
                    MouseArea {
                        id: actionMouse
                        objectName: modelData.type === "action"
                                    ? ("powerAction_" + (modelData.id || "")) : ""
                        anchors.fill: parent
                        visible: modelData.type === "action"
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: parent.activated()
                    }
                    onActivated: root.requestAction(modelData.id || "", modelData.danger === true)
                }
            }
        }
    }

    Connections {
        target: root.actions ? root.actions : null
        ignoreUnknownSignals: true
        function onLayoutChanged() { root.revision++ }
        function onModelReset() { root.revision++ }
    }

    // 危险项确认宿主：发 confirmRequested，宿主弹框后回调 actionTriggered。
    // 首选项 confirmForceOff 关闭时，危险项直接执行。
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
    function openAt(item, x, y) {
        root.x = x;
        root.y = y;
        root.revision++;
        root.open();
    }
}
