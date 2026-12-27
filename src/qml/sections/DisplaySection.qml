// 设置 › 硬件 › 显示（独立 ScrollView，【方案】§7.3-6）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Shapes 1.15
import "../dtk" as D
import "../components"

ScrollView {
    id: root
    objectName: "displaySectionScroll"
    readonly property var videoOptions: {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        return ConfigCtl ? ConfigCtl.videoModelOptions : []
    }
    contentWidth: availableWidth
    clip: true

    ColumnLayout {
        width: root.availableWidth
        spacing: Tokens.spacing(3)

        PageHeader {
            title: qsTr("显示")
            subtitle: qsTr("选择显卡型号；冷修改保存后需重启虚拟机生效。")
        }

        SectionTitle { text: qsTr("显卡") }

        // 虚线框把「显卡型号选择 + 型号说明对比」归为同一个视觉分组。
        Item {
            id: videoGroup
            objectName: "videoModelGroup"
            Layout.fillWidth: true
            implicitHeight: videoGroupContent.implicitHeight + 28

            Shape {
                anchors.fill: parent
                layer.enabled: true
                layer.samples: 4
                ShapePath {
                    fillColor: "transparent"
                    strokeColor: Tokens.borderStrong
                    strokeWidth: 1
                    strokeStyle: ShapePath.DashLine
                    dashPattern: [4, 4]
                    startX: 10; startY: 1
                    PathLine { x: videoGroup.width - 10; y: 1 }
                    PathArc { x: videoGroup.width - 1; y: 10; radiusX: 10; radiusY: 10 }
                    PathLine { x: videoGroup.width - 1; y: videoGroup.height - 10 }
                    PathArc { x: videoGroup.width - 10; y: videoGroup.height - 1; radiusX: 10; radiusY: 10 }
                    PathLine { x: 10; y: videoGroup.height - 1 }
                    PathArc { x: 1; y: videoGroup.height - 10; radiusX: 10; radiusY: 10 }
                    PathLine { x: 1; y: 10 }
                    PathArc { x: 10; y: 1; radiusX: 10; radiusY: 10 }
                }
            }

            ColumnLayout {
                id: videoGroupContent
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                anchors.topMargin: 14
                spacing: Tokens.spacing(2)

                FormGrid {
                    FieldRow {
                        label: qsTr("显卡型号")
                        ComboBox {
                            id: videoModelCombo
                            objectName: "videoModelCombo"
                            Accessible.name: qsTr("显卡型号")
                            Layout.fillWidth: true
                            Layout.preferredWidth: 240
                            Layout.minimumWidth: 160
                            Layout.maximumWidth: 360
                            model: root.videoOptions
                            textRole: "label"
                            valueRole: "value"
                            currentIndex: {
                                if (!ConfigCtl)
                                    return 0
                                var options = root.videoOptions
                                for (var i = 0; i < options.length; ++i) {
                                    if (options[i].value === ConfigCtl.pendingVideo)
                                        return i
                                }
                                return 0
                            }
                            onActivated: function(index) {
                                var options = root.videoOptions
                                if (ConfigCtl && index >= 0 && index < options.length)
                                    ConfigCtl.setPendingVideo(options[index].value)
                            }
                        }
                    }
                }

                VideoModelCompare {
                    objectName: "displayVideoCompare"
                    Layout.fillWidth: true
                    framed: false
                    pad: 0
                    options: root.videoOptions
                    selectedValue: ConfigCtl ? ConfigCtl.pendingVideo : ""
                    onSelected: function(value) {
                        if (ConfigCtl)
                            ConfigCtl.setPendingVideo(value)
                    }
                }
            }
        }

        FormGrid {
            FieldRow {
                label: qsTr("SPICE")
                Text {
                    objectName: "displaySpiceText"
                    color: Tokens.textPrimary
                    font.pixelSize: Tokens.fontLabel
                    text: {
                        if (!ConfigCtl || !ConfigCtl.loaded)
                            return "-"
                        var d = ConfigCtl.detail
                        if (!d.spice)
                            return qsTr("未启用")
                        return (d.spiceListen || "127.0.0.1") + ":" + d.spicePort
                    }
                }
            }
            FieldRow {
                label: qsTr("缩放")
                Text {
                    color: Tokens.textSecondary
                    font.pixelSize: Tokens.fontSmall
                    text: qsTr("控制台按窗口自适应缩放；可在 查看 菜单调整适应窗口/全屏。")
                }
            }
        }

        CollapsibleHelp {
            objectName: "displayGuestToolsHelp"
            expanded: true
            text: qsTr("剪贴板、自动分辨率与声音需要 guest 内安装 vdagent（Linux）或 virtio-win 工具（Windows）；宿主侧通道已在模板中内置。")
            Layout.fillWidth: true
        }
    }
}
