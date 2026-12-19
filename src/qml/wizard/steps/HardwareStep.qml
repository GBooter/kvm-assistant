// 新建向导第 5 步：硬件（CPU / 内存 / 磁盘 / 网络 / 显示；高级项仅自定义配置显示）（设计图场景 7-5）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../../components"

Item {
    id: root
    objectName: "wizardHardwareStep"

    readonly property var videoModels: ["qxl", "vga", "virtio", "cirrus"]
    function videoIndex() {
        if (typeof WizardCtl === "undefined" || !WizardCtl)
            return 0;
        var idx = root.videoModels.indexOf(WizardCtl.videoModel);
        return idx >= 0 ? idx : 0;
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
                    font.pixelSize: 16
                    font.bold: true
                    Layout.fillWidth: true
                }
                Text {
                    objectName: "wizardHostText"
                    text: WizardCtl ? WizardCtl.hostText : ""
                    color: Tokens.textSecondary
                    font.pixelSize: 12
                }
            }

            FormGrid {
                Layout.fillWidth: true
                FieldRow {
                    label: qsTr("CPU")
                    RowLayout {
                        spacing: Tokens.spacing(2)
                        SpinBox {
                            id: vcpuSpin
                            objectName: "wizardVcpu"
                            from: WizardCtl ? WizardCtl.vcpuMin : 1
                            to: WizardCtl ? WizardCtl.vcpuMax : 4
                            value: WizardCtl ? WizardCtl.vcpu : 2
                            onValueModified: {
                                if (!WizardCtl)
                                    return;
                                WizardCtl.vcpu = value;
                                vcpuSpin.value = Qt.binding(function() {
                                    return WizardCtl.vcpu;
                                });
                            }
                        }
                        Text {
                            text: qsTr("核")
                            color: Tokens.textSecondary
                            font.pixelSize: 12
                        }
                    }
                }
                FieldRow {
                    label: qsTr("内存")
                    RowLayout {
                        spacing: Tokens.spacing(2)
                        SpinBox {
                            id: memSpin
                            objectName: "wizardMemory"
                            from: WizardCtl ? WizardCtl.memoryMinMiB : 512
                            to: WizardCtl ? WizardCtl.memoryMaxMiB : 4096
                            stepSize: 256
                            value: WizardCtl ? WizardCtl.memoryMiB : 2048
                            onValueModified: {
                                if (!WizardCtl)
                                    return;
                                WizardCtl.memoryMiB = value;
                                memSpin.value = Qt.binding(function() {
                                    return WizardCtl.memoryMiB;
                                });
                            }
                        }
                        Text {
                            text: qsTr("MiB")
                            color: Tokens.textSecondary
                            font.pixelSize: 12
                        }
                    }
                }
                FieldRow {
                    label: qsTr("磁盘")
                    RowLayout {
                        spacing: Tokens.spacing(2)
                        SpinBox {
                            id: diskSpin
                            objectName: "wizardDisk"
                            from: WizardCtl ? WizardCtl.diskMinGiB : 1
                            to: 4096
                            value: WizardCtl ? WizardCtl.diskGiB : 30
                            onValueModified: {
                                if (!WizardCtl)
                                    return;
                                WizardCtl.diskGiB = value;
                                diskSpin.value = Qt.binding(function() {
                                    return WizardCtl.diskGiB;
                                });
                            }
                        }
                        Text {
                            text: qsTr("GiB")
                            color: Tokens.textSecondary
                            font.pixelSize: 12
                        }
                    }
                }
                FieldRow {
                    label: qsTr("网络")
                    Text {
                        objectName: "wizardNetworkText"
                        text: qsTr("default（NAT）")
                        color: Tokens.textPrimary
                        font.pixelSize: 13
                    }
                }
                FieldRow {
                    label: qsTr("显示")
                    visible: WizardCtl ? WizardCtl.configType === "custom" : false
                    ComboBox {
                        objectName: "wizardVideo"
                        Layout.fillWidth: true
                        model: root.videoModels
                        currentIndex: root.videoIndex()
                        onActivated: function(index) {
                            if (WizardCtl)
                                WizardCtl.videoModel = model[index];
                        }
                    }
                }
            }

            CollapsibleHelp {
                Layout.fillWidth: true
                text: qsTr("CPU 与内存范围按宿主资源与所选系统自动限制（Windows 98/XP/11 有额外下限/上限）；典型配置固定使用默认网络与显卡。")
            }
            Item { Layout.fillHeight: true }
        }
    }
}
