// 主工具栏：首控件为电源下拉（PowerButton），无「库」按钮（【方案】§4.1/§7.3-2）
// 顺序：电源下拉 | 分隔 | 快照▾ / 更换 ISO / 发送 Ctrl+Alt+Del | 适应窗口 / 全屏 | 环境 chip / 设置
// 门控来自 Shell（ShellState）：activeVmPowerState / powerDefaultAction / powerActions / envReady。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "components"

Item {
    id: root
    objectName: "mainToolBar"
    height: 44

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        spacing: Tokens.spacing(1)

        // §7.3-2：首个控件必须是电源下拉；无「库」切换按钮。
        PowerButton {
            id: power
            objectName: "mainPowerButton"
            Layout.preferredWidth: 150
            defaultLabel: shellDefaultLabel()
            enabledAction: hasSelection()
            actions: shellActions()
            vmName: shellVmName()
            onActionTriggered: function(id) { dispatchPower(id); }
            onConfirmRequested: function(id, msg) { root.dangerActionRequested(id, msg); }
        }

        Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 24; color: Tokens.surface3 }

        // 快照 ▾：下拉（拍摄快照… / 快照管理器…），选中 VM 时可用（分配 §2.2）。
        D.Button {
            objectName: "toolSnapshot"
            text: qsTr("快照 ▾")
            flat: true
            enabled: hasSelection()
            onClicked: {
                snapshotMenu.x = 8;
                snapshotMenu.y = root.height;
                snapshotMenu.open();
            }
        }
        Popup {
            id: snapshotMenu
            objectName: "toolSnapshotMenu"
            width: 180
            padding: Tokens.spacing(1)
            modal: false
            focus: true
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
            Column {
                anchors.fill: parent
                Item {
                    objectName: "toolSnapshotCreate"
                    width: parent.width; height: 32
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left; anchors.leftMargin: Tokens.spacing(2)
                        text: qsTr("拍摄快照…"); color: Tokens.textPrimary; font.pixelSize: 13
                    }
                    MouseArea { anchors.fill: parent; onClicked: { snapshotMenu.close(); root.dispatchSnapshot("create") } }
                }
                Item {
                    objectName: "toolSnapshotManager"
                    width: parent.width; height: 32
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left; anchors.leftMargin: Tokens.spacing(2)
                        text: qsTr("快照管理器…"); color: Tokens.textPrimary; font.pixelSize: 13
                    }
                    MouseArea { anchors.fill: parent; onClicked: { snapshotMenu.close(); root.dispatchSnapshot("manager") } }
                }
            }
        }
        D.Button { objectName: "toolIso"; text: qsTr("更换 ISO"); flat: true; onClicked: if (Shell) Shell.mediaPickerRequested(); }
        D.Button { objectName: "toolCad"; text: qsTr("Ctrl+Alt+Del"); flat: true; onClicked: root.actionRequested("ctrlAltdel"); }

        Item { Layout.fillWidth: true }

        D.Button { objectName: "toolFit"; text: qsTr("适应窗口"); flat: true; onClicked: root.actionRequested("fitWindow"); }
        D.Button { objectName: "toolFull"; text: qsTr("全屏"); flat: true; onClicked: root.actionRequested("fullscreen"); }

        // 环境 chip：文案/颜色随 envReady 切换（§7.3-5）；envReady=true 时不显示警示条，仅 chip 体现。
        Rectangle {
            objectName: "envChip"
            Layout.preferredHeight: 24
            Layout.preferredWidth: chipText.implicitWidth + Tokens.spacing(3)
            radius: Tokens.spacing(2)
            color: shellEnvReady() ? Tokens.successBg : Tokens.warningBg
            Text {
                id: chipText
                objectName: "envChipText"
                anchors.centerIn: parent
                text: shellEnvReady() ? qsTr("环境就绪") : qsTr("环境缺失 %1 项").arg(shellEnvMissing())
                color: shellEnvReady() ? Tokens.success : Tokens.warning
                font.pixelSize: 12
            }
            // 点击打开环境管家标签（分配 §2.2）。
            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.openEnvManager()
            }
        }
        D.Button { objectName: "toolSettings"; text: qsTr("设置"); flat: true; onClicked: if (Shell) Shell.preferencesRequested(); }
    }

    signal actionRequested(string actionId)
    signal dangerActionRequested(string actionId, string message)

    // 主按钮标签由 ShellState.powerDefaultAction 单一来源计算（Q2 归一：不在此自行判定状态）。
    function shellDefaultLabel() {
        if (!Shell) return qsTr("启动");
        var a = Shell.powerDefaultAction;
        if (a === "shutdown") return qsTr("关机");
        if (a === "resume") return qsTr("继续");
        if (a === "forceoff") return qsTr("强制关机");
        if (a === "forcereboot") return qsTr("强制重启");
        return qsTr("启动");
    }
    function hasSelection() { return Shell ? Shell.selectedDomain !== "" : false; }
    function shellActions() { return Shell ? Shell.powerActions : undefined; }
    function shellVmName() { return Shell ? Shell.selectedDomain : ""; }
    function shellEnvReady() { return Shell ? Shell.envReady : true; }
    function shellEnvMissing() { return Shell ? Shell.envMissingCount : 0; }
    function dispatchPower(id) {
        var finalId = id === "__default__" ? (Shell ? Shell.powerDefaultAction : "start") : id;
        if (Shell) Shell.invokePowerAction(finalId, Shell.selectedDomain);
    }
    function dispatchSnapshot(actionId) {
        if (typeof Shell === "undefined" || !Shell)
            return;
        if (actionId === "create")
            Shell.snapshotCreateRequested();
        else
            Shell.snapshotRequested();
    }
    function openEnvManager() {
        if (Shell)
            Shell.openToolTab("env");
    }
}
