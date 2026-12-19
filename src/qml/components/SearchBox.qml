// 搜索框：D.LineEdit + 前置搜索图标 + 原生占位文案（【方案】§5 SearchBox，库搜索）
// 不用 D.SearchEdit：其内部 centerIndicator 行在窄侧栏中按 0 宽居中布局，会溢出错位，
// 且其内部文案 qsTr("Search") 按系统 locale 解析，英文界面下会显示成「搜索」。
import QtQuick 2.15
import org.deepin.dtk 1.0 as D

D.LineEdit {
    id: root
    objectName: "searchBox"
    property string placeholder: qsTr("搜索虚拟机…")
    placeholderText: root.placeholder
    leftPadding: 32

    D.DciIcon {
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        name: "action_search"
        sourceSize.width: 16
        sourceSize.height: 16
        palette: D.DTK.makeIconPalette(root.palette)
    }
}
