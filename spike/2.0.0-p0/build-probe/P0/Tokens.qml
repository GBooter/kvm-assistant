// P0 令牌展示组件：验证 Tokens 随 uitokens + 亮/暗主题重绑（【方案】§2.4）。
// 真实产品用 QML 单例 Tokens.qml 读 roleColor；spike 用 contextProperty Tokens（UITokensBridge）。
import QtQuick 2.15
import org.deepin.dtk 1.0 as D

Item {
    id: root
    objectName: "tokensPreview"

    property alias dark: Tokens.dark

    Row {
        anchors.centerIn: parent
        spacing: 8

        Rectangle {
            objectName: "swatchText"
            width: 28; height: 28; radius: 6
            color: Tokens.textPrimary
            border.color: Tokens.brand; border.width: 1
        }
        Rectangle {
            objectName: "swatchBrand"
            width: 28; height: 28; radius: 6
            color: Tokens.brand
        }
        Rectangle {
            objectName: "swatchSurface"
            width: 28; height: 28; radius: 6
            color: Tokens.surface
            border.color: Tokens.textPrimary; border.width: 1
        }
        Rectangle {
            objectName: "swatchDanger"
            width: 28; height: 28; radius: 6
            color: Tokens.danger
        }
    }
}
