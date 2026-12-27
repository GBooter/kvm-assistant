// CD/DVD 页来源入口卡：ISO 镜像库（应用内）/ 浏览本地文件（deepin 文件管理器）。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

Rectangle {
    id: root
    property string iconName: ""
    property string title: ""
    property string description: ""
    property string badgeText: ""
    property string actionIcon: "chev"
    signal clicked()

    implicitHeight: cardContent.implicitHeight + 24
    radius: Tokens.radiusLg
    color: !enabled ? Tokens.surface
         : (mouse.pressed ? Tokens.pressed
            : (mouse.containsMouse ? Tokens.surface2 : Tokens.surface))
    border.width: 1
    border.color: mouse.containsMouse && enabled ? Tokens.brand : Tokens.border
    opacity: enabled ? 1.0 : Tokens.disabledOpacity

    activeFocusOnTab: enabled
    Accessible.role: Accessible.Button
    Accessible.name: title
    Accessible.description: description
    Keys.onReturnPressed: if (root.enabled) root.clicked()
    Keys.onEnterPressed: if (root.enabled) root.clicked()
    Keys.onSpacePressed: if (root.enabled) root.clicked()

    RowLayout {
        id: cardContent
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 12
        anchors.rightMargin: 11
        spacing: 10

        Rectangle {
            Layout.preferredWidth: 38
            Layout.preferredHeight: 38
            Layout.alignment: Qt.AlignVCenter
            radius: Tokens.radiusMd
            color: mouse.containsMouse && root.enabled ? Tokens.brand : Tokens.brandWeak
            border.width: 1
            border.color: mouse.containsMouse && root.enabled ? Tokens.brand : Tokens.brandWeak
            Icon {
                anchors.centerIn: parent
                name: root.iconName
                size: Tokens.iconXl
                color: mouse.containsMouse && root.enabled ? Tokens.inverseText : Tokens.brand
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 2

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Text {
                    Layout.fillWidth: true
                    text: root.title
                    color: Tokens.textPrimary
                    font.pixelSize: Tokens.fontLabel
                    font.bold: true
                    elide: Text.ElideRight
                }
                Rectangle {
                    visible: root.badgeText !== ""
                    Layout.preferredWidth: badgeLabel.implicitWidth + 12
                    Layout.preferredHeight: 18
                    radius: Tokens.radiusSm
                    color: Tokens.brandWeak
                    border.width: 1
                    border.color: Tokens.brandWeak
                    Text {
                        id: badgeLabel
                        anchors.centerIn: parent
                        text: root.badgeText
                        color: Tokens.brandText
                        font.pixelSize: Tokens.fontCaption
                        font.bold: true
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                text: root.description
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontCaption
                elide: Text.ElideRight
                wrapMode: Text.NoWrap
            }
        }

        Rectangle {
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
            Layout.alignment: Qt.AlignVCenter
            radius: 13
            color: mouse.containsMouse && root.enabled ? Tokens.brand : Tokens.surface2
            border.width: 1
            border.color: mouse.containsMouse && root.enabled ? Tokens.brand : Tokens.border
            Icon {
                anchors.centerIn: parent
                name: root.actionIcon
                size: Tokens.iconMd
                color: mouse.containsMouse && root.enabled ? Tokens.inverseText : Tokens.textTertiary
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: -Tokens.focusRingWidth
        radius: root.radius + Tokens.focusRingWidth
        color: "transparent"
        border.width: Tokens.focusRingWidth
        border.color: Tokens.focusRing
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
}
