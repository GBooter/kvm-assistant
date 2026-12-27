// 设计稿下拉菜单（替代 DTK D.Menu 的 popup/close 接口）
import QtQuick 2.15
import QtQuick.Controls 2.15
import "../components"

Popup {
    id: root
    property var _items: []
    default property alias contentData: col.data
    width: 236
    implicitWidth: 236
    implicitHeight: col.implicitHeight + 10
    height: implicitHeight
    padding: 5
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    background: Rectangle {
        color: Tokens.menuBg
        border.color: Tokens.borderStrong
        border.width: 1
        radius: Tokens.radiusMd
    }
    // 阶段 4：弹层菜单方向键导航（↑/↓/Home/End 移动高亮，Enter/Space 触发，Esc 由 closePolicy 关闭）
    property int _navIndex: -1
    function _navItems() {
        var arr = [];
        for (var i = 0; i < col.children.length; ++i) {
            var c = col.children[i];
            if (c && c.hasOwnProperty("separator") && !c.separator && c.enabled !== false)
                arr.push(c);
        }
        return arr;
    }
    function _applyNav() {
        var list = _navItems();
        for (var i = 0; i < col.children.length; ++i) {
            var c = col.children[i];
            if (c && c.hasOwnProperty("keyboardHighlighted"))
                c.keyboardHighlighted = (root._navIndex >= 0 && root._navIndex < list.length)
                                        && (c === list[root._navIndex]);
        }
    }
    function _move(delta) {
        var n = _navItems().length;
        if (n === 0) return;
        root._navIndex = Math.max(0, Math.min(n - 1, root._navIndex + delta));
        _applyNav();
    }
    function _selectFirst() { root._navIndex = 0; _applyNav() }
    function _selectLast() {
        var n = _navItems().length;
        if (n > 0) { root._navIndex = n - 1; _applyNav() }
    }
    function _activate() {
        var list = _navItems();
        if (root._navIndex >= 0 && root._navIndex < list.length) {
            list[root._navIndex].triggered();
            root.close();
        }
    }
    onOpened: { root._navIndex = -1; root._move(1); contentItem.forceActiveFocus() }
    onClosed: { root._navIndex = -1; root._applyNav() }

    contentItem: Item {
        // 无障碍：菜单弹层暴露为弹出菜单（Accessible 只能附加到 Item/Action，不能加在 Popup 上）
        Accessible.role: Accessible.PopupMenu
        implicitHeight: col.implicitHeight
        Keys.onDownPressed: function(event) { root._move(1); event.accepted = true }
        Keys.onUpPressed: function(event) { root._move(-1); event.accepted = true }
        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Home) { root._selectFirst(); event.accepted = true }
            else if (event.key === Qt.Key_End) { root._selectLast(); event.accepted = true }
        }
        Keys.onReturnPressed: function(event) { root._activate(); event.accepted = true }
        Keys.onEnterPressed: function(event) { root._activate(); event.accepted = true }
        Keys.onSpacePressed: function(event) { root._activate(); event.accepted = true }
        Column {
            id: col
            width: parent ? parent.width : 220
            spacing: 0
        }
    }
    function popup(item, x, y) {
        var target = root.parent ? root.parent : item;
        var p = item.mapToItem(target, 0, 0);
        root.x = p.x + (x || 0);
        root.y = p.y + (y || 0);
        root.open();
    }
}
