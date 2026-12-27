// 设置表单单行：标签定宽 100px + 值列 fillWidth + 折叠说明槽（【方案】§2.4 / §5）
// 硬规则：控件用 Layout.fillWidth，不设会挤压列宽的固定 preferredWidth。
// 结构：上行（标签 + 值槽），下行（折叠说明，占满整行）——说明绝不允许与控件同行重叠。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

ColumnLayout {
    id: root
    objectName: "fieldRow"
    property string label: ""
    property string help: ""
    property bool helpExpanded: false
    property int labelWidth: 100          // 标签列固定 100px（硬规则；P3 暴露供对象树断言）
    default property alias field: fieldSlot.data
    Layout.fillWidth: true
    spacing: Tokens.spacing(1)

    RowLayout {
        Layout.fillWidth: true
        spacing: Tokens.spacing(2)

        Text {
            objectName: "fieldLabel"
            text: root.label
            color: Tokens.textPrimary
            font.pixelSize: Tokens.fontLabel
            Layout.preferredWidth: root.labelWidth
            Layout.fillWidth: false
            Layout.alignment: Qt.AlignVCenter
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
            // 无障碍：标签作为静态文本暴露，便于辅助技术读出字段名
            Accessible.role: Accessible.StaticText
            Accessible.name: root.label
        }
        ColumnLayout {
            id: fieldSlot
            Layout.fillWidth: true        // 值列占满剩余
            Layout.alignment: Qt.AlignVCenter
            spacing: Tokens.spacing(1)
        }
    }

    CollapsibleHelp {
        objectName: "fieldHelp"
        visible: root.help !== ""
        expanded: root.helpExpanded
        text: root.help
        Layout.fillWidth: true
        Layout.leftMargin: root.labelWidth + Tokens.spacing(2)
    }
}
