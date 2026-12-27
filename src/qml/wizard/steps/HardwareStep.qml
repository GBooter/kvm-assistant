// 新建向导第 5 步：硬件（CPU / 内存 / 磁盘 / 网络 / 显示；高级项仅自定义配置显示）（设计图场景 7-5）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../../dtk" as D
import "../../components"

Item {
    id: root
    objectName: "wizardHardwareStep"

    readonly property var videoOptions: {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        return [
            { value: "qxl",    label: qsTr("QXL"),         tag: qsTr("推荐"),     description: qsTr("SPICE 默认，支持动态分辨率与多屏") },
            { value: "virtio", label: qsTr("Virtio"),      tag: qsTr("高性能"),   description: qsTr("性能较好，需客户机安装 virtio 显卡驱动") },
            { value: "vga",    label: qsTr("标准 VGA"),    tag: qsTr("通用兼容"), description: qsTr("兼容性最好，不支持动态分辨率") },
            { value: "cirrus", label: qsTr("Cirrus"),      tag: qsTr("旧版兼容"), description: qsTr("传统兼容型号，仅用于旧版系统") },
            { value: "vmvga",  label: qsTr("VMware SVGA"), tag: qsTr("升级可见"), description: qsTr("升级时仍显示文本控制台；KVM 下仅支持放大分辨率，缩小受限，建议改用 QXL/Virtio") }
        ]
    }
    readonly property var videoModels: {
        var out = []
        for (var i = 0; i < videoOptions.length; ++i)
            out.push(videoOptions[i].value)
        return out
    }
    readonly property bool memoryInGb: (typeof WizardCtl !== "undefined" && WizardCtl)
                                       ? WizardCtl.memoryUnit === "GB" : false
    readonly property var memoryUnits: {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        return [qsTr("MB"), qsTr("GB")]
    }
    readonly property var networkChoices: {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        var list = (typeof WizardCtl !== "undefined" && WizardCtl) ? WizardCtl.networks : [];
        var out = [];
        for (var i = 0; i < list.length; ++i) {
            var name = list[i].name || "";
            var label = name;
            if (list[i].kind === "nat" || name === "default")
                label = qsTr("default（NAT）");
            else if (list[i].kind === "hostonly" || name === "hostonly0")
                label = qsTr("hostonly0（仅主机）");
            else if (list[i].kind === "private")
                label = qsTr("私有网络 %1（%2）").arg(name).arg(list[i].cidr || "");
            if (list[i].active === false)
                label += qsTr("（未激活）");
            out.push({ name: name, label: label });
        }
        return out;
    }
    readonly property int networkIndex: {
        if (typeof WizardCtl === "undefined" || !WizardCtl)
            return 0;
        var choices = root.networkChoices;
        for (var i = 0; i < choices.length; ++i) {
            if (choices[i].name === WizardCtl.network)
                return i;
        }
        return 0;
    }

    function videoIndex() {
        if (typeof WizardCtl === "undefined" || !WizardCtl)
            return 0;
        var idx = root.videoModels.indexOf(WizardCtl.videoModel);
        return idx >= 0 ? idx : 0;
    }
    function memoryDisplayValue() {
        if (typeof WizardCtl === "undefined" || !WizardCtl)
            return 0;
        if (root.memoryInGb)
            return Math.round(WizardCtl.memoryMiB / 1024 * 100) / 100;
        return WizardCtl.memoryMiB;
    }
    function memoryMinDisplay() {
        var minMiB = (typeof WizardCtl !== "undefined" && WizardCtl) ? WizardCtl.memoryMinMiB : 512;
        return root.memoryInGb ? Math.round(minMiB / 1024 * 100) / 100 : minMiB;
    }
    function memoryMaxDisplay() {
        var maxMiB = (typeof WizardCtl !== "undefined" && WizardCtl) ? WizardCtl.memoryMaxMiB : 4096;
        return root.memoryInGb ? Math.round(maxMiB / 1024 * 100) / 100 : maxMiB;
    }

    ScrollView {
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: Tokens.spacing(3)

            RowLayout {
                Layout.fillWidth: true
                spacing: Tokens.spacing(2)
                Text {
                    text: qsTr("硬件")
                    color: Tokens.textPrimary
                    font.pixelSize: Tokens.fontSubtitle
                    font.bold: true
                    Layout.fillWidth: true
                }
                Text {
                    objectName: "wizardHostText"
                    text: WizardCtl ? WizardCtl.hostText : ""
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontSmall
                }
            }

            FormGrid {
                Layout.fillWidth: true
                FieldRow {
                    label: qsTr("CPU")
                    RowLayout {
                        spacing: Tokens.spacing(2)
                        NumberField {
                            objectName: "wizardVcpu"
                            Layout.fillWidth: true
                            Layout.preferredWidth: 220
                            Layout.minimumWidth: 110
                            Layout.maximumWidth: 280
                            from: WizardCtl ? WizardCtl.vcpuMin : 1
                            to: WizardCtl ? WizardCtl.vcpuMax : 4
                            stepSize: 1
                            decimals: 0
                            value: WizardCtl ? WizardCtl.vcpu : 2
                            onValueModified: function(v) {
                                if (WizardCtl)
                                    WizardCtl.vcpu = Math.round(v);
                            }
                        }
                        Text {
                            text: qsTr("核")
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontSmall
                        }
                    }
                }
                FieldRow {
                    label: qsTr("内存")
                    RowLayout {
                        spacing: Tokens.spacing(2)
                        NumberField {
                            id: memField
                            objectName: "wizardMemory"
                            Layout.fillWidth: true
                            Layout.preferredWidth: 220
                            Layout.minimumWidth: 110
                            Layout.maximumWidth: 280
                            from: root.memoryMinDisplay()
                            to: root.memoryMaxDisplay()
                            stepSize: root.memoryInGb ? 0.5 : 256
                            decimals: root.memoryInGb ? 2 : 0
                            value: root.memoryDisplayValue()
                            onValueModified: function(v) {
                                if (!WizardCtl)
                                    return;
                                WizardCtl.memoryMiB = root.memoryInGb
                                        ? Math.round(v * 1024) : Math.round(v);
                            }
                        }
                        ComboBox {
                            id: memUnitCombo
                            objectName: "wizardMemoryUnit"
                            Accessible.name: qsTr("内存单位")
                            Layout.preferredWidth: 92
                            Layout.minimumWidth: 76
                            Layout.fillWidth: false
                            model: root.memoryUnits
                            currentIndex: root.memoryInGb ? 1 : 0
                            onActivated: function(index) {
                                if (WizardCtl)
                                    WizardCtl.memoryUnit = index === 1 ? "GB" : "MiB";
                            }
                        }
                        Text {
                            objectName: "wizardMemoryEquivalent"
                            visible: root.memoryInGb
                            text: (typeof WizardCtl !== "undefined" && WizardCtl)
                                  ? qsTr("= %1 MB").arg(WizardCtl.memoryMiB) : ""
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontSmall
                        }
                    }
                }
                FieldRow {
                    label: qsTr("磁盘")
                    RowLayout {
                        spacing: Tokens.spacing(2)
                        SizeField {
                            objectName: "wizardDisk"
                            unitObjectName: "wizardDiskUnit"
                            Layout.fillWidth: true
                            Layout.preferredWidth: 300
                            Layout.minimumWidth: 180
                            Layout.maximumWidth: 360
                            baseUnit: "GB"
                            units: ["MB", "GB", "TB"]
                            minimum: WizardCtl ? WizardCtl.diskMinGiB : 1
                            maximum: 4096
                            step: 1
                            quantum: 1
                            value: WizardCtl ? WizardCtl.diskGiB : 64
                            onValueModified: function(v) {
                                if (WizardCtl)
                                    WizardCtl.diskGiB = Math.round(v);
                            }
                        }
                    }
                }
                FieldRow {
                    label: qsTr("网络")
                    ComboBox {
                        objectName: "wizardNetwork"
                        Accessible.name: qsTr("网络")
                        Layout.fillWidth: true
                        model: root.networkChoices
                        textRole: "label"
                        currentIndex: root.networkIndex
                        onActivated: function(index) {
                            var choices = root.networkChoices;
                            if (WizardCtl && index >= 0 && index < choices.length)
                                WizardCtl.network = choices[index].name;
                        }
                    }
                    Text {
                        objectName: "wizardNetworkHint"
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: (typeof WizardCtl !== "undefined" && WizardCtl)
                              ? WizardCtl.networkHint : ""
                        color: Tokens.warning
                        font.pixelSize: Tokens.fontSmall
                        wrapMode: Text.Wrap
                    }
                }
                FieldRow {
                    label: qsTr("显示")
                    visible: WizardCtl ? WizardCtl.configType === "custom" : false
                    ComboBox {
                        id: wizardVideo
                        objectName: "wizardVideo"
                        Accessible.name: qsTr("显示")
                        Layout.fillWidth: true
                        model: root.videoOptions
                        textRole: "label"
                        valueRole: "value"
                        currentIndex: root.videoIndex()
                        onActivated: function(index) {
                            if (WizardCtl && index >= 0 && index < root.videoOptions.length)
                                WizardCtl.videoModel = root.videoOptions[index].value;
                        }
                    }
                }
                VideoModelCompare {
                    objectName: "wizardVideoCompare"
                    visible: WizardCtl ? WizardCtl.configType === "custom" : false
                    Layout.fillWidth: true
                    Layout.leftMargin: 100 + Tokens.spacing(2)
                    compact: true
                    options: root.videoOptions
                    selectedValue: WizardCtl ? WizardCtl.videoModel : "qxl"
                    onSelected: function(value) {
                        if (WizardCtl)
                            WizardCtl.videoModel = value
                    }
                }
            }

            CollapsibleHelp {
                Layout.fillWidth: true
                text: qsTr("CPU 与内存范围按宿主资源与所选系统自动限制（Windows 98/XP/11 有额外下限/上限）；网络可选本机已定义的虚拟网络，显卡在自定义配置中可选。")
            }
            Item { Layout.fillHeight: true }
        }
    }
}
