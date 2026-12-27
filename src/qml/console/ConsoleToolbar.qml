// 控制台工具栏（P6 / 设计图场景 2）：与主工具栏/菜单/库右键共用 PowerButton + PowerMenu 门控；
// 更换 ISO 复用 MediaPickerPopup；CAD/缩放/全屏/截图/外部显示只发意图，不直接碰电源。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

Item {
    id: root
    objectName: "consoleToolbar"
    property string domain: ""
    property string powerDefault: "start"
    // 主按钮文案由动作 id 映射（ShellState.powerDefaultAction 是 id，不是文案）
    readonly property string powerDefaultLabel: root.powerLabelFor(root.powerDefault)

    function powerLabelFor(actionId) {
        if (actionId === "shutdown") return qsTr("关机");
        if (actionId === "resume") return qsTr("继续");
        if (actionId === "forceoff") return qsTr("强制关机");
        if (actionId === "forcereboot") return qsTr("强制重启");
        return qsTr("启动");
    }

    signal powerActionRequested(string actionId)
    signal confirmRequested(string actionId, string message)
    signal isoRequested()
    signal cadRequested()
    signal fitRequested()
    signal fullRequested()
    signal screenshotRequested()
    signal externalRequested()
    signal closeDisplayRequested()

    implicitHeight: 40

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Tokens.spacing(2)
        anchors.rightMargin: Tokens.spacing(2)
        spacing: Tokens.spacing(1)

        PowerButton {
            objectName: "consolePowerButton"
            menuObjectName: "consolePowerMenu"
            Layout.preferredWidth: 160
            Layout.minimumWidth: 96
            defaultLabel: root.powerDefaultLabel
            defaultActionId: root.powerDefault
            defaultDanger: root.powerDefault === "forceoff" || root.powerDefault === "forcereboot"
                           || root.powerDefault === "abortstate"
            enabledAction: (typeof Shell !== "undefined" && Shell)
                           && Shell.selectedDomain === root.domain
            actions: (typeof Shell !== "undefined" && Shell) ? Shell.powerActions : undefined
            vmName: root.domain
            onActionTriggered: function(actionId) { root.powerActionRequested(actionId) }
            onConfirmRequested: function(actionId, message) { root.confirmRequested(actionId, message) }
        }
        Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 22; color: Tokens.surface3 }
        D.Button {
            objectName: "consoleIsoButton"
            text: qsTr("ISO…")
            flat: true
            leftPadding: Tokens.spacing(2)
            rightPadding: Tokens.spacing(2)
            Layout.preferredWidth: implicitWidth
            Layout.minimumWidth: 44
            Layout.fillWidth: false
            onClicked: root.isoRequested()
        }
        D.Button {
            objectName: "consoleCadButton"
            text: qsTr("CAD")
            flat: true
            leftPadding: Tokens.spacing(2)
            rightPadding: Tokens.spacing(2)
            Layout.preferredWidth: implicitWidth
            Layout.minimumWidth: 44
            Layout.fillWidth: false
            onClicked: root.cadRequested()
        }
        D.Button {
            objectName: "consoleFitButton"
            text: qsTr("适应")
            flat: true
            leftPadding: Tokens.spacing(2)
            rightPadding: Tokens.spacing(2)
            Layout.preferredWidth: implicitWidth
            Layout.minimumWidth: 44
            Layout.fillWidth: false
            onClicked: root.fitRequested()
        }
        D.Button {
            objectName: "consoleFullButton"
            text: qsTr("全屏")
            flat: true
            leftPadding: Tokens.spacing(2)
            rightPadding: Tokens.spacing(2)
            Layout.preferredWidth: implicitWidth
            Layout.minimumWidth: 44
            Layout.fillWidth: false
            onClicked: root.fullRequested()
        }
        D.Button {
            objectName: "consoleScreenshotButton"
            text: qsTr("截图")
            flat: true
            leftPadding: Tokens.spacing(2)
            rightPadding: Tokens.spacing(2)
            Layout.preferredWidth: implicitWidth
            Layout.minimumWidth: 44
            Layout.fillWidth: false
            onClicked: root.screenshotRequested()
        }
        D.Button {
            objectName: "consoleExternalButton"
            text: ((typeof ConsoleCtl !== "undefined" && ConsoleCtl) ? ConsoleCtl.backend : "builtin") === "external"
                  ? qsTr("内置控制台") : qsTr("外部显示")
            flat: true
            leftPadding: Tokens.spacing(2)
            rightPadding: Tokens.spacing(2)
            Layout.preferredWidth: implicitWidth
            Layout.minimumWidth: 44
            Layout.fillWidth: false
            visible: (typeof ConsoleCtl !== "undefined" && ConsoleCtl)
                     ? ConsoleCtl.backend === "external" : false
            onClicked: root.externalRequested()
        }
        Item { Layout.fillWidth: true }
        D.Button {
            objectName: "consoleDisconnectButton"
            text: qsTr("断开")
            flat: true
            leftPadding: Tokens.spacing(2)
            rightPadding: Tokens.spacing(2)
            Layout.preferredWidth: implicitWidth
            Layout.minimumWidth: 44
            Layout.fillWidth: false
            onClicked: root.closeDisplayRequested()
        }
    }
}
