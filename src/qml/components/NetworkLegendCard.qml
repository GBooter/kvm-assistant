// 上网方式说明卡（纯科普，轻层级，不承载操作）
// 用于「设置 › 网络适配器」底部说明区：解释 NAT / 仅主机 / 桥接分别是什么意思。
// 视觉刻意退后（surface2 浅底 + 细边），不与上方网卡操作区抢焦点。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

Rectangle {
    id: lc
    property string icon: "net"
    property string title: ""
    property string tech: ""
    property string desc: ""
    property string usage: ""
    property bool disabled: false

    implicitHeight: legendCol.implicitHeight + Tokens.spacing(3) * 2
    Layout.fillWidth: true
    Layout.minimumWidth: 150
    radius: Tokens.radiusMd
    color: Tokens.surface2
    border.color: Tokens.border
    border.width: 1
    opacity: lc.disabled ? 0.7 : 1.0

    ColumnLayout {
        id: legendCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Tokens.spacing(3)
        spacing: Tokens.spacing(1)

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(1)
            Rectangle {
                width: 24; height: 24
                radius: Tokens.radiusSm
                color: Tokens.surface
                border.color: Tokens.border
                border.width: 1
                Icon {
                    anchors.centerIn: parent
                    name: lc.icon
                    size: Tokens.iconMd
                    color: Tokens.textSecondary
                }
            }
            Text {
                text: lc.title
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontLabel
                font.bold: true
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            Text {
                text: lc.tech
                color: Tokens.textTertiary
                font.pixelSize: Tokens.fontCaption
            }
        }
        Text {
            Layout.fillWidth: true
            text: lc.desc
            color: Tokens.textSecondary
            font.pixelSize: Tokens.fontCaption
            wrapMode: Text.Wrap
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 18
            radius: Tokens.radiusSm
            color: lc.disabled ? Tokens.hover : Tokens.brandWeak
            Text {
                anchors.centerIn: parent
                text: lc.usage
                color: lc.disabled ? Tokens.textTertiary : Tokens.brandText
                font.pixelSize: Tokens.fontCaption
            }
        }
    }
}
