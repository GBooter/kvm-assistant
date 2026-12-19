// P0 最小 QML demo：验证 DTK Declarative 六类关键控件可运行 + 亮暗切换 + 语言切换。
// 依据：实施计划 §7 第一步 1/2/3。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D

D.ApplicationWindow {
    id: root
    objectName: "rootWindow"
    visible: true
    width: 720
    height: 460
    title: qsTr("P0 QML/DTK 验证")

    // 验证 §7 第一步 1：D.TitleBar / D.Menu / D.Button / D.Switch / D.DialogWindow
    D.TitleBar {
        id: titleBar
        objectName: "titleBar"
        title: root.title
    }

    ColumnLayout {
        anchors.top: titleBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 24
        spacing: 14

        Text {
            objectName: "heading"
            text: qsTr("最小 QML / DTK 演示")
            color: Tokens.textPrimary
            font.pixelSize: 20
            font.bold: true
        }

        Text {
            objectName: "contrastLabel"
            text: qsTr("正文对比度：%1:1").arg(Tokens.contrast.toFixed(2))
            color: Tokens.textPrimary
        }

        RowLayout {
            spacing: 16

            D.Button {
                objectName: "menuButton"
                text: qsTr("文件")
                onClicked: fileMenu.open()
            }

            D.Switch {
                objectName: "themeSwitch"
                text: qsTr("暗色主题")
                checked: Tokens.dark
                onCheckedChanged: Tokens.dark = checked
            }

            D.Button {
                objectName: "langButton"
                text: qsTr("切换语言")
                onClicked: I18n.setLanguage(I18n.languageMode === "en_US" ? "zh_CN" : "en_US")
            }

            D.Button {
                objectName: "dialogButton"
                text: qsTr("打开对话框")
                onClicked: aboutDialog.open()
            }
        }

        Text {
            objectName: "statusText"
            text: qsTr("状态：就绪")
            color: Tokens.danger
        }

        Item { Layout.fillHeight: true }
    }

    D.Menu {
        id: fileMenu
        objectName: "fileMenu"
        D.MenuItem { objectName: "menuNew"; text: qsTr("新建虚拟机") }
        D.MenuItem { objectName: "menuOpen"; text: qsTr("打开虚拟机") }
    }

    D.DialogWindow {
        id: aboutDialog
        objectName: "aboutDialog"
        title: qsTr("关于")
        width: 320
        height: 180
    }
}
