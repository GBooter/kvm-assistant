// 危险操作二次确认（【方案】§5 / 【分配】§6.1）
// 用法：设置 title/message/confirmText/danger 后 open()；accepted()/rejected() 信号。
// 强制项：文案含数据丢失说明；确认按钮危险色；取消不执行、确认才回调（§7.3-2）。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "."

D.DialogWindow {
    id: root
    objectName: "confirmDialog"
    visible: false
    property string titleText: qsTr("请确认")
    property string message: ""
    property string confirmText: qsTr("确定")
    property bool danger: false
    signal accepted()
    signal rejected()
    width: 380; height: 190
    title: titleText
    modality: Qt.ApplicationModal

    // 显式 open()：调用方只需设置 message/confirmText 后 open()（【方案】§5）。
    function open() { root.visible = true; }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Tokens.spacing(4)
        spacing: Tokens.spacing(3)
        Text {
            objectName: "confirmMessage"
            Layout.fillWidth: true; Layout.fillHeight: true
            text: root.message
            color: Tokens.textPrimary
            font.pixelSize: Tokens.fontBody
            wrapMode: Text.Wrap
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            D.Button {
                objectName: "confirmCancel"
                text: qsTr("取消")
                onClicked: { root.rejected(); root.close(); }
            }
            D.Button {
                objectName: "confirmOk"
                text: root.confirmText
                // 阶段 3：danger 属性此前已声明但未接线 —— 危险确认走危险按钮样式
                // （dangerBg/红描边/红字），普通确认保持主按钮高亮。
                highlighted: !root.danger
                danger: root.danger
                onClicked: { root.accepted(); root.close(); }
            }
        }
    }
}
