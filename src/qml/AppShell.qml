// 应用根外壳（【方案】§4.1）：D.ApplicationWindow + D.TitleBar + 菜单 + 工具栏 + 库 + 工作区 + 状态栏
// + 全局 ConfirmDialog / Toast / 启动遮罩。所有联动经 Shell（ShellState）单一规则，避免门控分叉（§10）。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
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
    }

    ColumnLayout {
        anchors.top: titleBar.bottom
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
                Layout.preferredWidth: (Shell && Shell.libraryVisible) ? 280 : 0
                onContextMenuRequested: function(node) { if (Shell) Shell.requestLibraryContextMenu(node); }
                onConfirmRequested: function(actionId, msg) { app.showConfirm(msg, actionId) }
            }
            Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Tokens.surface3 }
            WorkspaceTabs {
                id: workspace
                Layout.fillWidth: true
                Layout.fillHeight: true
                tabBarVisible: !app.consoleFullscreen
            }
        }

        StatusBar { id: statusBar; Layout.fillWidth: true }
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

    // 首选项模态（首选项 › 常规 › 语言：即时切换；File/编辑菜单均触发 Shell.preferencesRequested）。
    PreferencesDialog { id: prefsDialog; objectName: "preferencesDialogHost" }
    // P3：虚拟机设置模态（硬件/选项两页签）与快照管理器模态。
    ConfigDialog { id: configDialog; objectName: "configDialogHost" }
    SnapshotManager { id: snapshotDialog; objectName: "snapshotManagerHost" }
    // P5：新建虚拟机向导模态（6 步，校验/创建由 WizardCtl 负责）。
    CreateWizard { id: createWizard; objectName: "createWizardHost" }
    // 导入虚拟机模态（文件菜单 / 主页快捷卡 / 空态按钮的“导入虚拟机”入口）。
    ImportDialog { id: importDialog; objectName: "importDialogHost" }
    // 关于对话框（帮助 › 关于）。
    AboutDialog { id: aboutDialog; objectName: "aboutDialogHost" }
    // 库右键扩展动作对话框（重命名/备注/克隆/备份导出/删除）与日志对话框。
    VmActionDialog { id: vmActionDialog; objectName: "vmActionDialogHost" }
    VmLogDialog { id: vmLogDialog; objectName: "vmLogDialogHost" }
    // 主工具栏“更换 ISO”复用公共 ISO 选择弹层（与库/控制台同源门控）。
    MediaPickerPopup {
        id: mainMediaPicker
        objectName: "mainMediaPicker"
        namePrefix: "main"
        anchors.fill: parent
    }
    Connections {
        target: Shell
        function onPreferencesRequested() { prefsDialog.open(); }
        function onConfigRequested() { configDialog.openFor(Shell.selectedDomain); }
        function onSnapshotRequested() { snapshotDialog.openFor(Shell.selectedDomain); }
        function onSnapshotCreateRequested() { snapshotDialog.openCreate(Shell.selectedDomain); }
        function onWizardRequested() { createWizard.openFor(); }
        function onImportRequested() { importDialog.openFor(); }
        function onMediaPickerRequested() { app.openMainMediaPicker(); }
        function onAboutRequested() { aboutDialog.open(); }
        function onViewRequested(what) { app.handleViewRequest(what); }
        function onVmActionRequested(action, domain) {
            if (action === "log")
                vmLogDialog.openFor(domain);
            else
                vmActionDialog.openFor(action, domain);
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
        }
    }

    OperationToast { id: toast; objectName: "globalToast" }
    StartupOverlay { id: startup; objectName: "startupOverlay"; anchors.fill: parent; z: 100 }

    Component.onCompleted: {
        // 3s 兜底淡出启动遮罩（真实就绪信号由 C++ 调用 startup.hide()）。
        startupTimer.start();
    }
    Timer { id: startupTimer; interval: 3000; onTriggered: startup.hide() }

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
        closeVmConfirm.message = qsTr("以下虚拟机仍在运行：%1。关闭窗口不会关闭虚拟机，确定退出吗？").arg(running.join("、"));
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
        mainMediaPicker.openFor("");
        var wanted = Shell.selectedDomain || "";
        if (wanted === "")
            return;
        var targets = mainMediaPicker.targets;
        for (var i = 0; i < targets.length; ++i) {
            if (targets[i].name === wanted && targets[i].canChangeMedia === true) {
                mainMediaPicker.selectedTarget = wanted;
                break;
            }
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
        case "fitWindow": if (Shell) Shell.viewRequested("fit"); break;
        case "fullscreen": if (Shell) Shell.viewRequested("fullscreen"); break;
        case "quit": app.requestQuit(); break;
        case "openExternal":
            if (typeof ConsoleCtl !== "undefined" && ConsoleCtl && Shell
                && Shell.selectedDomain !== "") {
                var problem = ConsoleCtl.openExternal(Shell.selectedDomain);
                if (problem !== "" && toast && toast.show)
                    toast.show(problem, "danger");
            }
            break;
        case "helpDocs":
            Qt.openUrlExternally("https://github.com/kvmassistant/kvm-assistant");
            break;
        default: break;
        }
    }
}
