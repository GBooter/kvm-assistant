// 容量输入：数值输入框 + 紧随其后的单位下拉（MB / GB / TB），统一内存、磁盘与向导的容量编辑方式。
// value 始终以 baseUnit 为基准保存（内存为 MB、磁盘为 GB），单位切换只改变显示值，不改变实际容量。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "."

RowLayout {
    id: root
    objectName: "sizeField"
    property real value: 0
    property string baseUnit: "MB"       // "MB" 或 "GB"（二进制口径，1 GB = 1024 MB）
    property var units: ["MB", "GB"]
    property string unit: units.length > 0 ? units[0] : "MB"
    property real minimum: 0
    property real maximum: 100
    property real step: 1                // 以 baseUnit 计的最小步进
    property real quantum: 1             // 最终取值精度（以 baseUnit 计）
    property bool editable: true
    property string unitObjectName: "sizeUnitCombo"
    // 无障碍名称：单位下拉默认读作「单位」，调用方可按场景覆写（如「内存单位」）
    property string unitAccessibleName: ""
    signal valueModified(real value)

    spacing: 6

    function scaleOf(u) {
        if (u === "KB")
            return 1 / 1024;
        if (u === "GB")
            return 1024;
        if (u === "TB")
            return 1024 * 1024;
        return 1;                        // MB
    }
    readonly property real factor: {
        var s = root.scaleOf(root.unit);
        var b = root.scaleOf(root.baseUnit);
        return (s > 0 && b > 0) ? s / b : 1;
    }
    readonly property int displayDecimals: root.factor >= 1048576 ? 4
                                             : (root.factor >= 1024 ? 2 : 0)
    readonly property real displayMinimum: root.minimum / root.factor
    readonly property real displayMaximum: root.maximum / root.factor
    readonly property real displayStep: {
        var minStep = 1 / Math.pow(10, root.displayDecimals);
        return Math.max(root.step / root.factor, minStep);
    }
    function quantize(v) {
        var q = root.quantum > 0 ? root.quantum : 1;
        return Math.round(v / q) * q;
    }

    NumberField {
        id: number
        objectName: root.objectName === "sizeField" ? "sizeValue" : root.objectName + "Value"
        Layout.fillWidth: true
        Layout.preferredWidth: 160
        Layout.minimumWidth: 96
        Layout.preferredHeight: Tokens.controlHeightMd
        editable: root.editable
        from: root.displayMinimum
        to: root.displayMaximum
        stepSize: root.displayStep
        decimals: root.displayDecimals
        value: root.value / root.factor
        onValueModified: function(v) {
            var canonical = root.quantize(Math.max(root.minimum, Math.min(root.maximum,
                                                                           v * root.factor)));
            if (Math.abs(canonical - root.value) > 1e-9)
                root.valueModified(canonical);
        }
    }
    ComboBox {
        id: unitCombo
        objectName: root.unitObjectName
        Accessible.name: root.unitAccessibleName !== "" ? root.unitAccessibleName : qsTr("单位")
        Layout.preferredWidth: 78
        Layout.minimumWidth: 64
        Layout.preferredHeight: Tokens.controlHeightMd
        Layout.fillWidth: false
        model: root.units
        currentIndex: Math.max(0, root.units.indexOf(root.unit))
        enabled: root.editable
        opacity: root.editable ? 1.0 : Tokens.disabledOpacity
        onActivated: function(index) {
            if (index >= 0 && index < root.units.length)
                root.unit = root.units[index];
        }
    }
}
