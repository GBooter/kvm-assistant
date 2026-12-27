// 虚拟机控制台：整页内嵌 SPICE 画面（无额外悬浮控制条，操作入口统一并入主工具栏/虚拟机菜单）。
// 会话生命周期由 ConsoleCtl 管理；只断显示绝不调用电源方法；状态提示 2.4 秒自动隐藏。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"
import "../console"

Item {
    id: root
    objectName: "consoleView"
    property string domain: ""
    property bool active: true
    property real zoom: 1.0
    property bool fitToView: true
    // 是否随窗口尺寸自动同步客户机分辨率；选择固定分辨率后关闭，由“适应窗口”重新开启。
    property bool autoSyncResolution: true
    property string manualResolution: ""
    property string lastDomain: ""
    property string pendingPowerAction: ""
    property string statusText: ""
    property bool guestToolsHintVisible: false
    property var ctl: (typeof ConsoleCtl !== "undefined" && ConsoleCtl) ? ConsoleCtl : null
    property string backend: (typeof ConsoleCtl !== "undefined" && ConsoleCtl) ? ConsoleCtl.backend : "builtin"

    onDomainChanged: {
        if (root.lastDomain && root.lastDomain !== root.domain && root.ctl)
            root.ctl.setActiveDomain(root.domain);
        root.lastDomain = root.domain;
        root.guestToolsHintVisible = false;
        if (root.active && root.ctl && root.domain !== "" && root.backend === "builtin")
            root.ctl.openConsole(root.domain);
    }
    onBackendChanged: {
        if (!root.ctl || root.domain === "")
            return;
        if (root.backend === "external") {
            root.statusText = root.ctl.statusMessage !== ""
                    ? root.ctl.statusMessage
                    : qsTr("正在使用外部 virt-viewer 窗口显示");
        } else if (root.active) {
            root.ctl.openConsole(root.domain);
            root.statusText = root.ctl.statusMessage !== "" ? root.ctl.statusMessage : "";
        }
    }
    onStatusTextChanged: if (statusText !== "") statusTimer.restart()
    Timer {
        id: statusTimer
        interval: 2400
        repeat: false
        onTriggered: root.statusText = ""
    }

    // 隐藏的兼容工具栏：保留既有对象树/交互契约（可见入口已并入主工具栏与菜单）。
    ConsoleToolbar {
        id: hiddenToolbar
        objectName: "consoleToolbar"
        x: 0; y: 0
        width: 640; height: 0
        opacity: 0
        clip: true
        domain: root.domain
        powerDefault: (typeof Shell !== "undefined" && Shell) ? Shell.powerDefaultAction : "start"
        onPowerActionRequested: function(actionId) {
            var finalId = actionId === "__default__"
                          ? ((typeof Shell !== "undefined" && Shell) ? Shell.powerDefaultAction : "start")
                          : actionId;
            if (typeof Shell !== "undefined" && Shell)
                Shell.invokePowerAction(finalId, root.domain);
        }
        onConfirmRequested: function(actionId, message) {
            root.pendingPowerAction = actionId;
            powerConfirm.message = message;
            powerConfirm.open();
        }
        onIsoRequested: {
            mediaPicker.openFor("");
            mediaPicker.selectedTarget = root.domain;
        }
        onCadRequested: {
            if (root.ctl && root.ctl.backend === "builtin")
                root.ctl.sendCtrlAltDel();
            else if (typeof Shell !== "undefined" && Shell)
                Shell.invokePowerAction("ctrlAltdel", root.domain);
        }
        onFitRequested: root.fitNow()
        onFullRequested: {
            if (typeof Shell !== "undefined" && Shell)
                Shell.viewRequested("fullscreen");
        }
        onScreenshotRequested: {
            if (!root.ctl) {
                root.statusText = qsTr("控制台服务不可用");
                return;
            }
            var problem = root.ctl.requestScreenshot("");
            root.statusText = problem === "" ? root.ctl.screenshotStatus : problem;
        }
        onExternalRequested: {
            if (!root.ctl) {
                root.statusText = qsTr("控制台服务不可用");
                return;
            }
            var problem = root.ctl.switchDisplayBackend(root.domain);
            root.statusText = problem === "" ? root.ctl.statusMessage : problem;
        }
        onCloseDisplayRequested: {
            if (root.ctl)
                root.ctl.closeConsole(root.domain);
            root.statusText = qsTr("已断开显示（虚拟机电源未改变）");
        }
    }

    Rectangle {
        objectName: "consoleDisplayHost"
        anchors.fill: parent
        color: Tokens.wallpaper2
        clip: true

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: Tokens.wallpaper1 }
                GradientStop { position: 0.45; color: Tokens.wallpaper2 }
                GradientStop { position: 0.78; color: Tokens.wallpaper3 }
                GradientStop { position: 1.0; color: Tokens.wallpaper4 }
            }
        }

        SpiceDisplayItem {
            id: display
            objectName: "consoleSpiceDisplay"
            anchors.fill: parent
            domain: root.domain
            zoom: root.zoom
            fitToView: root.fitToView
            autoSync: root.autoSyncResolution
        }

        // 仅保留自动隐藏的短暂操作反馈，不再绘制常驻控制条。
        Rectangle {
            objectName: "consoleStatusOverlay"
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 14
            visible: root.statusText !== ""
            height: 28
            radius: Tokens.radiusMd
            width: overlayText.implicitWidth + 24
            color: Tokens.glass
            border.color: Tokens.glassBorder
            border.width: 1
            z: 20
            Text {
                id: overlayText
                objectName: "consoleOverlayText"
                anchors.centerIn: parent
                color: Tokens.overImage
                font.pixelSize: Tokens.fontCaption
                text: root.statusText
            }
        }

        // 未安装 spice-vdagent 导致无法自动调整分辨率时的可操作引导卡片：
        // 不再只弹一条短暂提示，而是给出原因、后续效果，并可直接打开「客户机工具」查看/复制安装命令。
        Rectangle {
            objectName: "guestToolsHint"
            visible: root.guestToolsHintVisible
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 20
            width: Math.min(560, parent.width - 48)
            height: guestToolsHintCol.implicitHeight + 24
            radius: Tokens.radiusMd
            color: Tokens.menuBg
            border.color: Tokens.borderStrong
            border.width: 1
            z: 21

            ColumnLayout {
                id: guestToolsHintCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 12
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Icon {
                        name: "info"
                        size: Tokens.iconLg
                        color: Tokens.brand
                        Layout.alignment: Qt.AlignVCenter
                    }
                    Text {
                        text: qsTr("无法自动调整分辨率")
                        color: Tokens.textPrimary
                        font.pixelSize: Tokens.fontBody
                        font.bold: true
                        Layout.fillWidth: true
                    }
                }
                Text {
                    objectName: "guestToolsHintText"
                    Layout.fillWidth: true
                    text: root.guestToolsHintMessage()
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Item { Layout.fillWidth: true }
                    D.Button {
                        objectName: "guestToolsHintOpen"
                        text: qsTr("查看安装方法")
                        highlighted: true
                        Layout.preferredHeight: Tokens.controlHeightSm
                        leftPadding: 10
                        rightPadding: 10
                        onClicked: {
                            root.guestToolsHintVisible = false;
                            if (typeof Shell !== "undefined" && Shell)
                                Shell.requestConfigTools();
                        }
                    }
                    D.Button {
                        objectName: "guestToolsHintDismiss"
                        text: qsTr("知道了")
                        flat: true
                        Layout.preferredHeight: Tokens.controlHeightSm
                        leftPadding: 10
                        rightPadding: 10
                        onClicked: root.guestToolsHintVisible = false
                    }
                }
            }
        }
    }

    // 兼容对象（隐藏）
    Text {
        objectName: "consoleHint"
        visible: false
        text: qsTr("点击画面后键盘鼠标输入转发到客户机；滚轮转发给客户机；适应窗口会同步客户机分辨率")
    }

    MediaPickerPopup {
        id: mediaPicker
        objectName: "consoleMediaPicker"
        anchors.fill: parent
    }

    ConfirmDialog {
        id: powerConfirm
        objectName: "consolePowerConfirm"
        titleText: qsTr("请确认")
        confirmText: qsTr("确定")
        danger: true
        onAccepted: {
            if (root.pendingPowerAction !== "" && typeof Shell !== "undefined" && Shell)
                Shell.invokePowerAction(root.pendingPowerAction, root.domain);
            root.pendingPowerAction = "";
        }
    }

    Connections {
        target: (typeof Shell !== "undefined" && Shell) ? Shell : null
        function onTabCloseRequested(tabId) {
            if (root.ctl && tabId === "vm:" + root.lastDomain)
                root.ctl.closeConsole(root.lastDomain);
        }
        function onViewRequested(what) {
            if (what === "fit") {
                root.fitNow();
            } else if (typeof what === "string" && what.indexOf("resolution:") === 0) {
                var parts = what.substring(11).split("x");
                var w = parseInt(parts[0], 10);
                var h = parseInt(parts[1], 10);
                if (w > 0 && h > 0)
                    root.applyResolution(w, h);
            }
        }
    }

    // 发送失败时区分「代理未就绪」与「驱动不接受」，避免已安装 vdagent 的用户被误导。
    function guestToolsHintMessage() {
        var s = (typeof display !== "undefined" && display) ? display.session : null;
        if (!s)
            return qsTr("当前未使用内嵌 SPICE 控制台，无法同步客户机分辨率；请切换回内置控制台。");
        if (s.agentConnected)
            return qsTr("客户机后台服务已连接，但桌面会话没有应用新分辨率。请在客户机终端确认：1）ps -ef | grep spice-vdagent 同时存在 spice-vdagent 用户进程（未运行时执行 systemctl --user start spice-vdagent.service，该 unit 无 [Install] 段，登录自启由 /etc/xdg/autostart/spice-vdagent.desktop 负责）；2）显卡为 qxl/virtio 并已安装客户机驱动（Debian 系 qxl 需 xserver-xorg-video-qxl，virtio 需 xserver-xorg-video-qxl/virtio-gpu 对应驱动）；使用 vmvga 时 KVM 下客户机仅能放大分辨率，缩小会因旧 RandR 限制失败，建议改用 qxl/virtio；若客户机运行 Wayland 桌面（GNOME/KDE/Treeland 等），spice-vdagent 不支持在 Wayland 会话中修改分辨率，需登录 X11/Xorg 会话或在客户机显示设置中手动调整。");
        return qsTr("当前客户机未安装或未启动 spice-vdagent，画面已按窗口比例缩放。安装并启动客户机工具后，调整窗口大小或点击「适应窗口」即可自动同步分辨率，剪贴板与共享目录也会一并生效。");
    }

    function fitNow() {
        root.zoom = 1.0;
        root.fitToView = true;
        root.autoSyncResolution = true;
        root.manualResolution = "";
        var synced = true;
        if (typeof display !== "undefined" && display && display.syncGuestSize)
            synced = display.syncGuestSize();
        root.guestToolsHintVisible = (synced === false);
        root.statusText = synced === false
                ? qsTr("已适应窗口（仅缩放画面）")
                : qsTr("已适应窗口");
        statusTimer.restart();
    }

    // 发送固定分辨率到客户机：停止窗口尺寸自动覆盖，画面仍按比例缩放适配当前窗口。
    function applyResolution(width, height) {
        root.zoom = 1.0;
        root.fitToView = true;
        root.autoSyncResolution = false;
        root.manualResolution = width + "x" + height;
        var sent = false;
        if (typeof display !== "undefined" && display && display.applyResolution)
            sent = display.applyResolution(width, height);
        root.guestToolsHintVisible = (sent === false);
        root.statusText = sent === false
                ? qsTr("无法发送分辨率 %1×%2：客户机未安装客户机工具或显卡驱动不支持").arg(width).arg(height)
                : qsTr("已发送分辨率 %1×%2 到客户机").arg(width).arg(height);
        statusTimer.restart();
    }

    function sendKeyCombo(combo) {
        if (!combo)
            return;
        if (root.ctl && root.ctl.domain === root.domain && root.ctl.backend === "builtin") {
            root.ctl.sendKeyCombo(combo);
            root.statusText = root.ctl.statusMessage;
        } else if (typeof Vm !== "undefined" && Vm && root.domain !== "") {
            Vm.sendKey(root.domain, combo);
            root.statusText = qsTr("已发送按键：%1").arg(combo);
        }
    }

    function stateLabel() {
        var s = (typeof Shell !== "undefined" && Shell) ? Shell.activeVmPowerState : "running";
        if (s === "paused") return qsTr("已暂停");
        if (s === "running") return qsTr("运行中");
        if (s === "saved") return qsTr("已保存状态");
        return qsTr("已关机");
    }

    Component.onCompleted: {
        root.lastDomain = root.domain;
        if (root.active && root.ctl && root.domain !== "") {
            if (root.backend === "builtin")
                root.ctl.openConsole(root.domain);
            else if (root.ctl.statusMessage !== "")
                root.statusText = root.ctl.statusMessage;
        }
    }
    Component.onDestruction: {
        if (root.ctl && root.lastDomain !== "")
            root.ctl.closeConsole(root.lastDomain);
    }
}
