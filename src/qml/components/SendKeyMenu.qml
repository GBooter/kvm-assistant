// 发送按键菜单：与 virt-viewer 对齐的常用组合键（Ctrl+Alt+Del / Ctrl+Alt+Backspace / Ctrl+Alt+F1..F12 / PrtSc / Ctrl+F1）。
import QtQuick 2.15
import QtQuick.Controls 2.15
import "."

Popup {
    id: root
    objectName: "sendKeyMenu"
    signal keyRequested(string combo)

    width: 236
    implicitWidth: 236
    implicitHeight: column.implicitHeight + 10
    height: implicitHeight
    padding: 5
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    z: 10000
    background: Rectangle {
        color: Tokens.menuBg
        border.color: Tokens.borderStrong
        border.width: 1
        radius: Tokens.radiusMd
    }

    readonly property var entries: root.buildEntries()

    function buildEntries() {
        var items = [
            { label: qsTr("Ctrl+Alt+Delete"), combo: "ctrl+alt+delete" },
            { label: qsTr("Ctrl+Alt+Backspace"), combo: "ctrl+alt+backspace" },
            { sep: true }
        ];
        for (var i = 1; i <= 12; ++i)
            items.push({ label: "Ctrl+Alt+F" + i, combo: "ctrl+alt+f" + i });
        items.push({ sep: true });
        items.push({ label: qsTr("PrtSc"), combo: "print" });
        items.push({ label: "Ctrl+F1", combo: "ctrl+f1" });
        return items;
    }

    // 阶段 4：方向键导航（↑/↓/Home/End 移动高亮，Enter/Space 触发，Esc 由 closePolicy 关闭）
    property int _navIndex: -1
    function _activeIndices() {
        var arr = [];
        for (var i = 0; i < root.entries.length; ++i)
            if (root.entries[i].sep !== true) arr.push(i);
        return arr;
    }
    function _move(delta) {
        var n = _activeIndices().length;
        if (n === 0) return;
        root._navIndex = Math.max(0, Math.min(n - 1, root._navIndex + delta));
    }
    function _activate() {
        var idxs = _activeIndices();
        if (root._navIndex < 0 || root._navIndex >= idxs.length) return;
        var d = entryRepeater.itemAt(idxs[root._navIndex]);
        if (d) d.activated();
    }
    onOpened: { root._navIndex = 0; contentItem.forceActiveFocus() }
    onClosed: root._navIndex = -1

    function popupAt(item, dx, dy) {
        var target = root.parent ? root.parent : item;
        var p = item.mapToItem(target, 0, 0);
        var x = p.x + (dx || 0);
        if (target && target.width > 0)
            x = Math.max(0, Math.min(x, target.width - root.width));
        root.x = x;
        root.y = p.y + item.height + 2 + (dy || 0);
        root.open();
    }

    contentItem: Item {
        implicitHeight: column.implicitHeight
        Keys.onDownPressed: function(event) { root._move(1); event.accepted = true }
        Keys.onUpPressed: function(event) { root._move(-1); event.accepted = true }
        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Home) { root._navIndex = 0; event.accepted = true }
            else if (event.key === Qt.Key_End) { root._navIndex = root._activeIndices().length - 1; event.accepted = true }
        }
        Keys.onReturnPressed: function(event) { root._activate(); event.accepted = true }
        Keys.onEnterPressed: function(event) { root._activate(); event.accepted = true }
        Keys.onSpacePressed: function(event) { root._activate(); event.accepted = true }
        Column {
            id: column
            width: parent.width
            spacing: 0
            Repeater {
                id: entryRepeater
                model: root.entries
                delegate: Item {
                    width: column.width
                    height: modelData.sep === true ? 9 : Tokens.menuItemHeight
                    property int navPos: {
                        var n = 0;
                        for (var k = 0; k <= index; ++k)
                            if (root.entries[k].sep !== true) ++n;
                        return n - 1;
                    }
                    property bool keyboardHighlighted: modelData.sep !== true
                                                       && root._navIndex >= 0
                                                       && root._navIndex === navPos
                    signal activated()
                    Rectangle {
                        visible: modelData.sep === true
                        x: 8
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 16
                        height: 1
                        color: Tokens.border
                    }
                    Rectangle {
                        visible: modelData.sep !== true
                        anchors.fill: parent
                        anchors.leftMargin: 2; anchors.rightMargin: 2
                        radius: Tokens.radiusSm
                        color: rowMouse.pressed ? Tokens.pressed
                             : ((rowMouse.containsMouse || keyboardHighlighted) ? Tokens.active : "transparent")
                    }
                    Text {
                        visible: modelData.sep !== true
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        text: modelData.sep === true ? "" : (modelData.label || "")
                        color: (rowMouse.containsMouse || keyboardHighlighted) ? Tokens.brandText : Tokens.menuText
                        font.pixelSize: Tokens.menuFontSize
                        font.weight: Font.Normal
                        elide: Text.ElideRight
                    }
                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: modelData.sep !== true
                        onClicked: parent.activated()
                    }
                    onActivated: {
                        root.close();
                        root.keyRequested(modelData.combo || "");
                    }
                }
            }
        }
    }
}
