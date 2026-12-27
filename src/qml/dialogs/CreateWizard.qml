// 新建虚拟机向导模态（【方案】§7.3-8、【分配】§3.7、设计图场景 7）：
// 六步 stepper（可点击回看）+ 当前步骤内容（Loader）+ 校验错误停留当前步 +
// 创建进度（导入 ISO/建盘/定义）+ 上一步/取消/下一步（完成）。
// 状态与校验全部来自 WizardCtl（WizardController）；步骤组件见 wizard/steps/。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"
import "../wizard/steps"

D.DialogWindow {
    id: root
    objectName: "createWizard"
    visible: false
    // 响应式尺寸：不超过可用屏幕，并声明最小尺寸以启用边缘缩放。
    width: Math.min(880, Math.max(720, Screen.width - 48))
    height: Math.min(620, Math.max(520, Screen.height - 48))
    minimumWidth: 720
    minimumHeight: 520
    modality: Qt.ApplicationModal
    title: qsTr("新建虚拟机向导")

    property bool _programmaticClose: false
    // 数组字面量由绑定重建：显式读取 I18n.languageMode，retranslate() 后保证整组重求值。
    readonly property var steps: {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        return [
            { key: "type",     label: qsTr("配置类型") },
            { key: "media",    label: qsTr("安装介质") },
            { key: "os",       label: qsTr("客户机操作系统") },
            { key: "location", label: qsTr("名称和位置") },
            { key: "hardware", label: qsTr("硬件") },
            { key: "summary",  label: qsTr("即将创建") }
        ];
    }

    function openFor(folder) {
        if (typeof WizardCtl !== "undefined" && WizardCtl) {
            WizardCtl.reset();
            // 从库文件夹右键“新建虚拟机”进入时预选所属文件夹。
            if (folder && folder !== "")
                WizardCtl.folder = folder;
        }
        if (typeof IsoCtl !== "undefined" && IsoCtl)
            IsoCtl.refresh();
        root._programmaticClose = false;
        root.visible = true;
    }
    function hideProgrammatic() {
        root._programmaticClose = true;
        root.visible = false;
        root._programmaticClose = false;
    }
    function stepComponent(step) {
        switch (step) {
        case 1: return mediaComp;
        case 2: return osComp;
        case 3: return locationComp;
        case 4: return hardwareComp;
        case 5: return summaryComp;
        default: return typeComp;
        }
    }

    onClosing: function(close) {
        if (WizardCtl && WizardCtl.creating) {
            close.accepted = false;
            return;
        }
        if (!root._programmaticClose && typeof WizardCtl !== "undefined" && WizardCtl)
            WizardCtl.cancel();
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // 左侧六步 stepper（214px surface + 右边框；序号圆 + 标签，可点击回看）
            // 窄窗口/大字号下允许收缩到 160px，把宽度让给右侧表单。
            Rectangle {
                Layout.preferredWidth: 214
                Layout.minimumWidth: 160
                Layout.maximumWidth: 214
                Layout.fillHeight: true
                color: Tokens.surface
                Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Tokens.border }
                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 10
                    clip: true
                    contentWidth: availableWidth
                    ColumnLayout {
                        objectName: "wizardSteps"
                        width: parent.width
                        spacing: 2
                        Repeater {
                            model: root.steps
                            delegate: NavItem {
                                objectName: "wizardStep_" + index
                                Layout.fillWidth: true
                                stepNumber: String(index + 1)
                                text: qsTr("%1. %2").arg(index + 1).arg(
                                          modelData.key === "os" ? qsTr("客户机系统") : modelData.label)
                                visibleText: modelData.key === "os" ? qsTr("客户机系统") : modelData.label
                                checked: (typeof WizardCtl !== "undefined" && WizardCtl ? WizardCtl.step : 0) === index
                                done: (typeof WizardCtl !== "undefined" && WizardCtl ? WizardCtl.step : 0) > index
                                onClicked: if (typeof WizardCtl !== "undefined" && WizardCtl) WizardCtl.goStep(index)
                            }
                        }
                    }
                }
            }

            // 右：当前步骤内容 + 校验错误 + 创建进度
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: 22
                Layout.rightMargin: 22
                Layout.topMargin: 16
                Layout.bottomMargin: 12
                spacing: 10

                Loader {
                    id: stepLoader
                    objectName: "wizardStepLoader"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    sourceComponent: (typeof WizardCtl !== "undefined" && WizardCtl)
                                     ? root.stepComponent(WizardCtl.step) : typeComp
                }

                // 校验/创建错误（停留当前步）
                Text {
                    objectName: "wizardError"
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: (typeof WizardCtl !== "undefined" && WizardCtl) ? WizardCtl.errorText : ""
                    color: Tokens.danger
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                }

                // 创建进度
                Rectangle {
                    objectName: "wizardProgressPanel"
                    Layout.fillWidth: true
                    visible: (typeof WizardCtl !== "undefined" && WizardCtl) ? WizardCtl.progressVisible : false
                    implicitHeight: progressCol.implicitHeight + 20
                    radius: Tokens.radiusMd
                    color: Tokens.surface2
                    border.color: Tokens.border
                    border.width: 1

                    ColumnLayout {
                        id: progressCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 12
                        spacing: 4
                        Rectangle {
                            objectName: "wizardProgressTrack"
                            Layout.fillWidth: true
                            Layout.preferredHeight: 6
                            radius: height / 2
                            color: Tokens.surface3
                            Rectangle {
                                objectName: "wizardProgressFill"
                                height: parent.height
                                radius: height / 2
                                color: Tokens.brand
                                width: {
                                    if (typeof WizardCtl === "undefined" || !WizardCtl)
                                        return 0;
                                    var p = WizardCtl.progressPercent;
                                    if (p < 0)
                                        return parent.width * 0.35;
                                    return parent.width * Math.min(100, p) / 100;
                                }
                            }
                        }
                        Text {
                            objectName: "wizardProgressText"
                            Layout.fillWidth: true
                            text: (typeof WizardCtl !== "undefined" && WizardCtl) ? WizardCtl.progressText : ""
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontSmall
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }

        // 底部动作栏（chrome 底）：上一步 / 取消 / 下一步（完成）
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 52
            color: Tokens.chrome
            Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Tokens.border }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 15
                anchors.rightMargin: 15
                spacing: 8
                D.Button {
                    objectName: "wizardBack"
                    text: qsTr("上一步")
                    height: Tokens.controlHeightSm
                    enabled: (WizardCtl ? (WizardCtl.step > 0 && !WizardCtl.creating) : false)
                    onClicked: if (WizardCtl) WizardCtl.back()
                }
                Item { Layout.fillWidth: true }
                D.Button {
                    objectName: "wizardCancel"
                    text: qsTr("取消")
                    height: Tokens.controlHeightSm
                    enabled: WizardCtl ? !WizardCtl.creating : true
                    onClicked: {
                        if (WizardCtl)
                            WizardCtl.cancel();
                        root.hideProgrammatic();
                    }
                }
                D.Button {
                    objectName: "wizardNext"
                    text: (typeof WizardCtl !== "undefined" && WizardCtl)
                          ? (WizardCtl.step === 5
                             ? (WizardCtl.creating ? qsTr("创建中…") : qsTr("完成"))
                             : qsTr("下一步"))
                          : qsTr("下一步")
                    highlighted: true
                    height: Tokens.controlHeightSm
                    leftPadding: 16; rightPadding: 16
                    enabled: WizardCtl ? !WizardCtl.creating : false
                    onClicked: if (WizardCtl) WizardCtl.next()
                }
            }
        }
    }

    // 步骤组件存储（D.DialogWindow content 列表不能直接嵌 Component，与 P3 同约定）
    Item {
        id: compStore
        visible: false
        width: 0
        height: 0
        Connections {
            target: (typeof WizardCtl !== "undefined") ? WizardCtl : null
            function onCreated(domain) {
                if (root.visible)
                    root.hideProgrammatic();
            }
        }
        Component { id: typeComp;      TypeStep { } }
        Component { id: mediaComp;     MediaStep { } }
        Component { id: osComp;        OsStep { } }
        Component { id: locationComp;  LocationStep { } }
        Component { id: hardwareComp;  HardwareStep { } }
        Component { id: summaryComp;   SummaryStep { } }
    }
}
