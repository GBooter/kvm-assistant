// 卡片表面：统一圆角/内边距/表面色/描边（【方案】§5 Card）
import QtQuick 2.15
import "."

Rectangle {
    id: root
    objectName: "card"
    property color surface: Tokens.surface
    property color borderColor: Tokens.surface3
    property int pad: 13
    radius: Tokens.radiusMd
    color: surface
    border.color: borderColor
    border.width: 1
    default property alias content: contentItem.data
    Item { id: contentItem; anchors.fill: parent; anchors.margins: root.pad }
}
