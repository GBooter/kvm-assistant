// 电源下拉主按钮：主按钮执行 ShellState.powerDefaultAction，右侧 ▾ 展开 PowerMenu（【分配】§2.2 / §7.3-2）
// 四入口（工具栏/控制台/菜单/右键）共用此组件 + PowerMenu；门控来自 ShellState，无选中时整组禁用。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "."

Item {
    id: root
    objectName: "powerButton"
    // 主按钮当前标签（由 ShellState 按 VM 状态计算：启动/关机/继续）
    property string defaultLabel: qsTr("启动")
    property bool enabledAction: true             // 无选中/动作不适用时 false → 整组置灰
    property var actions: undefined               // 透传给 PowerMenu（可注入）
    property string vmName: ""
    property string menuObjectName: "powerMenu"   // P6：四入口复用时区分对象树断言
    signal actionTriggered(string actionId)
    signal confirmRequested(string actionId, string message)   // 危险项，宿主弹 ConfirmDialog

    implicitWidth: row.implicitWidth
    implicitHeight: 36

    RowLayout {
        id: row
        anchors.fill: parent
        spacing: 0
        D.Button {
            objectName: "powerMainButton"
            text: root.defaultLabel
            enabled: root.enabledAction
            highlighted: true
            Layout.fillHeight: true
            onClicked: root.actionTriggered("__default__")  // 宿主映射为 powerDefaultAction
        }
        D.Button {
            objectName: "powerMenuArrow"
            text: "▾"
            enabled: true                          // 下拉始终可展开查看禁用项（§2.2.1）
            Layout.preferredWidth: 32
            Layout.fillHeight: true
            onClicked: openMenu()
        }
    }

    PowerMenu {
        id: powerMenu
        objectName: root.menuObjectName
        menuObjectName: root.menuObjectName
        actions: root.actions === undefined ? undefined : root.actions
        vmName: root.vmName
        onActionTriggered: function(actionId) { root.actionTriggered(actionId) }
        onConfirmRequested: function(actionId, message) { root.confirmRequested(actionId, message) }
    }
    function openMenu() { powerMenu.openAt(root, 0, root.height); }
    function closeMenu() { powerMenu.close(); }
}
