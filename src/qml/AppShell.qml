// 应用根外壳（【方案】§4.1）：D.ApplicationWindow + D.TitleBar + 菜单 + 工具栏 + 库 + 工作区 + 状态栏
// + 全局 ConfirmDialog / Toast / 启动遮罩。所有联动经 Shell（ShellState）单一规则，避免门控分叉（§10）。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "dtk" as D
import "components"
import "dialogs"

D.ApplicationWindow {
    id: app
    objectName: "appShell"
    visible: true
    width: 1180
    height: 760
    minimumWidth: 900
    minimumHeight: 560
    title: qsTr("KVM 助手")

    D.TitleBar {
        id: titleBar
        objectName: "appTitleBar"
        title: app.title
        visible: !app.consoleFullscreen
        // 阶段 1：标题栏菜单按钮的 首选项/关于/退出 统一走项目动作门控，
        // 不触发 DTK 默认 QuitAction（绕过运行中 VM 退出确认）与 ThemeMenu。
        onMenuActionRequested: function(actionId) { app.handleAction(actionId) }
    }

    ColumnLayout {
        anchors.top: app.consoleFullscreen ? app.contentItem.top : titleBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        spacing: 0

        MenuBar {
            id: menuBar
            Layout.fillWidth: true
            visible: !app.consoleFullscreen
            onActionRequested: function(actionId) { handleAction(actionId) }
            onConfirmRequested: function(actionId, msg) { app.showConfirm(msg, actionId) }
        }
        MainToolBar {
            id: toolBar
            Layout.fillWidth: true
            visible: !app.consoleFullscreen
            onActionRequested: function(actionId) { handleAction(actionId) }
            onDangerActionRequested: function(actionId, msg) { app.showConfirm(msg, actionId) }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            LibraryPanel {
                id: library
                Layout.fillHeight: true
                Layout.preferredWidth: (Shell && Shell.libraryVisible) ? Shell.libraryWidth : 0
                onContextMenuRequested: function(node) { if (Shell) Shell.requestLibraryContextMenu(node); }
                onConfirmRequested: function(actionId, msg) { app.showConfirm(msg, actionId) }
            }
            // 库宽度拖拽分割条（左右拖动调整库宽，右侧工作区随 RowLayout 自适应）。
            Rectangle {
                id: librarySplitter
                objectName: "librarySplitter"
                visible: Shell ? Shell.libraryVisible : true
                Layout.fillHeight: true
                Layout.preferredWidth: visible ? 5 : 0
                color: "transparent"
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 1
                    height: parent.height
                    color: splitterMouse.pressed || splitterMouse.containsMouse ? Tokens.brand : "transparent"
                }
                MouseArea {
                    id: splitterMouse
                    objectName: "librarySplitterMouse"
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.SplitHCursor
                    property real pressSceneX: 0
                    property real pressWidth: 0
                    onPressed: function(mouse) {
                        pressSceneX = mapToItem(null, mouse.x, mouse.y).x
                        pressWidth = (Shell && Shell.libraryWidth) ? Shell.libraryWidth : 252
                    }
                    onPositionChanged: function(mouse) {
                        if (!pressed || !Shell)
                            return
                        var curX = mapToItem(null, mouse.x, mouse.y).x
                        var maxWidth = Math.min(480, app.width - 360)
                        Shell.libraryWidth = Math.max(200, Math.min(maxWidth, pressWidth + (curX - pressSceneX)))
                    }
                    onDoubleClicked: if (Shell) Shell.libraryWidth = 252
                }
            }
            WorkspaceTabs {
                id: workspace
                Layout.fillWidth: true
                Layout.fillHeight: true
                tabBarVisible: !app.consoleFullscreen
            }
        }

        StatusBar { id: statusBar; Layout.fillWidth: true; visible: !app.consoleFullscreen }
    }

    // 全局危险确认宿主：任一电源入口（工具栏/菜单/右键/控制台）的 confirmRequested 都汇入此处。
    ConfirmDialog {
        id: globalConfirm
        objectName: "globalConfirmDialog"
        onAccepted: function() {
            if (pendingActionId && Shell) Shell.invokePowerAction(pendingActionId, Shell.selectedDomain);
            pendingActionId = "";
        }
        property string pendingActionId: ""
    }
    function showConfirm(message, actionId) {
        globalConfirm.message = message;
        globalConfirm.pendingActionId = actionId;
        globalConfirm.open();
    }

    // 模态对话框按需加载：首屏只构建主界面，显著减少启动期 QML 编译/对象构建量。
    // 加载完成后仍以原 objectName 暴露，保持 QML 测试与外部查找契约不变。
    function loadDialog(loader) {
        if (!loader.item)
            loader.active = true;
        return loader.item;
    }

    Loader {
        id: prefsLoader
        active: false
        source: "dialogs/PreferencesDialog.qml"
        onLoaded: { item.objectName = "preferencesDialogHost"; item.transientParent = app; }
    }
    Loader {
        id: networkEditorLoader
        active: false
        source: "dialogs/NetworkEditorDialog.qml"
        onLoaded: { item.objectName = "networkEditorDialogHost"; item.transientParent = app; }
    }
    Loader {
        id: configLoader
        active: false
        source: "dialogs/ConfigDialog.qml"
        onLoaded: { item.objectName = "configDialogHost"; item.transientParent = app; }
    }
    Loader {
        id: snapshotLoader
        active: false
        source: "dialogs/SnapshotManager.qml"
        onLoaded: { item.objectName = "snapshotManagerHost"; item.transientParent = app; }
    }
    Loader {
        id: wizardLoader
        active: false
        source: "dialogs/CreateWizard.qml"
        onLoaded: { item.objectName = "createWizardHost"; item.transientParent = app; }
    }
    Loader {
        id: importLoader
        active: false
        source: "dialogs/ImportDialog.qml"
        onLoaded: { item.objectName = "importDialogHost"; item.transientParent = app; }
    }
    Loader {
        id: aboutLoader
        active: false
        source: "dialogs/AboutDialog.qml"
        onLoaded: { item.objectName = "aboutDialogHost"; item.transientParent = app; }
    }
    Loader {
        id: vmActionLoader
        active: false
        source: "dialogs/VmActionDialog.qml"
        onLoaded: { item.objectName = "vmActionDialogHost"; item.transientParent = app; }
    }
    Loader {
        id: vmLogLoader
        active: false
        source: "dialogs/VmLogDialog.qml"
        onLoaded: { item.objectName = "vmLogDialogHost"; item.transientParent = app; }
    }
    Loader {
        id: mediaPickerLoader
        anchors.fill: parent
        z: 70
        active: false
        source: "components/MediaPickerPopup.qml"
        onLoaded: {
            item.objectName = "mainMediaPicker";
            item.namePrefix = "main";
            item.anchors.fill = mediaPickerLoader;
        }
    }
    Connections {
        target: Shell
        function onPreferencesRequested() {
            var section = (Shell && Shell.preferencesSection) ? Shell.preferencesSection : "general";
            if (Shell)
                Shell.preferencesSection = "";
            var d = loadDialog(prefsLoader);
            if (d) d.open(section);
        }
        function onNetworkEditorRequested() {
            var d = loadDialog(networkEditorLoader);
            if (d) d.open();
        }
        function onConfigRequested() {
            var d = loadDialog(configLoader);
            if (d) d.openFor(Shell.selectedDomain);
        }
        function onConfigToolsRequested() {
            var d = loadDialog(configLoader);
            if (d) d.openTools(Shell ? Shell.selectedDomain : "");
        }
        function onSnapshotRequested() {
            var d = loadDialog(snapshotLoader);
            if (d) d.openFor(Shell.selectedDomain);
        }
        function onSnapshotCreateRequested() {
            var d = loadDialog(snapshotLoader);
            if (d) d.openCreate(Shell.selectedDomain);
        }
        function onWizardRequested() {
            var d = loadDialog(wizardLoader);
            if (d) d.openFor();
        }
        function onWizardForFolderRequested(folder) {
            var d = loadDialog(wizardLoader);
            if (d) d.openFor(folder);
        }
        function onImportRequested() {
            var d = loadDialog(importLoader);
            if (d) d.openFor();
        }
        function onMediaPickerRequested() { app.openMainMediaPicker(); }
        function onAboutRequested() {
            var d = loadDialog(aboutLoader);
            if (d) d.open();
        }
        function onViewRequested(what) { app.handleViewRequest(what); }
        function onVmActionRequested(action, domain) {
            if (action === "log") {
                var log = loadDialog(vmLogLoader);
                if (log) log.openFor(domain);
            } else {
                var actionDlg = loadDialog(vmActionLoader);
                if (actionDlg) actionDlg.openFor(action, domain);
            }
        }
        function onEnvInstallRequested() {
            if (typeof EnvCtl !== "undefined" && EnvCtl) {
                EnvCtl.refresh();
                EnvCtl.install();
            }
        }
        function onToolTabRequested(toolId) {
            if (toolId === "env" && typeof EnvCtl !== "undefined" && EnvCtl)
                EnvCtl.refresh();
            if (toolId === "iso" && typeof IsoCtl !== "undefined" && IsoCtl)
                IsoCtl.refresh();
            if (toolId === "storage" && typeof StorageCtl !== "undefined" && StorageCtl)
                StorageCtl.refresh();
            if (toolId === "serial" && typeof SerialCtl !== "undefined" && SerialCtl)
                SerialCtl.refreshDomains();
        }
    }

    // 全屏时工具栏隐藏，保留一个可点击的退出入口（Esc / Ctrl+Alt+Enter 同样可退出）。
    Rectangle {
        objectName: "consoleFullscreenExit"
        visible: app.consoleFullscreen
        z: 400
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 12
        anchors.rightMargin: 12
        height: 30
        width: fsRow.implicitWidth + 22
        radius: Tokens.radiusMd
        color: Tokens.glass
        border.color: Tokens.glassBorder
        border.width: 1
        Row {
            id: fsRow
            anchors.centerIn: parent
            spacing: 5
            Icon { anchors.verticalCenter: parent.verticalCenter; name: "fullscreen"; size: Tokens.iconMd; color: Tokens.overImage }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("退出全屏 (Esc)")
                color: Tokens.overImage
                font.pixelSize: Tokens.fontSmall
            }
        }
        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: app.toggleConsoleFullscreen()
        }
    }

    OperationToast { id: toast; objectName: "globalToast" }
    StartupOverlay { id: startup; objectName: "startupOverlay"; anchors.fill: parent; z: 100 }

    Component.onCompleted: {
        // 首帧构建完成即收起启动遮罩，不再用固定 3s 等待；遮罩仅覆盖极短的 QML 构建期。
        Qt.callLater(startup.hide);
    }

    // 控制台全屏状态：Shell.viewRequested("fullscreen") 与 Esc 共用切换；
    // 全屏时隐藏菜单栏/工具栏/标签栏（分配 §2.4），Esc 恢复。
    property bool consoleFullscreen: false
    // 关闭主窗口 / 退出确认（分配 §2.4：仍有运行中虚拟机时提示，不静默强杀）。
    property bool allowClose: false
    ConfirmDialog {
        id: closeVmConfirm
        objectName: "closeVmConfirmDialog"
        titleText: qsTr("退出 KVM 助手")
        confirmText: qsTr("退出")
        danger: false
        onAccepted: { app.allowClose = true; Qt.exit(0); }
    }
    onClosing: function(close) {
        if (app.allowClose)
            return;
        var running = (typeof Vm !== "undefined" && Vm) ? Vm.runningVmNames() : [];
        if (running.length === 0)
            return;
        close.accepted = false;
        closeVmConfirm.message = qsTr("以下虚拟机仍在运行：%1。退出应用不会关闭虚拟机，确定退出吗？").arg(running.join("、"));
        closeVmConfirm.open();
    }
    function requestQuit() {
        var running = (typeof Vm !== "undefined" && Vm) ? Vm.runningVmNames() : [];
        if (running.length === 0) {
            Qt.exit(0);
            return;
        }
        closeVmConfirm.message = qsTr("以下虚拟机仍在运行：%1。退出应用不会关闭虚拟机，确定退出吗？").arg(running.join("、"));
        closeVmConfirm.open();
    }
    Shortcut {
        sequence: "Esc"
        enabled: app.consoleFullscreen
        onActivated: app.toggleConsoleFullscreen()
    }
    // 全局快捷键（【分配】§3.12；不依赖已移除的「标签页」菜单）。
    Shortcut { objectName: "shortcutNewVm"; sequence: "Ctrl+N"; onActivated: if (Shell) Shell.wizardRequested() }
    Shortcut { objectName: "shortcutImport"; sequence: "Ctrl+O"; onActivated: if (Shell) Shell.importRequested() }
    Shortcut {
        objectName: "shortcutConfig"
        sequence: "Ctrl+G"
        onActivated: if (Shell && Shell.selectedDomain !== "") Shell.configRequested()
    }
    Shortcut { objectName: "shortcutFullscreen"; sequence: "Ctrl+Alt+Return"; onActivated: app.toggleConsoleFullscreen() }
    Shortcut { objectName: "shortcutNextTab"; sequence: "Ctrl+Tab"; onActivated: app.cycleTab(1) }
    Shortcut { objectName: "shortcutPrevTab"; sequence: "Ctrl+Shift+Tab"; onActivated: app.cycleTab(-1) }
    Shortcut { objectName: "shortcutCloseTab"; sequence: "Ctrl+W"; onActivated: if (Shell) Shell.closeTab(Shell.currentTab) }
    Shortcut { objectName: "shortcutRefresh"; sequence: "F5"; onActivated: app.refreshAll() }
    Shortcut { objectName: "shortcutQuit"; sequence: "Ctrl+Q"; onActivated: app.requestQuit() }
    function cycleTab(step) {
        if (typeof Shell === "undefined" || !Shell)
            return;
        var tabs = Shell.tabs;
        if (!tabs || tabs.length < 2)
            return;
        var cur = Shell.currentTab;
        var idx = 0;
        for (var i = 0; i < tabs.length; ++i) {
            if ((tabs[i].tabId || "") === cur) {
                idx = i;
                break;
            }
        }
        var next = (idx + step + tabs.length) % tabs.length;
        Shell.activateTab(tabs[next].tabId || "home");
    }
    function refreshAll() {
        if (typeof Vm !== "undefined" && Vm) Vm.refresh();
        if (typeof IsoCtl !== "undefined" && IsoCtl) IsoCtl.refresh();
        if (typeof StorageCtl !== "undefined" && StorageCtl) StorageCtl.refresh();
        if (typeof EnvCtl !== "undefined" && EnvCtl) EnvCtl.refresh();
    }
    function toggleConsoleFullscreen() {
        if (consoleFullscreen) {
            consoleFullscreen = false;
            app.showNormal();
        } else {
            consoleFullscreen = true;
            app.showFullScreen();
        }
    }
    function handleViewRequest(what) {
        if (what === "fullscreen")
            toggleConsoleFullscreen();
        // "fit" 由 ConsoleView 监听 Shell.viewRequested 自行处理（缩放/适应窗口）。
    }
    function openMainMediaPicker() {
        if (typeof Shell === "undefined" || !Shell)
            return;
        var picker = loadDialog(mediaPickerLoader);
        if (!picker)
            return;
        picker.openFor("");
        var wanted = Shell.selectedDomain || "";
        if (wanted === "")
            return;
        var targets = picker.targets;
        for (var i = 0; i < targets.length; ++i) {
            if (targets[i].name === wanted && targets[i].canChangeMedia === true) {
                picker.selectedTarget = wanted;
                break;
            }
        }
    }

    function sendKeyCombo(domain, combo) {
        if (typeof Shell === "undefined" || !Shell || domain === "" || combo === "")
            return;
        if (typeof ConsoleCtl !== "undefined" && ConsoleCtl
            && ConsoleCtl.domain === domain && ConsoleCtl.backend === "builtin") {
            ConsoleCtl.sendKeyCombo(combo);
        } else if (typeof Vm !== "undefined" && Vm) {
            Vm.sendKey(domain, combo);
        }
    }

    function handleAction(id) {
        switch (id) {
        case "preferences": if (Shell) Shell.preferencesRequested(); break;
        case "about": if (Shell) Shell.aboutRequested(); break;
        case "ctrlAltdel":
            if (typeof ConsoleCtl !== "undefined" && ConsoleCtl
                && ConsoleCtl.backend === "builtin" && ConsoleCtl.domain === Shell.selectedDomain)
                ConsoleCtl.sendCtrlAltDel();
            else if (Shell)
                Shell.invokePowerAction("ctrlAltdel", Shell.selectedDomain);
            break;
        case "builtinConsole":
            if (Shell && Shell.selectedDomain !== "") {
                if (typeof ConsoleCtl !== "undefined" && ConsoleCtl) {
                    var builtinProblem = ConsoleCtl.switchToBuiltin(Shell.selectedDomain);
                    if (builtinProblem !== "" && toast && toast.show)
                        toast.show(builtinProblem, "danger");
                    else
                        Shell.openVmTab(Shell.selectedDomain);
                } else {
                    Shell.openVmTab(Shell.selectedDomain);
                }
            }
            break;
        case "fitWindow": if (Shell) Shell.viewRequested("fit"); break;
        case "fullscreen": if (Shell) Shell.viewRequested("fullscreen"); break;
        case "screenshot":
            if (typeof ConsoleCtl !== "undefined" && ConsoleCtl && Shell
                && Shell.selectedDomain !== "") {
                var shotProblem = ConsoleCtl.requestScreenshot("");
                if (toast && toast.show)
                    toast.show(shotProblem === "" ? ConsoleCtl.screenshotStatus : shotProblem,
                               shotProblem === "" ? "success" : "danger");
            }
            break;
        case "toggleDisplayBackend":
            if (typeof ConsoleCtl !== "undefined" && ConsoleCtl && Shell
                && Shell.selectedDomain !== "") {
                var modeProblem = ConsoleCtl.switchDisplayBackend(Shell.selectedDomain);
                if (modeProblem !== "") {
                    if (toast && toast.show)
                        toast.show(modeProblem, "danger");
                } else {
                    Shell.openVmTab(Shell.selectedDomain);
                    if (toast && toast.show && ConsoleCtl.statusMessage !== "")
                        toast.show(ConsoleCtl.statusMessage, "success");
                }
            }
            break;
        case "quit": app.requestQuit(); break;
        case "openExternal":
            if (typeof ConsoleCtl !== "undefined" && ConsoleCtl && Shell
                && Shell.selectedDomain !== "") {
                var problem = ConsoleCtl.openExternal(Shell.selectedDomain);
                if (problem !== "" && toast && toast.show)
                    toast.show(problem, "danger");
                if (problem.indexOf("virt-viewer") >= 0) {
                    var prefs = loadDialog(prefsLoader);
                    if (prefs) {
                        prefs.open("display");
                        prefs.refreshViewerInstall();
                    }
                }
            }
            break;
        case "helpDocs":
            Qt.openUrlExternally("https://github.com/GBooter/kvm-assistant");
            break;
        default:
            if (typeof id === "string" && id.indexOf("resolution:") === 0) {
                if (Shell)
                    Shell.viewRequested(id);
            } else if (typeof id === "string" && id.indexOf("sendKey:") === 0) {
                if (typeof Shell !== "undefined" && Shell)
                    app.sendKeyCombo(Shell.selectedDomain, id.substring(8));
            }
            break;
        }
    }
}
