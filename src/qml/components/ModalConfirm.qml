// 对话框内嵌确认遮罩（P3）：ConfigDialog / SnapshotManager 等模态内部二次确认。
// D.DialogWindow 的 content 列表不能嵌 ConfirmDialog(Window)，改用窗口内覆盖层。
// API 与 ConfirmDialog 对齐：titleText/message/confirmText/danger/open()/accepted()/rejected()。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "."

Rectangle {
    id: root
    objectName: namePrefix
    property string namePrefix: "modalConfirm"
    visible: false
    z: 50
    color: Tokens.scrim

    property string titleText: qsTr("请确认")
    property string message: ""
    property string confirmText: qsTr("确定")
    property bool danger: true
    signal accepted()
    signal rejected()

    // 阶段 4：遮罩层可接收 Esc / Tab，打开时默认聚焦「取消」而非危险确认键。
    focus: true
    Accessible.role: Accessible.Dialog
    Accessible.name: root.titleText
    Keys.onEscapePressed: function(event) { root.rejected(); root.close(); event.accepted = true }
    // 焦点圈闭：仅两个按钮可 Tab，焦点在末项时回到首项（反之亦然），不泄漏到底层对话框。
    Keys.onTabPressed: function(event) {
        if (okBtn.activeFocus) { cancelBtn.forceActiveFocus(); event.accepted = true }
    }
    Keys.onBacktabPressed: function(event) {
        if (cancelBtn.activeFocus) { okBtn.forceActiveFocus(); event.accepted = true }
    }

    function open() { visible = true; cancelBtn.forceActiveFocus() }
    function close() { visible = false }

    // 阻断底层点击（点击遮罩不抢走按钮焦点）
    MouseArea { anchors.fill: parent }

    Rectangle {
        width: 380
        height: 190
        anchors.centerIn: parent
        radius: Tokens.radiusLg
        color: Tokens.surface
        border.color: Tokens.surface3
        border.width: 1

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Tokens.spacing(4)
            spacing: Tokens.spacing(3)

            Text {
                objectName: root.namePrefix + "Title"
                text: root.titleText
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontSubtitle
                font.bold: true
            }
            Text {
                objectName: root.namePrefix + "Message"
                Layout.fillWidth: true
                Layout.fillHeight: true
                text: root.message
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontLabel
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Tokens.spacing(2)
                Item { Layout.fillWidth: true }
                D.Button {
                    id: cancelBtn
                    objectName: root.namePrefix + "Cancel"
                    text: qsTr("取消")
                    onClicked: { root.rejected(); root.close() }
                }
                D.Button {
                    id: okBtn
                    objectName: root.namePrefix + "Ok"
                    text: root.confirmText
                    // 阶段 3：danger 属性接线（默认 true = 危险操作），非危险场景回落主按钮高亮。
                    highlighted: !root.danger
                    danger: root.danger
                    onClicked: { root.accepted(); root.close() }
                }
            }
        }
    }
}
