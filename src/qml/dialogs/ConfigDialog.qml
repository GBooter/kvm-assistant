// 虚拟机设置模态（【方案】§7.3-6、【分配】§3.4/§3.5）：
// 硬件/选项两页签 + 左侧设备列表 + 右侧独立 ScrollView 子页 + FormGrid 标签列 100px
// + 冷修改常驻提示 + 统一事务（未保存修改关闭/取消确认）。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../components"
import "../sections"
import "../options"

D.DialogWindow {
    id: root
    objectName: "configDialog"
    visible: false
    width: 900; height: 700
    modality: Qt.ApplicationModal
    title: (ConfigCtl && ConfigCtl.domain) ? qsTr("虚拟机设置 - %1").arg(ConfigCtl.domain) : qsTr("虚拟机设置")

    property string tab: "hardware"          // hardware | options
    property string activeKey: "memory"
    property bool showHelp: false

    // 数组字面量由绑定重建：显式读取 I18n.languageMode，retranslate() 后保证整组重求值。
    readonly property var hardwareNav: {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        return [
            { key: "memory",   label: qsTr("内存") },
            { key: "cpu",      label: qsTr("处理器") },
            { key: "disk",     label: qsTr("硬盘") },
            { key: "cdrom",    label: qsTr("CD/DVD") },
            { key: "network",  label: qsTr("网络适配器") },
            { key: "display",  label: qsTr("显示") },
            { key: "boot",     label: qsTr("引导选项") }
        ];
    }
    readonly property var optionsNav: {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        return [
            { key: "general",  label: qsTr("常规") },
            { key: "power",    label: qsTr("电源管理") },
            { key: "snapshot", label: qsTr("快照") },
            { key: "share",    label: qsTr("文件互通") },
            { key: "tools",    label: qsTr("客机工具") },
            { key: "advanced", label: qsTr("高级") }
        ];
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

    function openFor(domain) {
        if (!domain || !ConfigCtl)
            return
        tab = "hardware"
        activeKey = "memory"
        showHelp = false
        visible = true
        ConfigCtl.openConfig(domain)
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
        anchors.margins: Tokens.spacing(3)
        spacing: Tokens.spacing(2)

        // 顶部页签：硬件 / 选项（【分配】§3.4/§3.5）
        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(1)
            D.Button {
                objectName: "configTabHardware"
                text: qsTr("硬件")
                flat: true
                checked: root.tab === "hardware"
                onClicked: { root.tab = "hardware"; root.activeKey = "memory" }
            }
            D.Button {
                objectName: "configTabOptions"
                text: qsTr("选项")
                flat: true
                checked: root.tab === "options"
                onClicked: { root.tab = "options"; root.activeKey = "general" }
            }
            Item { Layout.fillWidth: true }
            Text {
                objectName: "configDomainTitle"
                text: (ConfigCtl && ConfigCtl.domain) ? ConfigCtl.domain : ""
                color: Tokens.textPrimary
                font.pixelSize: 14
                font.bold: true
            }
        }

        // 冷修改提示：运行中常驻黄色提示（不折叠；【方案】§7.3-6）
        Banner {
            objectName: "coldModifyBanner"
            Layout.fillWidth: true
            kind: "warning"
            visible: ConfigCtl && ConfigCtl.loaded && ConfigCtl.coldBlocked
            message: qsTr("冷修改提示：运行中的虚拟机修改内存/处理器/引导顺序/显卡后，需保存并重启才生效。")
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Tokens.spacing(3)

            // 左侧设备/选项列表
            Column {
                Layout.preferredWidth: 172
                Layout.fillHeight: true
                spacing: 2
                Repeater {
                    model: root.tab === "hardware" ? root.hardwareNav : root.optionsNav
                    delegate: D.Button {
                        objectName: "configNav_" + modelData.key
                        text: modelData.label
                        width: 172
                        height: 34
                        flat: true
                        checked: root.activeKey === modelData.key
                        onClicked: root.activeKey = modelData.key
                    }
                }
            }

            Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Tokens.surface3 }

            // 右侧：子页 Loader（每个子页自带独立 ScrollView）
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Loader {
                    id: sectionLoader
                    objectName: "configSectionLoader"
                    anchors.fill: parent
                    sourceComponent: root.sectionComponent(root.activeKey)
                }
            }
        }

        // 底部：事务预览 + 帮助/取消/确定（未保存修改触发确认）
        Rectangle { Layout.fillWidth: true; height: 1; color: Tokens.surface3 }
        CollapsibleHelp {
            objectName: "configHelpText"
            visible: root.showHelp
            text: qsTr("修改多个字段后点击保存会合并为一次保存；运行中的冷修改需重启生效。")
            Layout.fillWidth: true
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            Text {
                objectName: "configPreviewText"
                Layout.fillWidth: true
                color: (ConfigCtl && ConfigCtl.dirty) ? Tokens.textPrimary : Tokens.textTertiary
                font.pixelSize: 12
                elide: Text.ElideRight
                text: (ConfigCtl && ConfigCtl.dirty) ? ConfigCtl.previewText : qsTr("无未应用修改")
            }
            D.Button {
                objectName: "configHelp"
                text: qsTr("帮助")
                flat: true
                onClicked: root.showHelp = !root.showHelp
            }
            D.Button {
                objectName: "configDiscard"
                text: qsTr("放弃修改")
                enabled: ConfigCtl ? ConfigCtl.dirty : false
                onClicked: if (ConfigCtl) ConfigCtl.discardChanges()
            }
            D.Button {
                objectName: "configCancel"
                text: qsTr("取消")
                onClicked: root.tryClose()
            }
            D.Button {
                objectName: "configOk"
                text: (ConfigCtl && ConfigCtl.coldBlocked) ? qsTr("保存并重启") : qsTr("保存")
                highlighted: true
                enabled: ConfigCtl ? ConfigCtl.dirty : false
                onClicked: {
                    var err = ConfigCtl.applyChanges()
                    if (err === "")
                        root.visible = false
                }
            }
        }
    }

    // 未保存修改确认遮罩（窗口内覆盖层；D.DialogWindow content 列表不能嵌 ConfirmDialog）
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
            root.visible = false
        }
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
        Component { id: compCdrom;         DiskSection { mode: "cdrom" } }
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
