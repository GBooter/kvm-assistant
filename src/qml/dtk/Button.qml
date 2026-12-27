// 设计稿按钮（替代 DTK D.Button）：默认描边按钮 / flat 工具按钮 / highlighted 主按钮 / checked 选中态
// 状态覆盖：hover / pressed / disabled(opacity 0.55) / 键盘焦点环（activeFocus）与 Enter·Space 激活。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "../components"

Rectangle {
    id: root
    property alias text: label.text
    property bool flat: false
    property bool flatStrong: false
    property bool danger: false
    property bool highlighted: false
    property bool checked: false
    // 选中态左侧竖条用于导航列表；工具栏等紧凑按钮可关闭，避免挤压图标。
    property bool showAccent: true
    property bool solid: false
    property bool alignLeft: false
    property string iconName: ""
    property int iconSize: Tokens.iconLg
    property real leftPadding: 12
    property real rightPadding: 12
    property alias font: label.font
    signal clicked()

    implicitWidth: Math.max(implicitHeight, contentRow.implicitWidth + leftPadding + rightPadding)
    implicitHeight: Tokens.controlHeightSm
    radius: Tokens.radiusSm
    opacity: enabled ? 1.0 : Tokens.disabledOpacity
    // 键盘可达：Tab 聚焦 + Enter/Space 激活（自绘按钮没有原生控件行为）
    activeFocusOnTab: root.enabled
    Accessible.role: Accessible.Button
    Accessible.name: root.text !== "" ? root.text : root.iconName
    Keys.onReturnPressed: if (root.enabled) root.clicked()
    Keys.onEnterPressed: if (root.enabled) root.clicked()
    Keys.onSpacePressed: if (root.enabled) root.clicked()
    // 扁平工具按钮（如工具栏「库」）选中时使用活动色浅底，不显示描边与竖条，避免突兀。
    border.width: (highlighted || !flat) ? 1 : 0
    color: {
        if (danger)
            return mouse.containsMouse && enabled ? Tokens.dangerBg : Tokens.surface;
        if (highlighted)
            return mouse.pressed ? Qt.darker(Tokens.primaryBg, 1.22)
                 : (mouse.containsMouse && enabled ? Tokens.primaryBgHover : Tokens.primaryBg);
        if (checked)
            return mouse.containsMouse && enabled ? Tokens.selectedBgHover : Tokens.selectedBg;
        if (flat)
            return mouse.pressed && enabled ? Tokens.pressed
                 : (mouse.containsMouse && enabled ? Tokens.hover : "transparent");
        return mouse.pressed && enabled ? Tokens.surface2
             : (mouse.containsMouse && enabled ? Tokens.surface2 : Tokens.surface);
    }
    border.color: {
        if (danger)
            return mouse.pressed && enabled ? Tokens.dangerPressed : Tokens.danger;
        if (highlighted)
            return "transparent";
        if (checked)
            return flat ? "transparent" : Tokens.selectedBorder;
        if (flat)
            return "transparent";
        return mouse.containsMouse && enabled ? Tokens.brand : Tokens.borderStrong;
    }
    Behavior on color { ColorAnimation { duration: 110 } }

    readonly property color foreground: danger ? (mouse.pressed && enabled ? Tokens.dangerPressed : Tokens.danger)
                                     : (highlighted ? Tokens.inverseText
                                     : (checked ? Tokens.selectedFg
                                     : (flat ? (flatStrong ? Tokens.textPrimary : Tokens.textSecondary) : Tokens.textPrimary)))

    Rectangle {
        anchors.left: parent.left
        anchors.leftMargin: 4
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.topMargin: 5
        anchors.bottomMargin: 5
        width: 3
        radius: width / 2
        color: Tokens.brand
        visible: root.checked && root.showAccent && !root.flat
    }

    RowLayout {
        id: contentRow
        anchors.verticalCenter: parent.verticalCenter
        anchors.left: root.alignLeft ? parent.left : undefined
        anchors.leftMargin: root.alignLeft ? root.leftPadding : 0
        anchors.horizontalCenter: root.alignLeft ? undefined : parent.horizontalCenter
        width: root.alignLeft ? Math.max(0, parent.width - root.leftPadding - root.rightPadding) : implicitWidth
        spacing: 6
        Icon {
            visible: root.iconName !== ""
            name: root.iconName
            size: root.iconSize
            color: root.foreground
            Layout.alignment: Qt.AlignVCenter
        }
        Text {
            id: label
            text: ""
            color: root.foreground
            font.pixelSize: Tokens.fontLabel
            renderType: Text.QtRendering
            font.bold: root.highlighted
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
            Layout.fillWidth: root.alignLeft
            Layout.maximumWidth: root.alignLeft ? 100000 : implicitWidth
        }
        Item { visible: !root.alignLeft; width: 0; height: 0 }
    }

    // 键盘焦点环：仅 activeFocus（Tab 或点击获得）时绘制，不改变尺寸（避免布局跳动）
    Rectangle {
        anchors.fill: parent
        anchors.margins: -Tokens.focusRingWidth
        radius: root.radius + Tokens.focusRingWidth
        color: "transparent"
        border.color: Tokens.focusRing
        border.width: Tokens.focusRingWidth
        visible: root.activeFocus
        z: 5
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: root.enabled
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }

    readonly property bool hovered: mouse.containsMouse
    readonly property bool pressed: mouse.pressed
}
