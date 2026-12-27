// 虚拟机设置模态（对齐设计稿场景 4/5）：顶部 硬件/选项 页签 + 左侧 240px 设备列表(图标+摘要) + 右侧表单 + 底部栏
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"
import "../sections"
import "../options"

D.DialogWindow {
    id: configDialog
    objectName: "configDialog"
    visible: false
    // 响应式尺寸：不超过可用屏幕（小屏/高分屏缩放），并声明最小尺寸以启用与主窗口一致的边缘缩放。
    width: Math.min(900, Math.max(700, Screen.width - 48))
    height: Math.min(600, Math.max(520, Screen.height - 48))
    minimumWidth: 700
    minimumHeight: 520
    modality: Qt.ApplicationModal
    title: (ConfigCtl && ConfigCtl.domain) ? qsTr("虚拟机设置 - %1").arg(ConfigCtl.domain) : qsTr("虚拟机设置")

    property string tab: "hardware"          // hardware | options
    property string activeKey: "memory"
    property bool showHelp: false
    property string cdromNavStatus: ""       // CD/DVD 页回写的左侧摘要：已挂载 / 光驱为空 / 待挂载
    property bool childPopupOpen: false      // ISO 镜像库等页内弹层打开时，Esc 先关闭弹层
    readonly property bool isCdromPage: tab === "hardware" && activeKey === "cdrom"
    suppressEscapeClose: childPopupOpen
    onIsCdromPageChanged: {
        if (!isCdromPage) {
            cdromNavStatus = ""
            childPopupOpen = false
        }
    }

    function showToast(message, kind) {
        if (!message)
            return
        configToast.show(message, kind || "success")
    }
    // 记录每个页签上次停留的子页：来回切换页签不再总是跳回「内存 / 常规」。
    property string lastHardwareKey: "memory"
    property string lastOptionsKey: "general"
    onActiveKeyChanged: {
        if (tab === "hardware")
            lastHardwareKey = activeKey
        else
            lastOptionsKey = activeKey
    }

    readonly property var hardwareNav: {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        return [
            { key: "memory",   label: qsTr("内存"),       icon: "window" },
            { key: "cpu",      label: qsTr("处理器"),     icon: "gear" },
            { key: "disk",     label: qsTr("硬盘"),       icon: "disk" },
            { key: "cdrom",    label: qsTr("CD/DVD"),    icon: "disc" },
            { key: "network",  label: qsTr("网络适配器"), icon: "net" },
            { key: "display",  label: qsTr("显示"),       icon: "monitor" },
            { key: "boot",     label: qsTr("引导选项"),   icon: "power" }
        ];
    }
    readonly property var optionsNav: {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        return [
            { key: "general",  label: qsTr("常规"),     icon: "info" },
            { key: "power",    label: qsTr("电源管理"), icon: "power" },
            { key: "snapshot", label: qsTr("快照"),     icon: "camera" },
            { key: "share",    label: qsTr("文件互通"), icon: "folder" },
            { key: "tools",    label: qsTr("客户机工具"), icon: "gear" },
            { key: "advanced", label: qsTr("高级"),     icon: "list" }
        ];
    }

    function navSubtitle(key) {
        if (typeof ConfigCtl === "undefined" || !ConfigCtl)
            return "";
        switch (key) {
        case "memory":   return qsTr("%1 MiB").arg(ConfigCtl.pendingMemory);
        case "cpu":      return qsTr("%1 核").arg(ConfigCtl.pendingVcpu);
        case "disk": {
            var n = ConfigCtl.disks ? ConfigCtl.disks.length : 0;
            return n > 0 ? qsTr("%1 块磁盘").arg(n) : qsTr("无磁盘");
        }
        case "cdrom":    return configDialog.cdromSubtitle()
        case "network": {
            var k = ConfigCtl.nics ? ConfigCtl.nics.length : 0;
            return k > 0 ? qsTr("%1 块网卡").arg(k) : qsTr("无网卡");
        }
        case "display":  return ConfigCtl.pendingVideo ? ConfigCtl.pendingVideo.toUpperCase() : "QXL";
        case "boot":     return (ConfigCtl.detail && ConfigCtl.detail.firmware) ? ConfigCtl.detail.firmware : "BIOS";
        case "general":  return qsTr("名称、位置、备注");
        case "power":    return qsTr("关机方式 · 自启");
        case "snapshot": return qsTr("%1 个快照").arg(ConfigCtl.snapshotCount);
        case "share":    return qsTr("共享目录");
        case "tools":    return qsTr("自动安装 · 增强会话");
        case "advanced": return qsTr("固件 · 引导");
        default:         return "";
        }
    }

    function cdromSubtitle() {
        if (configDialog.isCdromPage && configDialog.cdromNavStatus !== "")
            return configDialog.cdromNavStatus
        if (ConfigCtl && ConfigCtl.disks) {
            var list = ConfigCtl.disks
            for (var i = 0; i < list.length; ++i) {
                if (list[i].isCdrom === true && String(list[i].path || "") !== "")
                    return qsTr("已挂载")
            }
        }
        return qsTr("光驱为空")
    }

    function sectionComponent(key) {
        switch (key) {
        case "memory":   return compComputeMemory
        case "cpu":      return compComputeCpu
        case "disk":     return compDisk
        case "cdrom":    return compCdrom
        case "network":  return compNetwork
        case "display":  return compDisplay
        case "boot":     return compBoot
        case "general":  return compGeneral
        case "power":    return compPower
        case "snapshot": return compSnapshot
        case "share":    return compShare
        case "tools":    return compTools
        case "advanced": return compAdvanced
        }
        return null
    }

    function openFor(domain, initialTab, initialKey) {
        if (!domain || !ConfigCtl)
            return
        tab = initialTab === "options" ? "options" : "hardware"
        if (initialKey && initialKey !== "")
            activeKey = initialKey
        else
            activeKey = tab === "options" ? lastOptionsKey : lastHardwareKey
        showHelp = false
        visible = true
        ConfigCtl.openConfig(domain)
    }

    function openTools(domain) {
        openFor(domain, "options", "tools")
    }

    function tryClose() {
        if (ConfigCtl && ConfigCtl.dirty) {
            discardConfirm.message = qsTr("有未保存的修改，确定放弃并关闭吗？")
            discardConfirm.open()
            return
        }
        visible = false
    }

    onClosing: function(close) {
        if (ConfigCtl && ConfigCtl.dirty) {
            close.accepted = false
            discardConfirm.message = qsTr("有未保存的修改，确定放弃并关闭吗？")
            discardConfirm.open()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 顶部页签条：硬件 / 选项
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 41
            color: Tokens.surface
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.border }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 13
                anchors.rightMargin: 14
                anchors.bottomMargin: 0
                spacing: 2
                Item { Layout.preferredHeight: 1 }
                SegTab {
                    objectName: "configTabHardware"
                    text: qsTr("硬件")
                    checked: configDialog.tab === "hardware"
                    Layout.alignment: Qt.AlignBottom
                    onClicked: {
                        configDialog.tab = "hardware"
                        configDialog.activeKey = configDialog.lastHardwareKey
                    }
                }
                SegTab {
                    objectName: "configTabOptions"
                    text: qsTr("选项")
                    checked: configDialog.tab === "options"
                    Layout.alignment: Qt.AlignBottom
                    onClicked: {
                        configDialog.tab = "options"
                        configDialog.activeKey = configDialog.lastOptionsKey
                    }
                }
                Item { Layout.fillWidth: true }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // 左侧设备/选项列表（240px surface + 右边框；窄窗口下可收缩到 180px）
            Rectangle {
                Layout.preferredWidth: 240
                Layout.minimumWidth: 180
                Layout.maximumWidth: 240
                Layout.fillHeight: true
                color: Tokens.surface
                Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Tokens.border }

                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 8
                    clip: true
                    contentWidth: availableWidth
                    ColumnLayout {
                        width: parent.width
                        spacing: 2
                        Repeater {
                            model: configDialog.tab === "hardware" ? configDialog.hardwareNav : configDialog.optionsNav
                            delegate: NavItem {
                                objectName: "configNav_" + modelData.key
                                Layout.fillWidth: true
                                text: modelData.label
                                subtitle: configDialog.navSubtitle(modelData.key)
                                iconName: modelData.icon
                                checked: configDialog.activeKey === modelData.key
                                onClicked: configDialog.activeKey = modelData.key
                            }
                        }
                    }
                }
            }

            // 右侧：子页 Loader（每个子页自带独立 ScrollView）
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Loader {
                    id: sectionLoader
                    objectName: "configSectionLoader"
                    anchors.fill: parent
                    anchors.leftMargin: 22
                    anchors.rightMargin: 22
                    anchors.topMargin: 16
                    anchors.bottomMargin: 12
                    sourceComponent: configDialog.sectionComponent(configDialog.activeKey)
                }
            }
        }

        // 底部栏（chrome 底）：帮助说明行放在按钮行之上，底栏高度随帮助展开自适应。
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: footerCol.implicitHeight + 10
            color: Tokens.chrome
            Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Tokens.border }
            ColumnLayout {
                id: footerCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.topMargin: 4
                anchors.bottomMargin: 6
                anchors.leftMargin: 15
                anchors.rightMargin: 15
                spacing: 2
                CollapsibleHelp {
                    objectName: "configHelpText"
                    visible: configDialog.showHelp
                    expanded: true
                    text: configDialog.isCdromPage
                          ? qsTr("CD/DVD 页的挂载、弹出与只读授权均即时生效，无需保存；本地文件由 deepin 文件管理器选择，仅本次使用，不写入 ISO 镜像库。")
                          : qsTr("修改多个字段后点击保存会合并为一次保存；运行中的冷修改（内存/处理器/显卡/引导顺序）保存后需重启生效；磁盘增删改、克隆、备份导出与快照探测需关机后进行，运行中已置灰。")
                    Layout.fillWidth: true
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    D.Button {
                        objectName: "configHelp"
                        text: qsTr("帮助")
                        flat: true
                        height: Tokens.controlHeightSm
                        leftPadding: 8; rightPadding: 8
                        onClicked: configDialog.showHelp = !configDialog.showHelp
                    }
                    Text {
                        objectName: "configPreviewText"
                        visible: !configDialog.isCdromPage
                        Layout.fillWidth: true
                        color: (ConfigCtl && ConfigCtl.dirty) ? Tokens.textPrimary : Tokens.textTertiary
                        font.pixelSize: Tokens.fontSmall
                        elide: Text.ElideRight
                        text: (ConfigCtl && ConfigCtl.dirty) ? ConfigCtl.previewText : qsTr("无未应用修改")
                    }
                    RowLayout {
                        objectName: "configCdromFooterNote"
                        visible: configDialog.isCdromPage
                        Layout.fillWidth: true
                        spacing: 5
                        Icon {
                            name: "check"
                            size: Tokens.iconSm
                            color: Tokens.success
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("此页操作即时生效，无需保存")
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontSmall
                            elide: Text.ElideRight
                        }
                    }
                    D.Button {
                        objectName: "configDiscard"
                        visible: !configDialog.isCdromPage
                        text: qsTr("放弃修改")
                        height: Tokens.controlHeightSm
                        leftPadding: 10; rightPadding: 10
                        enabled: ConfigCtl ? ConfigCtl.dirty : false
                        onClicked: if (ConfigCtl) ConfigCtl.discardChanges()
                    }
                    D.Button {
                        objectName: "configCancel"
                        visible: !configDialog.isCdromPage
                        text: qsTr("取消")
                        height: Tokens.controlHeightSm
                        leftPadding: 10; rightPadding: 10
                        onClicked: configDialog.tryClose()
                    }
                    D.Button {
                        objectName: "configOk"
                        visible: !configDialog.isCdromPage
                        text: (ConfigCtl && ConfigCtl.coldBlocked) ? qsTr("保存并重启") : qsTr("保存")
                        highlighted: true
                        height: Tokens.controlHeightSm
                        leftPadding: 14; rightPadding: 14
                        enabled: ConfigCtl ? ConfigCtl.dirty : false
                        onClicked: {
                            var err = ConfigCtl.applyChanges()
                            if (err === "")
                                configDialog.visible = false
                        }
                    }
                    D.Button {
                        objectName: "configClosePage"
                        visible: configDialog.isCdromPage
                        text: qsTr("关闭")
                        height: Tokens.controlHeightSm
                        leftPadding: 16; rightPadding: 16
                        onClicked: configDialog.tryClose()
                    }
                }
            }
        }
    }

    // 未保存修改确认遮罩（窗口内覆盖层）
    ModalConfirm {
        id: discardConfirm
        namePrefix: "configDiscardConfirm"
        anchors.fill: parent
        titleText: qsTr("未保存修改")
        message: qsTr("有未保存的修改，确定放弃并关闭吗？")
        confirmText: qsTr("放弃修改")
        danger: true
        onAccepted: {
            if (ConfigCtl) ConfigCtl.discardChanges()
            configDialog.visible = false
        }
    }

    // 页面级操作反馈（挂载/弹出/复制路径等）：浮在底栏上方，不改变布局。
    OperationToast {
        id: configToast
        objectName: "configToast"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 64
        z: 120
    }

    // ---- 子页组件（按需实例化，各子页自带独立 ScrollView） ----
    Item {
        id: compStore
        visible: false
        width: 0
        height: 0
        Component { id: compComputeMemory; ComputeSection { mode: "memory" } }
        Component { id: compComputeCpu;    ComputeSection { mode: "cpu" } }
        Component { id: compDisk;          DiskSection { mode: "disk" } }
        Component {
            id: compCdrom
            CdromSection {
                onToastRequested: function(message, kind) { configDialog.showToast(message, kind) }
                onNavStatusChanged: function(text) { configDialog.cdromNavStatus = text }
                onPopupOpenChanged: function(open) { configDialog.childPopupOpen = open }
            }
        }
        Component { id: compNetwork;       NetworkSection {} }
        Component { id: compDisplay;       DisplaySection {} }
        Component { id: compBoot;          BootSection {} }
        Component { id: compGeneral;       GeneralOption {} }
        Component { id: compPower;         PowerOption {} }
        Component { id: compSnapshot;      SnapshotOption {} }
        Component { id: compShare;         ShareOption {} }
        Component { id: compTools;         ToolsOption {} }
        Component { id: compAdvanced;      AdvancedOption {} }
    }
}
