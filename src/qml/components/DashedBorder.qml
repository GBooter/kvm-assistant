// 圆角虚线描边（空态卡片 / 待挂载占位）：QtQuick.Shapes 自绘，颜色由 Tokens 驱动。
import QtQuick 2.15
import QtQuick.Shapes 1.15
import "."

Item {
    id: root
    property color color: Tokens.borderStrong
    property int cornerRadius: Tokens.radiusLg
    property real lineWidth: 1

    readonly property real r: Math.min(cornerRadius, Math.min(width, height) / 2)
    readonly property real inset: lineWidth / 2

    Shape {
        anchors.fill: parent
        layer.enabled: true
        layer.samples: 4
        ShapePath {
            fillColor: "transparent"
            strokeColor: root.color
            strokeWidth: root.lineWidth
            strokeStyle: ShapePath.DashLine
            dashPattern: [4, 4]
            startX: root.r
            startY: root.inset
            PathLine { x: root.width - root.r; y: root.inset }
            PathArc {
                x: root.width - root.inset; y: root.r
                radiusX: root.r; radiusY: root.r
            }
            PathLine { x: root.width - root.inset; y: root.height - root.r }
            PathArc {
                x: root.width - root.r; y: root.height - root.inset
                radiusX: root.r; radiusY: root.r
            }
            PathLine { x: root.r; y: root.height - root.inset }
            PathArc {
                x: root.inset; y: root.height - root.r
                radiusX: root.r; radiusY: root.r
            }
            PathLine { x: root.inset; y: root.r }
            PathArc {
                x: root.r; y: root.inset
                radiusX: root.r; radiusY: root.r
            }
        }
    }
}
