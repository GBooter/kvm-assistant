// 菜单栏：恰 5 个顶级菜单（文件/编辑/查看/虚拟机/帮助），无「标签页」菜单（【方案】§4.1/§7.3-1）
// 二级子菜单：查看›显示/隐藏库、虚拟机›关闭电源▸（复用 PowerMenu，与工具栏/控制台/库右键同源）、
// 虚拟机›快照▸（拍摄快照…/快照管理器…）。
// 动作走 Shell（ShellState）统一门控；危险项确认汇入 AppShell 全局 ConfirmDialog。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "dtk" as D
import "components"

Item {
    id: root
    objectName: "menuBar"
    height: 30
    signal actionRequested(string actionId)
    signal confirmRequested(string actionId, string message)
    property string activeKey: ""

    function withShortcut(label, keys) {
        return keys && keys !== "" ? (label + "    " + keys) : label;
    }

    // 顶级菜单模型（【分配】§2.1）；objectName 前缀固定，便于 §7.3-1 断言「恰 5 个且无标签页」。
    property var menus: {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        var _paused = (typeof Shell !== "undefined" && Shell)
                      && Shell.activeVmPowerState === "paused";
        return [
        { key: "file",   label: qsTr("文件"),   items: [
            { id: "newVm",     label: withShortcut(qsTr("新建虚拟机…"), "Ctrl+N") },
            { id: "import",    label: withShortcut(qsTr("导入虚拟机…"), "Ctrl+O") },
            { id: "newFolder", label: qsTr("新建文件夹…") },
            { id: "importIso", label: qsTr("导入 ISO…") },
            { sep: true },
            { id: "quit",      label: withShortcut(qsTr("退出"), "Ctrl+Q") } ] },
        { key: "edit",   label: qsTr("编辑"),   items: [
            { id: "preferences", label: qsTr("首选项…") },
            { id: "networkEditor", label: qsTr("网络编辑器…") },
            { sep: true },
            { id: "settings",    label: withShortcut(qsTr("虚拟机设置…"), "Ctrl+G"), needsVm: true },
            { id: "rename",      label: qsTr("重命名…"), needsVm: true },
            { id: "note",        label: qsTr("备注…"), needsVm: true } ] },
        { key: "view",   label: qsTr("查看"),   items: [
            { id: "toggleLibrary", label: qsTr("显示/隐藏库") },
            { sep: true },
            { id: "viewHome",    label: qsTr("主页") },
            { id: "viewEnv",     label: qsTr("环境管家") },
            { id: "viewIso",     label: qsTr("ISO 镜像库") },
            { id: "viewStorage", label: qsTr("存储池") },
            { id: "viewSerial",  label: qsTr("串口控制台") },
            { sep: true },
            { id: "fitWindow",  label: qsTr("适应窗口"), vmTab: true },
            { id: "fullscreen", label: withShortcut(qsTr("全屏"), "Ctrl+Alt+Enter"), vmTab: true },
            { sep: true },
            { id: "refresh",    label: withShortcut(qsTr("刷新"), "F5") } ] },
        { key: "vm",     label: qsTr("虚拟机"), items: [
            { id: "start",        label: qsTr("启动"), power: true },
            { id: "shutdownMenu", label: qsTr("关闭电源 ▸"), sub: true },
            { id: "reboot",       label: qsTr("重启"), power: true },
            { id: "pause",        label: _paused ? qsTr("继续") : qsTr("暂停"), power: true },
            { sep: true },
            { id: "savestate",    label: qsTr("保存状态"), power: true },
            { id: "restorestate", label: qsTr("恢复状态"), power: true },
            { id: "abortstate",   label: qsTr("放弃保存状态"), power: true, danger: true },
            { sep: true },
            { id: "snapshotMenu", label: qsTr("快照 ▸"), sub: true, needsVm: true },
            { sep: true },
            { id: "media",        label: qsTr("更换 ISO…"), needsVm: true },
            { id: "sendKeyMenu",  label: qsTr("发送按键 ▸"), sub: true, needsVm: true },
            { sep: true },
            { id: "clone",        label: qsTr("克隆…"), needsVm: true },
            { id: "export",       label: qsTr("备份导出…"), needsVm: true },
            { id: "openConsole",  label: qsTr("打开控制台"), needsVm: true },
            { id: "builtinConsole", label: qsTr("内置控制台"), needsVm: true },
            { id: "openExternal", label: qsTr("外部显示"), needsVm: true },
            { sep: true },
            { id: "delete",       label: qsTr("删除…"), needsVm: true, danger: true } ] },
        { key: "help",   label: qsTr("帮助"),   items: [
            { id: "helpEnv",  label: qsTr("环境管家") },
            { id: "helpDocs", label: qsTr("使用文档") },
            { sep: true },
            { id: "about",    label: qsTr("关于 KVM 助手") } ] }
        ];
    }

    // 菜单项门控：电源项与工具栏/控制台/库右键共用 Shell.powerActions；
    // 需选中 VM 的动作（编辑/虚拟机菜单）无选中时禁用。
    function itemEnabled(item) {
        if (item.sep)
            return false;
        if (typeof Shell === "undefined" || !Shell)
            return true;
        if (item.needsVm === true)
            return Shell.selectedDomain !== "";
        if (item.vmTab === true)
            return String(Shell.currentTab || "").indexOf("vm:") === 0;
        if (item.id === "shutdownMenu") {
            var _dep = Shell.activeVmPowerState + "|" + Shell.selectedDomain;
            return Shell.selectedDomain !== "";
        }
        if (item.power === true) {
            var _dep2 = Shell.activeVmPowerState + "|" + Shell.selectedDomain;
            return Shell.powerActionEnabled(item.id);
        }
        return true;
    }

    Rectangle {
        anchors.fill: parent
        color: Tokens.chrome
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.border }
    }

    // 大字号（系统字体缩放 > 1.2）下自动收紧菜单按钮的内边距与字号，避免 5 个顶级菜单
    // 在英文长标签 + 大字号时撑破菜单栏（Row 仍为内容宽度，不改变按钮文本/objectName）。
    readonly property bool dense: Tokens.fontScale > 1.2
    Row {
        anchors.left: parent.left
        anchors.leftMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        spacing: 1
        Repeater {
            model: root.menus
            delegate: D.Button {
                id: menuBtn
                objectName: "menu_" + modelData.key
                text: modelData.label
                flat: true
                flatStrong: true
                checked: root.activeKey === modelData.key
                showAccent: false
                font.pixelSize: root.dense ? Tokens.fontSmall : Tokens.menuFontSize
                height: 26
                leftPadding: root.dense ? 6 : 10
                rightPadding: root.dense ? 6 : 10
                onClicked: {
                    if (actionMenu.visible) actionMenu.close();
                    root.activeKey = modelData.key;
                    menuLoader.show(menuBtn, modelData);
                }
            }
        }
    }

    // 一级菜单宿主：复用单个 D.Menu，点击顶级按钮时重建内容。
    D.Menu {
        id: actionMenu
        objectName: "menuPopup"
        onClosed: { if (!visible) root.activeKey = "" }
        Repeater {
            model: actionMenu._items || []
            delegate: D.MenuItem {
                objectName: "menuItem_" + (modelData.id || "sep")
                text: modelData.sub ? modelData.label : (modelData.label || "")
                separator: modelData.sep === true
                enabled: modelData.sep === true ? false : root.itemEnabled(modelData)
                onTriggered: {
                    actionMenu.close();
                    root.activeKey = "";
                    root.dispatch(modelData.id);
                }
            }
        }
        property var _items: []
    }

    // 虚拟机›关闭电源▸ 子菜单：复用 PowerMenu（9 项动作 + 危险项确认）。
    PowerMenu {
        id: powerMenu
        menuObjectName: "menuPowerMenu"
        vmName: (typeof Shell !== "undefined" && Shell) ? Shell.selectedDomain : ""
        actions: (typeof Shell !== "undefined" && Shell) ? Shell.powerActions : undefined
        onActionTriggered: function(actionId) {
            if (typeof Shell !== "undefined" && Shell)
                Shell.invokePowerAction(actionId, Shell.selectedDomain);
        }
        onConfirmRequested: function(actionId, message) {
            root.confirmRequested(actionId, message);
        }
    }

    // 虚拟机›快照▸ 二级子菜单：拍摄快照… / 快照管理器…
    D.Menu {
        id: snapshotSubMenu
        objectName: "snapshotSubMenu"
        D.MenuItem {
            objectName: "snapshotSubCreate"
            text: qsTr("拍摄快照…")
            onTriggered: root.dispatch("snapshotCreate")
        }
        D.MenuItem {
            objectName: "snapshotSubManager"
            text: qsTr("快照管理器…")
            onTriggered: root.dispatch("snapshotManager")
        }
    }

    // 虚拟机›发送按键▸：复用统一 SendKeyMenu，与工具栏/控制台浮层同一入口。
    SendKeyMenu {
        id: sendKeyPopup
        objectName: "menuSendKeyPopup"
        onKeyRequested: function(combo) { root.actionRequested("sendKey:" + combo) }
    }

    QtObject {
        id: menuLoader
        property var lastBtn: null
        function show(btn, menuDef) {
            lastBtn = btn;
            actionMenu._items = menuDef.items;
            actionMenu.popup(btn, 0, btn.height);
        }
    }

    function requiresVm(id) {
        return ["sendKeyMenu", "builtinConsole", "settings", "rename", "note", "media", "clone", "export",
                "openConsole", "openExternal", "delete"].indexOf(id) >= 0;
    }

    // 动作分发：库显隐/电源/设置/VM 动作等交 Shell 或 AppShell，其余透传。
    function dispatch(id) {
        if (id === "sep" || id === "")
            return;
        if (requiresVm(id) && (typeof Shell === "undefined" || !Shell || Shell.selectedDomain === ""))
            return;
        if (id === "toggleLibrary") { if (Shell) Shell.toggleLibrary(); return; }
        if (id === "preferences")   { if (Shell) Shell.preferencesRequested(); return; }
        if (id === "networkEditor") { if (Shell) Shell.requestNetworkEditor(); return; }
        if (id === "settings")      { if (Shell) Shell.configRequested(); return; }
        if (id === "rename" || id === "note" || id === "clone"
            || id === "export" || id === "delete") {
            if (Shell) Shell.requestVmAction(id, Shell.selectedDomain);
            return;
        }
        if (id === "snapshotMenu") {
            if (Shell) {
                actionMenu.close();
                if (menuLoader.lastBtn)
                    snapshotSubMenu.popup(menuLoader.lastBtn, 0, menuLoader.lastBtn.height);
            }
            return;
        }
        if (id === "snapshotCreate")  { if (Shell) Shell.snapshotCreateRequested(); return; }
        if (id === "snapshotManager") { if (Shell) Shell.snapshotRequested(); return; }
        if (id === "newVm")         { if (Shell) Shell.wizardRequested(); return; }
        if (id === "import")        { if (Shell) Shell.importRequested(); return; }
        if (id === "newFolder")     { if (Shell) Shell.requestVmAction("newFolder", ""); return; }
        if (id === "importIso") {
            if (Shell) {
                Shell.openToolTab("iso");
                Shell.requestIsoImport();
            }
            return;
        }
        if (id === "quit")          { root.actionRequested("quit"); return; }
        if (id === "viewHome")      { if (Shell) Shell.activateTab("home"); return; }
        if (id === "viewEnv" || id === "helpEnv") { if (Shell) Shell.openToolTab("env"); return; }
        if (id === "viewIso")       { if (Shell) Shell.openToolTab("iso"); return; }
        if (id === "viewStorage")   { if (Shell) Shell.openToolTab("storage"); return; }
        if (id === "viewSerial")    { if (Shell) Shell.openToolTab("serial"); return; }
        if (id === "helpDocs")      { root.actionRequested("helpDocs"); return; }
        if (id === "refresh") {
            if (typeof Vm !== "undefined" && Vm) Vm.refresh();
            if (typeof IsoCtl !== "undefined" && IsoCtl) IsoCtl.refresh();
            if (typeof StorageCtl !== "undefined" && StorageCtl) StorageCtl.refresh();
            return;
        }
        if (id === "start" || id === "reboot" || id === "savestate"
            || id === "restorestate") {
            if (Shell) Shell.invokePowerAction(id, Shell.selectedDomain);
            return;
        }
        if (id === "abortstate") {
            if (!Shell || Shell.selectedDomain === "")
                return;
            var mustConfirm = !(typeof Settings !== "undefined" && Settings
                                && Settings.confirmForceOff === false);
            if (mustConfirm)
                root.confirmRequested("abortstate",
                    qsTr("将丢弃 %1 已保存的状态且不可恢复。确定放弃保存状态吗？").arg(Shell.selectedDomain));
            else
                Shell.invokePowerAction("abortstate", Shell.selectedDomain);
            return;
        }
        if (id === "pause") {
            if (Shell) {
                var action = Shell.activeVmPowerState === "paused" ? "resume" : "pause";
                Shell.invokePowerAction(action, Shell.selectedDomain);
            }
            return;
        }
        if (id === "shutdownMenu") {
            if (Shell) {
                actionMenu.close();
                powerMenu.vmName = Shell.selectedDomain;
                var pos = menuLoader.lastBtn
                          ? menuLoader.lastBtn.mapToItem(root, 0, menuLoader.lastBtn.height)
                          : Qt.point(0, root.height);
                powerMenu.openAt(root, pos.x, pos.y + 2);
            }
            return;
        }
        if (id === "media")        { if (Shell) Shell.mediaPickerRequested(); return; }
        if (id === "sendKeyMenu") {
            if (Shell) {
                actionMenu.close();
                sendKeyPopup.popupAt(menuLoader.lastBtn || root, 0, 0);
            }
            return;
        }
        if (id === "cad")          { root.actionRequested("ctrlAltdel"); return; }
        if (id === "openConsole")  { if (Shell) Shell.openVmTab(Shell.selectedDomain); return; }
        if (id === "builtinConsole") { root.actionRequested("builtinConsole"); return; }
        if (id === "openExternal") { root.actionRequested("openExternal"); return; }
        root.actionRequested(id);
    }
}
