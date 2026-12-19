// 对话框内嵌确认遮罩（P3）：ConfigDialog / SnapshotManager 等模态内部二次确认。
// D.DialogWindow 的 content 列表不能嵌 ConfirmDialog(Window)，改用窗口内覆盖层。
// API 与 ConfirmDialog 对齐：titleText/message/confirmText/danger/open()/accepted()/rejected()。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "."

Rectangle {
    id: root
    objectName: namePrefix
    property string namePrefix: "modalConfirm"
    visible: false
    z: 50
    color: Qt.rgba(0, 0, 0, 0.35)

    property string titleText: qsTr("请确认")
    property string message: ""
    property string confirmText: qsTr("确定")
    property bool danger: true
    signal accepted()
    signal rejected()

    function open() { visible = true }
    function close() { visible = false }

    // 阻断底层点击
    MouseArea { anchors.fill: parent }

    Rectangle {
        width: 380
        height: 190
        anchors.centerIn: parent
        radius: Tokens.radius(12)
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
                font.pixelSize: 15
                font.bold: true
            }
            Text {
                objectName: root.namePrefix + "Message"
                Layout.fillWidth: true
                Layout.fillHeight: true
                text: root.message
                color: Tokens.textPrimary
                font.pixelSize: 13
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Tokens.spacing(2)
                Item { Layout.fillWidth: true }
                D.Button {
                    objectName: root.namePrefix + "Cancel"
                    text: qsTr("取消")
                    onClicked: { root.rejected(); root.close() }
                }
                D.Button {
                    objectName: root.namePrefix + "Ok"
                    text: root.confirmText
                    highlighted: true
                    onClicked: { root.accepted(); root.close() }
                }
            }
        }
    }
}
