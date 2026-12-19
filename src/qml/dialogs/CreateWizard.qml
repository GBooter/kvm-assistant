// 新建虚拟机向导模态（【方案】§7.3-8、【分配】§3.7、设计图场景 7）：
// 六步 stepper（可点击回看）+ 当前步骤内容（Loader）+ 校验错误停留当前步 +
// 创建进度（导入 ISO/建盘/定义）+ 上一步/取消/下一步（完成）。
// 状态与校验全部来自 WizardCtl（WizardController）；步骤组件见 wizard/steps/。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../components"
import "../wizard/steps"

D.DialogWindow {
    id: root
    objectName: "createWizard"
    visible: false
    width: 900
    height: 680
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

    function openFor() {
        if (typeof WizardCtl !== "undefined" && WizardCtl)
            WizardCtl.reset();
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
        anchors.margins: Tokens.spacing(4)
        spacing: Tokens.spacing(3)

        // 六步 stepper（可点击回看；向前跳转要求当前步通过校验）
        RowLayout {
            objectName: "wizardSteps"
            Layout.fillWidth: true
            spacing: Tokens.spacing(1)
            Repeater {
                model: root.steps
                delegate: D.Button {
                    objectName: "wizardStep_" + index
                    Layout.fillWidth: true
                    flat: true
                    font.pixelSize: 12
                    leftPadding: 6
                    rightPadding: 6
                    checked: (WizardCtl ? WizardCtl.step : 0) === index
                    text: qsTr("%1. %2").arg(index + 1).arg(modelData.key === "os" ? qsTr("客户机系统") : modelData.label)
                    onClicked: if (WizardCtl) WizardCtl.goStep(index)
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Tokens.surface3
        }

        // 当前步骤内容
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
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }

        // 创建进度
        Rectangle {
            objectName: "wizardProgressPanel"
            Layout.fillWidth: true
            visible: (typeof WizardCtl !== "undefined" && WizardCtl) ? WizardCtl.progressVisible : false
            implicitHeight: progressCol.implicitHeight + Tokens.spacing(3) * 2
            radius: Tokens.radius(8)
            color: Tokens.surface2
            border.color: Tokens.surface3
            border.width: 1

            ColumnLayout {
                id: progressCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Tokens.spacing(3)
                spacing: Tokens.spacing(1)
                Rectangle {
                    objectName: "wizardProgressTrack"
                    Layout.fillWidth: true
                    Layout.preferredHeight: 6
                    radius: 3
                    color: Tokens.surface3
                    Rectangle {
                        objectName: "wizardProgressFill"
                        height: parent.height
                        radius: 3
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
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }
        }

        // 底部动作：上一步 / 取消 / 下一步（最后一步为「完成」）
        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            D.Button {
                objectName: "wizardBack"
                text: qsTr("上一步")
                enabled: (WizardCtl ? (WizardCtl.step > 0 && !WizardCtl.creating) : false)
                onClicked: if (WizardCtl) WizardCtl.back()
            }
            Item { Layout.fillWidth: true }
            D.Button {
                objectName: "wizardCancel"
                text: qsTr("取消")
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
                enabled: WizardCtl ? !WizardCtl.creating : false
                onClicked: if (WizardCtl) WizardCtl.next()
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
