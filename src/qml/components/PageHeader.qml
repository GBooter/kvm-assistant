// 页标题 + 副标题 + 右侧动作（【方案】§5 PageHeader）
// 简化规则：envReady=true 时主页不渲染副标题（由调用方控制 subtitle 是否传值）。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

Item {
    id: root
    objectName: "pageHeader"
    property string title: ""
    property string subtitle: ""
    property alias actions: actionsRow.data
    property int titleSize: 15
    // 根 Item 常放在 ColumnLayout 中：必须自己撑满宽度，否则标题的 fillWidth 会把它压到几像素（竖排字）
    Layout.fillWidth: true
    implicitHeight: col.implicitHeight
    // 窄宽判定：标题区与右侧动作总宽不足时，动作按钮收紧内边距（文字仍完整，由 D.Button 自带省略）。
    readonly property bool compact: width > 0 && width < Math.ceil(620 * Math.max(1.0, Tokens.fontScale))

    ColumnLayout {
        id: col
        anchors.left: parent.left; anchors.right: parent.right
        spacing: Tokens.spacing(1)
        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            Text {
                objectName: "headerTitle"
                text: root.title
                color: Tokens.textPrimary
                font.pixelSize: root.titleSize; font.bold: true
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                elide: Text.ElideRight
                wrapMode: Text.NoWrap
            }
            // 动作区：标题先收缩省略（minimumWidth: 0），动作按钮保持可读；窄宽时收紧间距。
            Row {
                id: actionsRow
                spacing: root.compact ? Tokens.spacing(1) : Tokens.spacing(2)
                layoutDirection: Qt.LeftToRight
            }
        }
        Text {
            objectName: "headerSubtitle"
            visible: root.subtitle !== ""
            text: root.subtitle
            color: Tokens.textSecondary
            font.pixelSize: Tokens.fontLabel
            Layout.fillWidth: true
            // 长副标题换行而非被裁切（设置页各子页说明较长）。
            wrapMode: Text.Wrap
        }
    }
}
