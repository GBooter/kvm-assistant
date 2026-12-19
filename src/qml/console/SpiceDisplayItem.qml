// 控制台 SPICE 画面（P6 / P0-S1 QQuickPaintedItem 路线）：
// C++ SpicePaintItem 负责绘制 QImage 帧与远端光标；本组件负责输入转发与未连接提示。
// 每个 VM 标签独立持有一个 SpiceDisplaySession（ConsoleCtl.displayFor(domain)）。
import QtQuick 2.15
import QtQuick.Controls 2.15
import KVM.Console 1.0
import "../components"

Item {
    id: root
    objectName: "spiceDisplayItem"
    property string domain: ""
    property real zoom: 1.0
    property bool fitToView: true
    property var session: (typeof ConsoleCtl !== "undefined" && ConsoleCtl
                           && ConsoleCtl.backend === "builtin")
                          ? ConsoleCtl.displayFor(root.domain) : null

    // C++ SpiceDisplaySession::lastError 为中文源；已知错误按 key 走 qsTr，语言切换后重新求值。
    function errorTextFor(msg) {
        if (!msg)
            return "";
        if (msg === "SPICE 认证失败")
            return qsTr("SPICE 认证失败");
        if (msg === "SPICE 连接错误")
            return qsTr("SPICE 连接错误");
        if (msg === "SPICE 显示模块未编译（缺少 spice-client-glib-2.0），可改用外部 virt-viewer 显示")
            return qsTr("SPICE 显示模块未编译（缺少 spice-client-glib-2.0），可改用外部 virt-viewer 显示");
        return msg;
    }

    SpicePaintItem {
        id: paint
        objectName: "spicePaintItem"
        anchors.fill: parent
        session: root.session
        zoom: root.zoom
        fitToView: root.fitToView
        focus: true
        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Control || event.key === Qt.Key_Alt)
                return;   // 留给 Ctrl+Alt 释放宿主机焦点
            paint.sendKey(event.key, true);
            event.accepted = true;
        }
        Keys.onReleased: function(event) {
            paint.sendKey(event.key, false);
            event.accepted = true;
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
        hoverEnabled: true
        onPressed: {
            paint.forceActiveFocus();
            paint.sendMouseAt(Qt.point(mouse.x, mouse.y), mouse.buttons, 1);
        }
        onReleased: paint.sendMouseAt(Qt.point(mouse.x, mouse.y), mouse.buttons, 2)
        onPositionChanged: if (mouse.buttons !== 0)
                               paint.sendMouseAt(Qt.point(mouse.x, mouse.y), mouse.buttons, 0)
        onWheel: {
            if (wheel.angleDelta.y > 0)
                root.zoom = Math.min(4.0, root.zoom + 0.1);
            else
                root.zoom = Math.max(0.25, root.zoom - 0.1);
            wheel.accepted = true;
        }
    }

    Text {
        objectName: "spicePlaceholder"
        anchors.centerIn: parent
        visible: !root.session || !root.session.connected
        text: {
            if (typeof ConsoleCtl !== "undefined" && ConsoleCtl
                && ConsoleCtl.backend === "external")
                return qsTr("当前使用外部显示后端，请点击工具栏“外部显示”打开 virt-viewer");
            if (!root.session)
                return qsTr("控制台未连接");
            if (root.session.lastError && root.session.lastError !== "")
                return root.errorTextFor(root.session.lastError);
            return qsTr("正在连接 %1…").arg(root.session.peer || "SPICE");
        }
        color: Tokens.textTertiary
        font.pixelSize: 13
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        width: Math.min(parent.width - Tokens.spacing(6), 420)
    }
}
