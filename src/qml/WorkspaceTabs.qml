// 多标签工作区（【方案】§4.1/§7.3-4）：常驻主页 + 每 VM 一标签 + 工具标签(单例)。
// 硬规则：主页常驻不可关；同 VM 打开幂等；关闭 VM 标签不改电源；工具标签各至多一个（由 Shell 保证）。
// 标签文案按 kind/toolId 本地化（C++ 不写死文案，保证中英即时切换）。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "components"
import "pages"

Item {
    id: root
    objectName: "workspaceTabs"
    property var tabs: (Shell && Shell.tabs) ? Shell.tabs : fallbackTabs
    property string current: Shell ? Shell.currentTab : "home"
    // 全屏控制台时隐藏标签栏（菜单栏/工具栏由 AppShell 同步隐藏；Esc 恢复）。
    property bool tabBarVisible: true

    readonly property var fallbackTabs: [
        { tabId: "home", kind: "home", closable: false }
    ]

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 标签条
        Rectangle {
            objectName: "tabBar"
            visible: root.tabBarVisible
            Layout.fillWidth: true
            Layout.preferredHeight: 36
            color: Tokens.surface2
            Row {
                anchors.fill: parent
                anchors.leftMargin: 6
                Repeater {
                    model: root.tabs
                    delegate: Item {
                        id: tabItem
                        objectName: "tab_" + (modelData.tabId || "")
                        width: 140; height: 36
                        property bool selected: root.current === (modelData.tabId || "")
                        Rectangle {
                            anchors.fill: parent
                            color: tabItem.selected ? Tokens.surface : "transparent"
                        }
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8; anchors.rightMargin: 28
                            spacing: Tokens.spacing(1)
                            Rectangle {
                                visible: modelData.kind === "vm"
                                width: 7; height: 7; radius: 4
                                color: root.stateColor(modelData.stateKey || "unknown")
                            }
                            Text {
                                objectName: "tabLabel"
                                text: root.tabText(modelData)
                                color: tabItem.selected ? Tokens.textPrimary : Tokens.textSecondary
                                font.pixelSize: 13
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                        }
                        // 关闭按钮作为直接子项并置于 z:2，位于点击区之上；其余区域点击切标签。
                        D.Button {
                            objectName: "tabClose"
                            z: 2
                            visible: modelData.closable === true
                            anchors.right: parent.right
                            anchors.rightMargin: 4
                            anchors.verticalCenter: parent.verticalCenter
                            width: 20; height: 24
                            text: "×"; flat: true
                            onClicked: if (Shell) Shell.closeTab(modelData.tabId)
                        }
                        MouseArea {
                            objectName: "tabMouse_" + (modelData.tabId || "")
                            anchors.fill: parent
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: function(mouse) {
                                if (mouse.button === Qt.RightButton)
                                    root.openTabMenu(modelData, tabItem, mouse.x, mouse.y)
                                else if (Shell)
                                    Shell.activateTab(modelData.tabId)
                            }
                        }
                    }
                }
            }
        }

        // 页面容器：按 currentTab 的 kind 路由到主页 / VM 标签 / 工具占位页
        Item {
            objectName: "workspaceContent"
            Layout.fillWidth: true
            Layout.fillHeight: true

            Loader {
                anchors.fill: parent
                active: root.currentKind() === "home"
                sourceComponent: homePageComp
            }
            Loader {
                anchors.fill: parent
                active: root.currentKind() === "vm"
                sourceComponent: vmPageComp
            }
            Loader {
                anchors.fill: parent
                active: root.currentKind() === "tool"
                sourceComponent: root.toolComponent(root.currentToolId())
            }
        }
    }

    Component {
        id: homePageComp
        HomeView { }
    }
    Component {
        id: vmPageComp
        VmTabView {
            domain: root.currentDomain()
        }
    }
    Component {
        id: envPageComp
        EnvManagerView { }
    }
    Component {
        id: isoPageComp
        IsoLibraryView { }
    }
    Component {
        id: storagePageComp
        StorageView { }
    }
    Component {
        id: toolPageComp
        Item {
            objectName: "toolPlaceholder"
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Tokens.spacing(4)
                PageHeader {
                    Layout.fillWidth: true
                    title: root.toolLabel(root.currentToolId())
                    subtitle: ""
                }
                EmptyState {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    message: qsTr("该工具页将在后续阶段接入")
                }
            }
        }
    }

    onCurrentChanged: {
        if (typeof ConsoleCtl !== "undefined" && ConsoleCtl)
            ConsoleCtl.setActiveDomain(root.currentKind() === "vm" ? root.currentDomain() : "");
    }

    // ---- 标签右键菜单（【分配】§2.1/§3.12）：关闭标签 / 关闭其他标签 / 关闭全部标签 / 在库中定位 ----
    Popup {
        id: tabMenu
        objectName: "tabContextMenu"
        width: 180
        padding: Tokens.spacing(1)
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        property string targetTabId: ""
        property string targetKind: ""
        property bool targetClosable: false

        Column {
            anchors.fill: parent
            Item {
                objectName: "tabMenuClose"
                width: parent.width; height: 32
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left; anchors.leftMargin: Tokens.spacing(2)
                    text: qsTr("关闭标签")
                    color: tabMenu.targetClosable ? Tokens.textPrimary : Tokens.textTertiary
                    font.pixelSize: 13
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: tabMenu.targetClosable
                    onClicked: { tabMenu.close(); root.triggerTabAction(tabMenu.targetTabId, "close"); }
                }
            }
            Item {
                objectName: "tabMenuCloseOthers"
                width: parent.width; height: 32
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left; anchors.leftMargin: Tokens.spacing(2)
                    text: qsTr("关闭其他标签"); color: Tokens.textPrimary; font.pixelSize: 13
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: { tabMenu.close(); root.triggerTabAction(tabMenu.targetTabId, "closeOthers"); }
                }
            }
            Item {
                objectName: "tabMenuCloseAll"
                width: parent.width; height: 32
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left; anchors.leftMargin: Tokens.spacing(2)
                    text: qsTr("关闭全部标签"); color: Tokens.textPrimary; font.pixelSize: 13
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: { tabMenu.close(); root.triggerTabAction(tabMenu.targetTabId, "closeAll"); }
                }
            }
            Item {
                objectName: "tabMenuLocate"
                visible: tabMenu.targetKind === "vm"
                width: parent.width; height: 32
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left; anchors.leftMargin: Tokens.spacing(2)
                    text: qsTr("在库中定位"); color: Tokens.textPrimary; font.pixelSize: 13
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: { tabMenu.close(); root.triggerTabAction(tabMenu.targetTabId, "locate"); }
                }
            }
        }
    }
    function openTabMenu(tab, item, x, y) {
        tabMenu.targetTabId = tab.tabId || "";
        tabMenu.targetKind = tab.kind || "";
        tabMenu.targetClosable = tab.closable === true;
        var p = item.mapToItem(root, x, y);
        tabMenu.x = Math.max(0, Math.min(p.x, Math.max(0, root.width - tabMenu.width)));
        tabMenu.y = p.y;
        tabMenu.open();
    }
    function triggerTabAction(tabId, actionId) {
        if (typeof Shell === "undefined" || !Shell)
            return;
        var tabs = Shell.tabs || [];
        if (actionId === "close") {
            if (tabId !== "home")
                Shell.closeTab(tabId);
            return;
        }
        if (actionId === "closeOthers" || actionId === "closeAll") {
            // 收集后逐个关闭（主页常驻不可关）。
            var ids = [];
            for (var i = 0; i < tabs.length; ++i) {
                var id = tabs[i].tabId || "";
                if (id === "home" || tabs[i].closable !== true)
                    continue;
                if (actionId === "closeOthers" && id === tabId)
                    continue;
                ids.push(id);
            }
            for (var j = 0; j < ids.length; ++j)
                Shell.closeTab(ids[j]);
            return;
        }
        if (actionId === "locate") {
            var domain = "";
            for (var k = 0; k < tabs.length; ++k) {
                if ((tabs[k].tabId || "") === tabId && tabs[k].kind === "vm")
                    domain = tabs[k].domain || "";
            }
            if (domain === "")
                return;
            Shell.libraryVisible = true;
            Shell.selectDomain(domain);
        }
    }

    function currentTabObject() {
        for (var i = 0; i < root.tabs.length; ++i) {
            if ((root.tabs[i].tabId || "") === root.current)
                return root.tabs[i];
        }
        return root.tabs.length > 0 ? root.tabs[0] : ({ kind: "home" });
    }
    function currentKind() { return root.currentTabObject().kind || "home"; }
    function currentDomain() { return root.currentTabObject().domain || ""; }
    function currentToolId() { return root.currentTabObject().toolId || ""; }

    function tabText(tab) {
        if (tab.kind === "home")
            return qsTr("主页");
        if (tab.kind === "vm")
            return tab.domain || "";
        if (tab.kind === "tool")
            return root.toolLabel(tab.toolId || "");
        return tab.label || "";
    }
    function toolComponent(id) {
        if (id === "env")
            return envPageComp
        if (id === "iso")
            return isoPageComp
        if (id === "storage")
            return storagePageComp
        return toolPageComp
    }
    function toolLabel(id) {
        if (id === "env")     return qsTr("环境管家");
        if (id === "iso")     return qsTr("ISO 库");
        if (id === "storage") return qsTr("存储池");
        return id || "";
    }
    function stateColor(key) {
        switch (key) {
        case "running": return Tokens.success;
        case "paused":  return Tokens.warning;
        case "saved":   return Tokens.info;
        case "crashed": return Tokens.danger;
        default:        return Tokens.surface3;
        }
    }
}
