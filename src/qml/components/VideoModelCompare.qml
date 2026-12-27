// 显卡型号对比卡片：带标题与提示的独立容器，内部一行一个型号，展示定位标签 + 特点说明。
// 选中项高亮且可直接点击切换，替代堆叠的 "?" 折叠说明。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

Card {
    id: root
    objectName: "videoModelCompare"
    property var options: []
    property string selectedValue: ""
    property bool compact: false
    // 嵌入外层虚线分组框时关闭自身卡片描边，避免框中框。
    property bool framed: true
    signal selected(string value)

    pad: root.compact ? 10 : 14
    surface: root.framed ? Tokens.surface : "transparent"
    borderColor: root.framed ? Tokens.surface3 : "transparent"
    implicitHeight: inner.implicitHeight + root.pad * 2

    ColumnLayout {
        id: inner
        anchors.fill: parent
        spacing: root.compact ? 6 : 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Text {
                text: qsTr("各型号特点对比")
                color: Tokens.textPrimary
                font.pixelSize: root.compact ? Tokens.fontSmall : Tokens.fontLabel
                font.bold: true
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Tokens.border
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: root.compact ? 3 : 4

            Repeater {
                model: root.options
                delegate: Rectangle {
                    objectName: "videoModelRow_" + (modelData.value || "")
                    Layout.fillWidth: true
                    implicitHeight: root.compact ? 34 : 40
                    radius: Tokens.radiusSm
                    property bool isSelected: modelData.value === root.selectedValue
                    color: isSelected ? Tokens.selectedBg : Tokens.surface2
                    border.color: isSelected ? Tokens.selectedBorder : Tokens.border
                    border.width: 1

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 8

                        Rectangle {
                            Layout.preferredWidth: 14
                            Layout.preferredHeight: 14
                            radius: height / 2
                            color: isSelected ? Tokens.brand : "transparent"
                            border.color: isSelected ? Tokens.brand : Tokens.borderStrong
                            border.width: 1
                            Rectangle {
                                anchors.centerIn: parent
                                width: 6; height: 6; radius: height / 2
                                color: Tokens.inverseText
                                visible: isSelected
                            }
                        }

                        Text {
                            text: modelData.label || ""
                            color: Tokens.textPrimary
                            font.pixelSize: root.compact ? Tokens.fontSmall : Tokens.fontLabel
                            font.bold: isSelected
                            Layout.preferredWidth: 96
                            elide: Text.ElideRight
                        }

                        Rectangle {
                            visible: (modelData.tag || "") !== ""
                            Layout.preferredHeight: 18
                            Layout.preferredWidth: Math.min(tagText.implicitWidth, 92) + 12
                            radius: Tokens.radiusSm
                            color: isSelected ? Tokens.brandWeak : Tokens.hover
                            Text {
                                id: tagText
                                anchors.centerIn: parent
                                width: Math.min(implicitWidth, 92)
                                elide: Text.ElideRight
                                text: modelData.tag || ""
                                color: isSelected ? Tokens.brandText : Tokens.textSecondary
                                font.pixelSize: Tokens.fontCaption
                            }
                        }

                        Text {
                            text: modelData.description || ""
                            color: Tokens.textSecondary
                            font.pixelSize: root.compact ? Tokens.fontCaption : Tokens.fontSmall
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                    }

                    // 整行都可点击选择：覆盖从左到右的全部区域，不再只让说明文字可点。
                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.selected(modelData.value)
                    }
                }
            }
        }
    }
}
