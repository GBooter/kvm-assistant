// 扫描目录行（首选项 ISO 库与下载 / 镜像库「扫描目录」弹层共用）
// 结构：状态图标 + 路径 + 实时徽标（N 个 ISO / 目录不存在 / 扫描中）+ 更换… / 移除。
// 数据来源：IsoCtl.scanDirStatus（与镜像库实际扫描结果一致，不再由前端猜测）。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "."

Rectangle {
    id: root
    property string path: ""
    property bool dirExists: true
    property int isoCount: 0
    property bool statusKnown: true
    property bool showNote: true
    property bool compact: false
    property bool actionsEnabled: true
    property string replaceObjectName: ""
    property string removeObjectName: ""
    signal replaceRequested()
    signal removeRequested()

    function shortPath(p) {
        var s = String(p || "")
        if (s === "/home/Nano")
            return "主目录"
        return s.replace(/^\/home\/[^\/]+/, "~")
    }

    readonly property string badgeText: {
        if (!root.statusKnown)
            return qsTr("扫描中…")
        if (!root.dirExists)
            return qsTr("目录不存在")
        return qsTr("%1 个 ISO").arg(root.isoCount)
    }
    readonly property string noteText: {
        if (!root.statusKnown)
            return ""
        if (!root.dirExists)
            return qsTr("不会扫描")
        return root.isoCount > 0 ? qsTr("第一层 · 已扫描") : qsTr("目录为空")
    }
    readonly property color badgeBg: {
        if (!root.statusKnown || !root.dirExists)
            return Tokens.warningBg
        return root.isoCount > 0 ? Tokens.successBg : Tokens.surface2
    }
    readonly property color badgeFg: {
        if (!root.statusKnown)
            return Tokens.textTertiary
        if (!root.dirExists)
            return Tokens.warning
        return root.isoCount > 0 ? Tokens.success : Tokens.textSecondary
    }
    readonly property color badgeBorder: {
        if (!root.statusKnown)
            return Tokens.border
        if (!root.dirExists)
            return Tokens.warning
        return root.isoCount > 0 ? Tokens.success : Tokens.border
    }

    Layout.fillWidth: true
    implicitHeight: row.implicitHeight + (root.compact ? 14 : 18)
    radius: Tokens.radiusMd
    color: root.dirExists ? Tokens.surface : Tokens.warningBg
    border.width: 1
    border.color: root.dirExists ? Tokens.border : Tokens.warning

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.leftMargin: root.compact ? 8 : 10
        anchors.rightMargin: root.compact ? 8 : 10
        anchors.topMargin: root.compact ? 7 : 9
        anchors.bottomMargin: root.compact ? 7 : 9
        spacing: root.compact ? 8 : 10

        Rectangle {
            Layout.preferredWidth: root.compact ? 28 : 34
            Layout.preferredHeight: root.compact ? 28 : 34
            Layout.alignment: Qt.AlignVCenter
            radius: Tokens.radiusSm
            color: root.dirExists ? Tokens.surface2 : Tokens.warningBg
            border.width: 1
            border.color: root.dirExists ? Tokens.border : Tokens.warning
            Icon {
                anchors.centerIn: parent
                name: root.dirExists ? "folder" : "warn"
                size: root.compact ? Tokens.iconMd : Tokens.iconLg
                color: root.dirExists ? Tokens.brand : Tokens.warning
                Accessible.ignored: true
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 3

            Text {
                Layout.fillWidth: true
                text: root.path
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontSmall
                font.bold: true
                font.family: Tokens.monoFamily
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                maximumLineCount: 2
                elide: Text.ElideRight
                Accessible.role: Accessible.StaticText
                Accessible.name: root.path
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Rectangle {
                    implicitWidth: badgeLabel.implicitWidth + 12
                    implicitHeight: 20
                    radius: Tokens.radiusSm
                    color: root.badgeBg
                    border.width: 1
                    border.color: root.badgeBorder
                    Text {
                        id: badgeLabel
                        anchors.centerIn: parent
                        text: root.badgeText
                        color: root.badgeFg
                        font.pixelSize: Tokens.fontCaption
                        font.bold: true
                    }
                }
                Text {
                    visible: root.showNote && root.noteText !== ""
                    Layout.fillWidth: true
                    text: root.noteText
                    color: Tokens.textTertiary
                    font.pixelSize: Tokens.fontCaption
                    elide: Text.ElideRight
                }
            }
        }

        RowLayout {
            Layout.alignment: Qt.AlignVCenter
            spacing: 3
            D.Button {
                objectName: root.replaceObjectName
                text: qsTr("更换…")
                height: Tokens.controlHeightSm
                leftPadding: 9
                rightPadding: 9
                enabled: root.actionsEnabled
                onClicked: root.replaceRequested()
            }
            D.Button {
                objectName: root.removeObjectName
                flat: true
                iconName: "trash"
                iconSize: Tokens.iconMd
                height: Tokens.controlHeightSm
                leftPadding: 6
                rightPadding: 6
                enabled: root.actionsEnabled
                Accessible.name: qsTr("移除目录")
                onClicked: root.removeRequested()
            }
        }
    }
}
