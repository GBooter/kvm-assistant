// 新建向导第 6 步：即将创建（配置复核 + 创建后启动开关）（设计图场景 7-6）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../../dtk" as D
import "../../components"

Item {
    id: root
    objectName: "wizardSummaryStep"

    ColumnLayout {
        anchors.fill: parent
        spacing: Tokens.spacing(3)

        Text {
            text: qsTr("即将创建")
            color: Tokens.textPrimary
            font.pixelSize: Tokens.fontSubtitle
            font.bold: true
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Tokens.radiusMd
            color: Tokens.surface2
            border.color: Tokens.surface3
            border.width: 1
            ScrollView {
                anchors.fill: parent
                anchors.margins: Tokens.spacing(3)
                clip: true
                contentWidth: availableWidth
                Text {
                    objectName: "wizardSummary"
                    width: parent.width
                    text: WizardCtl ? WizardCtl.summaryText : ""
                    color: Tokens.textPrimary
                    font.pixelSize: Tokens.fontLabel
                    lineHeight: 1.4
                    wrapMode: Text.Wrap
                }
            }
        }
        D.Switch {
            objectName: "wizardStartNow"
            text: qsTr("创建后启动虚拟机")
            checked: WizardCtl ? WizardCtl.startAfterCreate : true
            onCheckedChanged: if (WizardCtl && checked !== WizardCtl.startAfterCreate)
                                  WizardCtl.startAfterCreate = checked
        }
        CollapsibleHelp {
            Layout.fillWidth: true
            text: qsTr("点击「完成」开始创建；校验失败会停留在对应步骤并显示原因（名称重复、空间不足或系统限制）。")
        }
    }
}
