// 数值输入框：支持直接键盘输入、鼠标滚轮/上下键与右侧步进按钮；可按 decimals 显示小数（如内存 GB）。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

Rectangle {
    id: root
    // 默认宽度仅作布局首选值：调用方可用 Layout.fillWidth / preferredWidth 覆盖，
    // 窄窗口或大字号下允许收缩到 Layout.minimumWidth，不再被固定 220 撑破表单。
    implicitWidth: 180
    implicitHeight: Tokens.controlHeightMd
    radius: Tokens.radiusSm
    color: root.editable ? Tokens.surface : Tokens.surface2
    border.width: 1
    border.color: input.activeFocus ? Tokens.brand : Tokens.border
    opacity: root.editable ? 1.0 : Tokens.disabledOpacity

    property real value: 0
    property real from: 0
    property real to: 100
    property real stepSize: 1
    property int decimals: 0
    property bool editable: true
    // 无障碍名称：调用方可用它给数值框命名（如「内存容量」）；未设时退回 objectName
    property string accessibleName: ""
    property bool _ready: false
    signal valueModified(real value)

    function parseText(t) {
        var s = String(t).trim().replace(",", ".");
        if (s === "")
            return NaN;
        return Number(s);
    }
    function clamp(v) {
        var lo = Math.min(root.from, root.to);
        var hi = Math.max(root.from, root.to);
        var c = Math.max(lo, Math.min(hi, v));
        var f = Math.pow(10, Math.max(0, root.decimals));
        return Math.round(c * f) / f;
    }
    function format(v) {
        return Number(v).toFixed(Math.max(0, root.decimals));
    }
    function stepBy(delta) {
        if (!root.editable)
            return;
        var next = root.clamp(root.value + delta * root.stepSize);
        if (next === root.value) {
            input.text = root.format(root.value);
            return;
        }
        input.text = root.format(next);
        root.valueModified(next);
        input.text = root.format(root.value);
    }
    function commitInput() {
        var parsed = root.parseText(input.text);
        if (isNaN(parsed)) {
            input.text = root.format(root.value);
            return;
        }
        var next = root.clamp(parsed);
        if (next !== root.value)
            root.valueModified(next);
        input.text = root.format(root.value);
    }

    onValueChanged: {
        if (!root._ready)
            return;
        var parsed = root.parseText(input.text);
        if (!isNaN(parsed) && Math.abs(parsed - root.value) < 1e-9)
            return;
        input.text = root.format(root.value);
    }
    onDecimalsChanged: if (root._ready) input.text = root.format(root.value)
    Component.onCompleted: {
        root._ready = true;
        input.text = root.format(root.value);
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 4
        spacing: 0
        TextInput {
            id: input
            Layout.fillWidth: true
            Layout.fillHeight: true
            verticalAlignment: TextInput.AlignVCenter
            Accessible.role: Accessible.EditableText
            Accessible.name: root.accessibleName !== "" ? root.accessibleName : root.objectName
            color: root.editable ? Tokens.textPrimary : Tokens.textTertiary
            font.pixelSize: Tokens.fontLabel
            selectByMouse: true
            readOnly: !root.editable
            inputMethodHints: Qt.ImhFormattedNumbersOnly
            validator: root.decimals > 0 ? dblValidator : intValidator
            onTextEdited: {
                if (!root.editable)
                    return;
                var parsed = root.parseText(text);
                if (isNaN(parsed))
                    return;
                var lo = Math.min(root.from, root.to);
                var hi = Math.max(root.from, root.to);
                if (parsed > hi) {
                    // 输入超过上限时立即钳制，避免界面显示与内部值不一致。
                    parsed = hi;
                    text = root.format(hi);
                    cursorPosition = text.length;
                }
                if (parsed >= lo && Math.abs(parsed - root.value) > 1e-9)
                    root.valueModified(parsed);
            }
            onEditingFinished: root.commitInput()
            Keys.onUpPressed: root.stepBy(1)
            Keys.onDownPressed: root.stepBy(-1)
            Keys.onReturnPressed: root.commitInput()
            Keys.onEnterPressed: root.commitInput()
            onActiveFocusChanged: {
                if (activeFocus) {
                    if (root.editable)
                        Qt.callLater(selectAll);
                } else if (root._ready) {
                    root.commitInput();
                }
            }
        }
        Item {
            id: arrowBox
            Layout.preferredWidth: 24
            Layout.minimumWidth: 24
            Layout.maximumWidth: 24
            Layout.fillWidth: false
            Layout.fillHeight: true
            Layout.alignment: Qt.AlignVCenter

            // 与旧版 SpinBox 一致的紧凑箭头：未聚焦为 24×28 深色胶囊，
            // 聚焦后隐藏胶囊并使用中性灰箭头。
            Rectangle {
                anchors.centerIn: parent
                width: 24
                height: 28
                radius: Tokens.radiusLg
                color: input.activeFocus ? "transparent" : Tokens.spinArrowBg
                Behavior on color { ColorAnimation { duration: 120 } }
            }
            Item {
                anchors.centerIn: parent
                width: 24
                height: 28

                Item {
                    anchors.top: parent.top
                    width: parent.width
                    height: 14
                    Icon {
                        anchors.centerIn: parent
                        name: "chev-down"
                        rotation: 180
                        size: Tokens.iconSm
                        color: input.activeFocus ? Tokens.spinArrowFocusFg : Tokens.spinArrowFg
                    }
                    // 步进按钮：hover/pressed 反馈 + 无障碍名称（自绘热区需显式声明）
                    Rectangle {
                        anchors.fill: parent
                        radius: Tokens.radiusSm
                        color: upMouse.pressed ? Tokens.pressed
                             : (upMouse.containsMouse && root.editable ? Tokens.hover : "transparent")
                    }
                    MouseArea {
                        id: upMouse
                        objectName: "numberFieldUp"
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: root.editable
                        cursorShape: Qt.PointingHandCursor
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("增加")
                        onClicked: root.stepBy(1)
                    }
                }
                Item {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 14
                    Icon {
                        anchors.centerIn: parent
                        name: "chev-down"
                        size: Tokens.iconSm
                        color: input.activeFocus ? Tokens.spinArrowFocusFg : Tokens.spinArrowFg
                    }
                    Rectangle {
                        anchors.fill: parent
                        radius: Tokens.radiusSm
                        color: downMouse.pressed ? Tokens.pressed
                             : (downMouse.containsMouse && root.editable ? Tokens.hover : "transparent")
                    }
                    MouseArea {
                        id: downMouse
                        objectName: "numberFieldDown"
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: root.editable
                        cursorShape: Qt.PointingHandCursor
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("减少")
                        onClicked: root.stepBy(-1)
                    }
                }
            }
        }
    }

    IntValidator {
        id: intValidator
        bottom: Math.ceil(Math.min(root.from, root.to))
        top: Math.floor(Math.max(root.from, root.to))
    }
    DoubleValidator {
        id: dblValidator
        bottom: Math.min(root.from, root.to)
        top: Math.max(root.from, root.to)
        decimals: Math.max(0, root.decimals)
        notation: DoubleValidator.StandardNotation
    }
}
