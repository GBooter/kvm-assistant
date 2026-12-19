// 设置表单栅格：纵向排布 FieldRow，外部按需包 ScrollView（【方案】§2.4）
// 硬规则：每个设置子页一个独立 ScrollView（由调用方包裹，避免共用滚动位置）。
// 2.0.0 P3：改为 ColumnLayout 直接承载子项（原 columnData Item 归属对象导致布局不生效）。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

ColumnLayout {
    id: root
    objectName: "formGrid"
    property int rowGap: Tokens.spacing(3)
    spacing: root.rowGap
    Layout.fillWidth: true
}
