// 控制台 SPICE 画面：C++ SpicePaintItem 负责绘制 QImage 帧与远端光标；本组件负责输入转发与未连接提示卡。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Window 2.15
import KVM.Console 1.0
import "../components"
import "../dtk" as D

Item {
    id: root
    objectName: "spiceDisplayItem"
    property string domain: ""
    property real zoom: 1.0
    property bool fitToView: true
    // 自动同步模式：窗口尺寸变化时自动把窗口大小作为客户机分辨率下发；
    // 选择固定分辨率后关闭，避免窗口变化覆盖用户选择的固定分辨率。
    property bool autoSync: true
    // 依赖 ConsoleCtl.sessionCount（sessionsChanged）：虚拟机关机/断开显示时
    // session 会先置空再析构，避免画布持有已释放的 SpiceDisplaySession 指针。
    property var session: {
        var _sessions = (typeof ConsoleCtl !== "undefined" && ConsoleCtl)
                        ? ConsoleCtl.sessionCount : 0;
        return (typeof ConsoleCtl !== "undefined" && ConsoleCtl
                && ConsoleCtl.backend === "builtin")
               ? ConsoleCtl.existingSession(root.domain) : null;
    }

    // 向客户机发送指定分辨率（等价于物理显示器改变分辨率，需客户机代理或支持该机制的显卡驱动）。
    // - 已连接：applyMonitorConfig 记录期望尺寸并立刻下发；
    // - 未连接：只记录期望尺寸，连接/代理就绪后由会话层自动补发。
    // 返回 true 表示已下发/待补发；false 表示已连接但发送失败（未安装代理或客户机不支持）。
    function sendResolution(w, h) {
        if (!root.session || typeof paint === "undefined" || !paint)
            return false;
        if (root.session.connected)
            return paint.applyMonitorConfig(w, h) === true;
        paint.setPreferredDisplaySize(w, h);
        return true;
    }

    // 适应窗口：使用当前显示区域尺寸作为客户机分辨率。
    function syncGuestSize() {
        if (!root.fitToView || !root.autoSync || root.width < 64 || root.height < 64)
            return true;
        return root.sendResolution(Math.round(root.width), Math.round(root.height));
    }

    // 固定分辨率：只下发指定分辨率，不改变窗口缩放适配方式。
    function applyResolution(w, h) {
        if (w <= 0 || h <= 0)
            return false;
        return root.sendResolution(Math.round(w), Math.round(h));
    }
    onWidthChanged: if (root.fitToView && root.autoSync) sizeSyncTimer.restart()
    onHeightChanged: if (root.fitToView && root.autoSync) sizeSyncTimer.restart()
    onSessionChanged: if (root.session) sizeSyncTimer.restart()
    Timer {
        id: sizeSyncTimer
        interval: 120
        repeat: false
        onTriggered: root.syncGuestSize()
    }
    // SPICE invalidate 偶尔会漏到 UI 层（表现为画面停住、点击后看不到更新）。
    // 连接期间每 2 秒主动发一次全帧重绘，代价很低，且不需要重开窗口。
    Timer {
        interval: 2000
        repeat: true
        running: root.session && root.session.connected
        onTriggered: {
            if (root.session && typeof root.session.requestFullRepaint === "function")
                root.session.requestFullRepaint()
        }
    }
    Connections {
        target: root.session ? root.session : null
        ignoreUnknownSignals: true
        function onConnectedChanged(connected, message) {
            if (connected && root.fitToView && root.autoSync) {
                sizeSyncTimer.stop();
                root.syncGuestSize();
            }
        }
    }

    function errorTextFor(msg) {
        if (!msg)
            return "";
        if (msg === "SPICE 认证失败")
            return qsTr("SPICE 认证失败");
        if (msg === "SPICE 连接错误")
            return qsTr("SPICE 连接错误");
        if (msg === "SPICE 显示模块未编译（缺少 spice-client-glib-2.0），可改用外部 virt-viewer 显示")
            return qsTr("SPICE 显示模块未编译（缺少 spice-client-glib-2.0），可改用外部 virt-viewer 显示");
        if (msg === "客户机显示服务已停止（可能正在升级/重启图形服务），画面暂不可用")
            return qsTr("客户机显示服务已停止（可能正在升级或重启图形服务），画面暂不可用；升级完成后会自动恢复。请勿在此阶段关闭虚拟机。");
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
            if (event.isAutoRepeat) {
                event.accepted = true;
                return;
            }
            if (event.key === Qt.Key_Escape) {
                var win = Window.window;
                if (win && win.visibility === Window.FullScreen) {
                    if (typeof Shell !== "undefined" && Shell)
                        Shell.viewRequested("fullscreen");
                    event.accepted = true;
                    return;
                }
            }
            paint.sendKey(event.key, true);
            event.accepted = true;
        }
        Keys.onReleased: function(event) {
            if (event.isAutoRepeat) {
                event.accepted = true;
                return;
            }
            paint.sendKey(event.key, false);
            event.accepted = true;
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
        hoverEnabled: true
        onPressed: function(mouse) {
            paint.forceActiveFocus();
            paint.sendMouseAt(Qt.point(mouse.x, mouse.y), mouse.button, 1);
        }
        onReleased: function(mouse) { paint.sendMouseAt(Qt.point(mouse.x, mouse.y), mouse.button, 2) }
        onPositionChanged: function(mouse) {
            paint.sendMouseAt(Qt.point(mouse.x, mouse.y), mouse.buttons, 0)
        }
        onWheel: function(wheel) {
            paint.sendWheelAt(Qt.point(wheel.x, wheel.y), wheel.angleDelta.y);
            wheel.accepted = true;
        }
    }

    // 未连接提示卡（设计稿居中卡片）
    Rectangle {
        visible: !root.session || !root.session.connected
        anchors.centerIn: parent
        width: Math.min(parent.width - 64, 420)
        height: 132
        radius: Tokens.radiusLg
        color: Tokens.glass
        border.color: Tokens.glassBorder
        border.width: 1
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 18
            spacing: 10
            Icon {
                Layout.alignment: Qt.AlignHCenter
                name: "monitor"
                size: Tokens.iconHero
                color: Tokens.overImageDim
            }
            Text {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignHCenter
                horizontalAlignment: Text.AlignHCenter
                text: root.domain || "KVM"
                color: Tokens.overImage
                font.pixelSize: Tokens.fontBody
                font.bold: true
            }
            Text {
                objectName: "spicePlaceholder"
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignHCenter
                horizontalAlignment: Text.AlignHCenter
                visible: !root.session || !root.session.connected
                text: {
                    if (typeof ConsoleCtl !== "undefined" && ConsoleCtl
                        && ConsoleCtl.backend === "external")
                        return ConsoleCtl.externalRunning
                                ? qsTr("正在使用外部 virt-viewer 窗口显示；关闭该窗口后将自动切回内置控制台，也可在工具栏点击“内置控制台”。")
                                : qsTr("当前使用外部显示后端。可在工具栏点击“外部显示”或通过菜单“虚拟机 › 外部显示”打开 virt-viewer，也可在工具栏切换回“内置控制台”。");
                    if (!root.session)
                        return qsTr("正在准备内置控制台…");
                    if (root.session.lastError && root.session.lastError !== "")
                        return root.errorTextFor(root.session.lastError);
                    return qsTr("正在连接 %1…").arg(root.session.peer || "SPICE");
                }
                color: Tokens.overImageDim
                font.pixelSize: Tokens.fontSmall
                wrapMode: Text.Wrap
            }
            D.Button {
                objectName: "spiceOpenSerialHint"
                Layout.alignment: Qt.AlignHCenter
                visible: root.session && root.session.connected === false
                         && root.session.lastError
                         && root.session.lastError.indexOf("显示服务已停止") >= 0
                text: qsTr("打开串口控制台（查看升级日志）")
                onClicked: {
                    if (typeof Shell !== "undefined" && Shell)
                        Shell.openToolTab("serial");
                }
            }
        }
    }
}
