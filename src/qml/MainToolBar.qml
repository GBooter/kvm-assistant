// 主工具栏（对齐设计稿 44px surface 条）：显示/隐藏库 | 电源控制 | 快照▾ / 更换 ISO / 发送按键▾ / 截图 / 外部显示 | 适应窗口▾ / 全屏 | 环境 chip / 设置
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "dtk" as D
import "components"

Item {
    id: root
    objectName: "mainToolBar"
    height: 44
    // 窄窗口响应：宽度不足以容纳全部「图标+文字」按钮时，次要工具按钮退化为纯图标（保留 ToolTip/无障碍名称），
    // 保证最小窗口 900px（以及英文/大字号）下工具栏不溢出。
    // 判定按「全部按钮显示文字」所需的真实宽度（TextMetrics 度量当前语言/字号，避免英文长文案在 1180 宽溢出），
    // 不用固定像素阈值；展开态与紧凑态切换不互相依赖，不会产生绑定循环。
    readonly property bool compact: width > 0 && width < fullContentWidth
    // 供度量用的隐藏文本（不可见、无布局影响）
    TextMetrics {
        id: tmLibrary
        text: qsTr("库")
        font.pixelSize: Tokens.fontLabel
    }
    TextMetrics {
        id: tmSnapshot
        text: qsTr("快照 ▾")
        font.pixelSize: Tokens.fontLabel
    }
    TextMetrics {
        id: tmIso
        text: qsTr("更换 ISO")
        font.pixelSize: Tokens.fontLabel
    }
    TextMetrics {
        id: tmCad
        text: qsTr("发送按键 ▾")
        font.pixelSize: Tokens.fontLabel
    }
    TextMetrics {
        id: tmScreenshot
        text: qsTr("截图")
        font.pixelSize: Tokens.fontLabel
    }
    TextMetrics {
        id: tmDisplayMode
        text: root.displayModeText()
        font.pixelSize: Tokens.fontLabel
    }
    TextMetrics {
        id: tmFit
        text: qsTr("适应窗口 ▾")
        font.pixelSize: Tokens.fontLabel
    }
    TextMetrics {
        id: tmFull
        text: qsTr("全屏")
        font.pixelSize: Tokens.fontLabel
    }
    TextMetrics {
        id: tmChip
        text: shellEnvReady() ? qsTr("环境就绪") : qsTr("环境缺失 %1 项").arg(shellEnvMissing())
        font.pixelSize: Tokens.fontSmall
        font.bold: true
    }
    // 展开态总宽估算：左右边距 20 + 各按钮（图标 16 + 2×间距 6 + 文本 + 左右内边距）+ 固定件
    // （电源 112 / 分隔 11 / 齿轮 30）+ 环境 chip（文本 + 圆点 6 + 间距 5 + 左右留白 20 + leftMargin 6）+ 子项间距 3。
    readonly property real fullContentWidth: {
        // 文字按钮：内容行 = 图标 16 + 2×6 间距 + 文本，再加左右内边距 12+12；最小 30
        function textBtn(tm, lpad, rpad) {
            return Math.max(30, Tokens.iconLg + 12 + tm.advanceWidth + lpad + rpad)
        }
        var library = textBtn(tmLibrary, 9, 11)
        var snapshot = textBtn(tmSnapshot, 12, 12)
        var iso = textBtn(tmIso, 12, 12)
        var cad = textBtn(tmCad, 12, 12)
        var screenshot = textBtn(tmScreenshot, 12, 12)
        var displayMode = textBtn(tmDisplayMode, 12, 12)
        var fit = textBtn(tmFit, 12, 12)
        var full = textBtn(tmFull, 12, 12)
        var chip = tmChip.advanceWidth + 6 + 5 + 20 + 6
        var spacings = 3 * 11   // RowLayout 子项数 - 1（库/电源/分隔/7 按钮/chip/齿轮 共 12 项 → 11 个间距）
        return 10 + 10 + library + 112 + 11 + snapshot + iso + cad + screenshot + displayMode
                + fit + full + chip + 30 + spacings
    }
    function displayModeText() {
        return (typeof ConsoleCtl !== "undefined" && ConsoleCtl && ConsoleCtl.backend === "external")
               ? qsTr("内置控制台") : qsTr("外部显示");
    }

    RowLayout {
        id: contentRow
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        spacing: 3

        // 显示/隐藏库：位于电源控制左侧，侧栏折叠图标 + “库”文字；选中态使用活动色浅底，与工具栏整体风格一致。
        D.Button {
            id: toolLibrary
            objectName: "toolLibrary"
            text: qsTr("库")
            iconName: (Shell && Shell.libraryVisible) ? "sidebar-hide" : "sidebar-show"
            iconSize: Tokens.iconLg
            flat: true
            checked: Shell ? Shell.libraryVisible : true
            showAccent: false
            leftPadding: 9
            rightPadding: 11
            Layout.preferredHeight: Tokens.controlHeightSm
            Layout.alignment: Qt.AlignVCenter
            onClicked: if (Shell) Shell.toggleLibrary();
            ToolTip.visible: libraryHover.hovered
            ToolTip.text: (Shell && Shell.libraryVisible) ? qsTr("隐藏库") : qsTr("显示库")
            ToolTip.delay: 300
            HoverHandler { id: libraryHover }
        }

        PowerButton {
            id: power
            objectName: "mainPowerButton"
            Layout.preferredWidth: 112
            Layout.preferredHeight: 30
            Layout.alignment: Qt.AlignVCenter
            defaultLabel: shellDefaultLabel()
            defaultIcon: shellDefaultIcon()
            defaultActionId: Shell ? Shell.powerDefaultAction : ""
            defaultDanger: Shell && (Shell.powerDefaultAction === "forceoff"
                                     || Shell.powerDefaultAction === "forcereboot"
                                     || Shell.powerDefaultAction === "abortstate")
            enabledAction: hasSelection()
            actions: shellActions()
            vmName: shellVmName()
            onActionTriggered: function(id) { dispatchPower(id); }
            onConfirmRequested: function(id, msg) { root.dangerActionRequested(id, msg); }
        }

        Rectangle {
            Layout.preferredWidth: 1
            Layout.preferredHeight: 20
            Layout.leftMargin: 5
            Layout.rightMargin: 5
            Layout.alignment: Qt.AlignVCenter
            color: Tokens.border
        }

        D.Button {
            id: toolSnapshotButton
            objectName: "toolSnapshot"
            text: root.compact ? "" : qsTr("快照 ▾")
            iconName: "camera"
            flat: true
            Layout.preferredHeight: Tokens.controlHeightSm
            Layout.alignment: Qt.AlignVCenter
            enabled: hasSelection()
            Accessible.name: qsTr("快照 ▾")
            ToolTip.visible: root.compact && hovered
            ToolTip.text: qsTr("快照 ▾")
            ToolTip.delay: 300
            onClicked: {
                var p = toolSnapshotButton.mapToItem(root, 0, 0);
                snapshotMenu.x = p.x;
                snapshotMenu.y = root.height;
                snapshotMenu.open();
            }
        }
        Popup {
            id: snapshotMenu
            objectName: "toolSnapshotMenu"
            width: 180
            padding: 5
            modal: false
            focus: true
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
            background: Rectangle {
                color: Tokens.menuBg
                border.color: Tokens.borderStrong
                border.width: 1
                radius: Tokens.radiusMd
            }
            contentItem: Item {
                implicitHeight: snapshotCol.implicitHeight
                Column {
                    id: snapshotCol
                    width: parent.width
                    spacing: 0
                    Item {
                        objectName: "toolSnapshotCreate"
                        width: parent.width; height: Tokens.menuItemHeight
                        Rectangle {
                            anchors.fill: parent; anchors.leftMargin: 2; anchors.rightMargin: 2
                            radius: Tokens.radiusSm
                            color: snapCreateMouse.pressed ? Tokens.pressed
                             : (snapCreateMouse.containsMouse ? Tokens.active : "transparent")
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left; anchors.leftMargin: 10
                            text: qsTr("拍摄快照…")
                            color: snapCreateMouse.containsMouse ? Tokens.brandText : Tokens.menuText
                            font.pixelSize: Tokens.menuFontSize
                            font.weight: Font.Normal
                            elide: Text.ElideRight
                        }
                        MouseArea { id: snapCreateMouse; hoverEnabled: true; anchors.fill: parent; onClicked: { snapshotMenu.close(); root.dispatchSnapshot("create") } }
                    }
                    Item {
                        objectName: "toolSnapshotManager"
                        width: parent.width; height: Tokens.menuItemHeight
                        Rectangle {
                            anchors.fill: parent; anchors.leftMargin: 2; anchors.rightMargin: 2
                            radius: Tokens.radiusSm
                            color: snapMgrMouse.pressed ? Tokens.pressed
                                 : (snapMgrMouse.containsMouse ? Tokens.active : "transparent")
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left; anchors.leftMargin: 10
                            text: qsTr("快照管理器…")
                            color: snapMgrMouse.containsMouse ? Tokens.brandText : Tokens.menuText
                            font.pixelSize: Tokens.menuFontSize
                            font.weight: Font.Normal
                            elide: Text.ElideRight
                        }
                        MouseArea { id: snapMgrMouse; hoverEnabled: true; anchors.fill: parent; onClicked: { snapshotMenu.close(); root.dispatchSnapshot("manager") } }
                    }
                }
            }
        }
        D.Button {
            objectName: "toolIso"
            text: root.compact ? "" : qsTr("更换 ISO")
            iconName: "disc"
            flat: true
            Layout.preferredHeight: Tokens.controlHeightSm
            Layout.alignment: Qt.AlignVCenter
            Accessible.name: qsTr("更换 ISO")
            ToolTip.visible: root.compact && hovered
            ToolTip.text: qsTr("更换 ISO")
            ToolTip.delay: 300
            onClicked: if (Shell) Shell.mediaPickerRequested();
        }
        D.Button {
            id: toolCad
            objectName: "toolCad"
            text: root.compact ? "" : qsTr("发送按键 ▾")
            iconName: "cad"
            flat: true
            Layout.preferredHeight: Tokens.controlHeightSm
            Layout.alignment: Qt.AlignVCenter
            Accessible.name: qsTr("发送按键 ▾")
            ToolTip.visible: root.compact && hovered
            ToolTip.text: qsTr("发送按键 ▾")
            ToolTip.delay: 300
            onClicked: root.openSendKeyMenu(toolCad)
        }
        D.Button {
            objectName: "toolScreenshot"
            text: root.compact ? "" : qsTr("截图")
            iconName: "camera"
            flat: true
            Layout.preferredHeight: Tokens.controlHeightSm
            Layout.alignment: Qt.AlignVCenter
            enabled: hasSelection()
            Accessible.name: qsTr("截图")
            ToolTip.visible: root.compact && hovered
            ToolTip.text: qsTr("截图")
            ToolTip.delay: 300
            onClicked: root.actionRequested("screenshot");
        }
        D.Button {
            objectName: "toolDisplayMode"
            text: root.compact ? "" : root.displayModeText()
            iconName: "monitor"
            flat: true
            Layout.preferredHeight: Tokens.controlHeightSm
            Layout.alignment: Qt.AlignVCenter
            enabled: hasSelection()
            Accessible.name: root.displayModeText()
            ToolTip.visible: root.compact && hovered
            ToolTip.text: root.displayModeText()
            ToolTip.delay: 300
            onClicked: root.actionRequested("toggleDisplayBackend")
        }

        Item { Layout.fillWidth: true }

        D.Button {
            id: toolFit
            objectName: "toolFit"
            text: root.compact ? "" : qsTr("适应窗口 ▾")
            iconName: "monitor"
            flat: true
            Layout.preferredHeight: Tokens.controlHeightSm
            Layout.alignment: Qt.AlignVCenter
            enabled: hasSelection()
            Accessible.name: qsTr("适应窗口 ▾")
            ToolTip.visible: root.compact && hovered
            ToolTip.text: qsTr("适应窗口 ▾")
            ToolTip.delay: 300
            onClicked: root.openFitMenu(toolFit)
        }
        D.Button {
            objectName: "toolFull"
            text: root.compact ? "" : qsTr("全屏")
            iconName: "fullscreen"
            flat: true
            Layout.preferredHeight: Tokens.controlHeightSm
            Layout.alignment: Qt.AlignVCenter
            Accessible.name: qsTr("全屏")
            ToolTip.visible: root.compact && hovered
            ToolTip.text: qsTr("全屏")
            ToolTip.delay: 300
            onClicked: root.actionRequested("fullscreen");
        }

        // 环境 chip：文案/颜色随 envReady 切换；envReady=true 时主页面不显示警示条，仅 chip 体现。
        Rectangle {
            objectName: "envChip"
            Layout.leftMargin: 6
            Layout.preferredHeight: 26
            Layout.preferredWidth: chipRow.implicitWidth + 20
            Layout.alignment: Qt.AlignVCenter
            radius: height / 2
            color: shellEnvReady() ? Tokens.successBg : Tokens.warningBg
            border.color: shellEnvReady() ? Tokens.success : Tokens.warning
            border.width: 1
            Rectangle {
                anchors.left: parent.left
                anchors.leftMargin: 9
                anchors.verticalCenter: parent.verticalCenter
                width: 6; height: 6; radius: height / 2
                color: shellEnvReady() ? Tokens.success : Tokens.warning
            }
            Row {
                id: chipRow
                anchors.centerIn: parent
                anchors.horizontalCenterOffset: 5
                spacing: 5
                Text {
                    id: chipText
                    objectName: "envChipText"
                    anchors.verticalCenter: parent.verticalCenter
                    text: shellEnvReady() ? qsTr("环境就绪") : qsTr("环境缺失 %1 项").arg(shellEnvMissing())
                    color: shellEnvReady() ? Tokens.success : Tokens.warning
                    font.pixelSize: Tokens.fontSmall
                    font.bold: true
                }
                Text {
                    visible: shellEnvReady()
                    anchors.verticalCenter: parent.verticalCenter
                    text: "9/9"
                    color: Tokens.success
                    font.pixelSize: Tokens.fontSmall
                    opacity: 0.85
                }
            }
            // 阶段 4：环境 chip 补无障碍角色/名称与悬停提示（此前自绘矩形完全无语义）
            Accessible.role: Accessible.Button
            Accessible.name: chipText.text
            Accessible.description: qsTr("查看环境检测结果")
            ToolTip.visible: envChipMouse.containsMouse
            ToolTip.text: qsTr("查看环境检测结果")
            ToolTip.delay: 300
            MouseArea {
                id: envChipMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.openEnvManager()
            }
        }
        D.Button {
            objectName: "toolSettings"
            text: ""
            iconName: "gear"
            iconSize: Tokens.iconLg
            flat: true
            Layout.preferredWidth: 30
            Layout.preferredHeight: Tokens.controlHeightSm
            Layout.alignment: Qt.AlignVCenter
            // 阶段 4：纯图标按钮补无障碍名称与悬停提示
            Accessible.name: qsTr("首选项")
            Accessible.description: qsTr("打开首选项设置")
            ToolTip.visible: hovered
            ToolTip.text: qsTr("首选项")
            ToolTip.delay: 300
            onClicked: if (Shell) Shell.preferencesRequested();
        }
    }

    // 背景与底描边放在布局之后（布局必须是第一个可视子项）。
    Rectangle {
        anchors.fill: parent
        z: -1
        color: Tokens.surface
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.border }
    }

    SendKeyMenu {
        id: sendKeyPopup
        objectName: "toolSendKeyMenu"
        onKeyRequested: function(combo) { root.actionRequested("sendKey:" + combo) }
    }

    FitMenu {
        id: fitMenu
        objectName: "toolFitMenu"
        onFitRequested: root.actionRequested("fitWindow")
        onResolutionRequested: function(w, h) { root.actionRequested("resolution:" + w + "x" + h) }
    }

    signal actionRequested(string actionId)
    signal dangerActionRequested(string actionId, string message)

    function openSendKeyMenu(anchor) {
        var p = anchor.mapToItem(root, 0, 0);
        sendKeyPopup.x = Math.max(0, Math.min(p.x, root.width - sendKeyPopup.width));
        sendKeyPopup.y = root.height;
        sendKeyPopup.z = 10000;
        sendKeyPopup.open();
    }

    function openFitMenu(anchor) {
        var p = anchor.mapToItem(root, 0, 0);
        fitMenu.x = Math.max(0, Math.min(p.x, root.width - fitMenu.width));
        fitMenu.y = root.height;
        fitMenu.z = 10000;
        fitMenu.open();
    }

    function shellDefaultLabel() {
        if (!Shell) return qsTr("启动");
        var a = Shell.powerDefaultAction;
        if (a === "shutdown") return qsTr("关机");
        if (a === "resume") return qsTr("继续");
        if (a === "forceoff") return qsTr("强制关机");
        if (a === "forcereboot") return qsTr("强制重启");
        return qsTr("启动");
    }
    function shellDefaultIcon() {
        if (!Shell) return "power";
        return Shell.powerDefaultAction === "start" ? "play" : "power";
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
