// 虚拟机控制台（P6 /【分配】§3.3 / 设计图场景 2）：
// VM 标签内嵌 SPICE 画面 + 顶部控制台工具栏 + 连接状态浮层 + 公共 ISO 弹层 + 电源二次确认。
// 会话生命周期由 ConsoleCtl 管理；关闭显示/标签只断 SPICE，绝不调用电源方法。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../components"
import "../console"

Item {
    id: root
    objectName: "consoleView"
    property string domain: ""
    property bool active: true
    property real zoom: 1.0
    property bool fitToView: true
    property string lastDomain: ""
    property string pendingPowerAction: ""
    property string statusText: ""
    property var ctl: (typeof ConsoleCtl !== "undefined" && ConsoleCtl) ? ConsoleCtl : null
    property string backend: (typeof ConsoleCtl !== "undefined" && ConsoleCtl) ? ConsoleCtl.backend : "builtin"

    onDomainChanged: {
        if (root.lastDomain && root.lastDomain !== root.domain && root.ctl)
            root.ctl.setActiveDomain(root.domain);
        root.lastDomain = root.domain;
        if (root.active && root.ctl && root.domain !== "" && root.backend === "builtin")
            root.ctl.openConsole(root.domain);
    }
    // 首选项切换显示后端：外部后端断开内置会话并提示使用工具栏“外部显示”。
    onBackendChanged: {
        if (!root.ctl || root.domain === "")
            return;
        if (root.backend === "external") {
            root.ctl.closeConsole(root.domain);
            root.statusText = qsTr("已切换为外部显示后端，请点击工具栏“外部显示”打开 virt-viewer");
        } else if (root.active) {
            root.statusText = "";
            root.ctl.openConsole(root.domain);
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Tokens.spacing(2)

        ConsoleToolbar {
            objectName: "consoleToolbar"
            Layout.fillWidth: true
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
            onFitRequested: {
                root.zoom = 1.0;
                root.fitToView = true;
                root.statusText = qsTr("已适应窗口");
            }
            onFullRequested: {
                root.fitToView = false;
                root.zoom = 1.0;
                root.statusText = qsTr("已切换到 1:1 显示；可用鼠标滚轮缩放");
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
                var problem = root.ctl.openExternal(root.domain);
                root.statusText = problem === "" ? root.ctl.screenshotStatus : problem;
            }
            onCloseDisplayRequested: {
                if (root.ctl)
                    root.ctl.closeConsole(root.domain);
                root.statusText = qsTr("已断开显示（虚拟机电源未改变）");
            }
        }

        Rectangle {
            objectName: "consoleDisplayHost"
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Tokens.radius(8)
            color: Tokens.surface2
            border.color: Tokens.surface3
            border.width: 1
            clip: true

            SpiceDisplayItem {
                id: display
                objectName: "consoleSpiceDisplay"
                anchors.fill: parent
                domain: root.domain
                zoom: root.zoom
                fitToView: root.fitToView
            }

            Rectangle {
                objectName: "consoleTopOverlay"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Tokens.spacing(2)
                implicitHeight: overlayText.implicitHeight + Tokens.spacing(2)
                radius: Tokens.radius(8)
                color: Qt.rgba(0, 0, 0, 0.35)
                visible: root.ctl ? (root.ctl.connected || root.statusText !== "") : false
                Text {
                    id: overlayText
                    objectName: "consoleOverlayText"
                    anchors.centerIn: parent
                    color: Qt.rgba(1, 1, 1, 0.95)
                    font.pixelSize: 11
                    text: {
                        if (root.statusText !== "")
                            return root.statusText;
                        if (!root.ctl)
                            return "";
                        return root.domain + " · " + (root.ctl.peer || "SPICE")
                               + (root.ctl.stats ? " · " + root.ctl.stats : "");
                    }
                }
            }
        }

        Text {
            objectName: "consoleHint"
            Layout.fillWidth: true
            text: qsTr("按 Ctrl+Alt 释放鼠标和键盘 · 点击画面后键盘输入转发到客户机 · 滚轮缩放")
            color: Tokens.textTertiary
            font.pixelSize: 11
        }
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
        // 主工具栏/查看菜单的“适应窗口”经 Shell.viewRequested("fit") 到达当前控制台。
        function onViewRequested(what) {
            if (what === "fit") {
                root.zoom = 1.0;
                root.fitToView = true;
                root.statusText = qsTr("已适应窗口");
            }
        }
    }

    Component.onCompleted: {
        root.lastDomain = root.domain;
        if (root.active && root.ctl && root.domain !== "" && root.backend === "builtin")
            root.ctl.openConsole(root.domain);
    }
    Component.onDestruction: {
        if (root.ctl && root.lastDomain !== "")
            root.ctl.closeConsole(root.lastDomain);
    }
}
