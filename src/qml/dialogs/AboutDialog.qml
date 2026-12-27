// 关于对话框（帮助 › 关于；【分配】§2.1/§3.11）：应用图标、名称、版本、简介、
// 作者、许可证与可点击主页（2.0.20 重设计：图标主视觉 + 版本徽标 + 信息卡片）。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

D.DialogWindow {
    id: root
    objectName: "aboutDialog"
    visible: false
    title: qsTr("关于 KVM 助手")
    width: Math.min(520, Math.max(400, Screen.width - 48))
    height: Math.min(440, Math.max(400, Screen.height - 48))
    minimumWidth: 400
    minimumHeight: 400
    modality: Qt.ApplicationModal

    function open() { visible = true }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 24
        anchors.rightMargin: 24
        anchors.topMargin: 20
        anchors.bottomMargin: 24
        spacing: 0

        // 顶部主视觉：图标底座 + 应用名 / 版本徽标 / 简介；背景为活动色柔和渐变。
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(96, heroRow.implicitHeight)

            Rectangle {
                anchors.fill: parent
                anchors.leftMargin: -8
                anchors.rightMargin: -8
                anchors.topMargin: -2
                anchors.bottomMargin: -4
                radius: Tokens.radiusXl + 4
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Tokens.alphaColor(Tokens.brand, Tokens.dark ? 0.15 : 0.09) }
                    GradientStop { position: 0.55; color: Tokens.alphaColor(Tokens.brand, Tokens.dark ? 0.06 : 0.03) }
                    GradientStop { position: 1.0; color: Tokens.alphaColor(Tokens.brand, 0.0) }
                }
            }

            RowLayout {
                id: heroRow
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: 20

                Rectangle {
                    Layout.preferredWidth: 96
                    Layout.preferredHeight: 96
                    Layout.alignment: Qt.AlignVCenter
                    radius: 24
                    border.width: 1
                    border.color: Tokens.alphaColor(Tokens.brand, Tokens.dark ? 0.26 : 0.20)
                    gradient: Gradient {
                        GradientStop {
                            position: 0.0
                            color: Tokens.dark ? Tokens.mixColor(Tokens.surface, Tokens.inverseText, 0.10)
                                               : Tokens.surface
                        }
                        GradientStop {
                            position: 1.0
                            color: Tokens.dark ? Tokens.mixColor(Tokens.windowBg, Tokens.surface, 0.35)
                                               : Tokens.mixColor(Tokens.surface, Tokens.brand, 0.12)
                        }
                    }

                    Image {
                        anchors.centerIn: parent
                        width: 84
                        height: 84
                        source: "../assets/app-icon.png"
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        mipmap: true
                        cache: true
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Text {
                            objectName: "aboutTitle"
                            text: qsTr("KVM 助手")
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fs(22)
                            font.bold: true
                        }

                        Rectangle {
                            Layout.alignment: Qt.AlignVCenter
                            Layout.preferredWidth: versionText.implicitWidth + 18
                            Layout.preferredHeight: 22
                            radius: height / 2
                            color: Tokens.alphaColor(Tokens.brand, Tokens.dark ? 0.16 : 0.10)
                            border.width: 1
                            border.color: Tokens.alphaColor(Tokens.brand, Tokens.dark ? 0.36 : 0.24)

                            Text {
                                id: versionText
                                objectName: "aboutVersion"
                                anchors.centerIn: parent
                                // 版本单一来源：CMakeLists.txt VERSION → APP_VERSION → setApplicationVersion。
                                text: qsTr("版本 %1").arg(Qt.application.version || "—")
                                color: Tokens.brandText
                                font.pixelSize: Tokens.fontSmall
                                font.bold: true
                            }
                        }

                        Item { Layout.fillWidth: true }
                    }

                    Text {
                        objectName: "aboutDescription"
                        Layout.fillWidth: true
                        text: qsTr("deepin 上的 KVM 虚拟机助手：环境检查、虚拟机生命周期管理、向导安装、存储池与 ISO 镜像管理。")
                        color: Tokens.textSecondary
                        font.pixelSize: Tokens.fontLabel
                        lineHeight: 1.55
                        wrapMode: Text.Wrap
                    }
                }
            }
        }

        // 信息卡片：作者 / 许可证 / 可点击主页。
        Rectangle {
            Layout.fillWidth: true
            Layout.topMargin: 18
            implicitHeight: infoColumn.implicitHeight + 8
            radius: Tokens.radiusLg
            color: Tokens.surface
            border.color: Tokens.border
            border.width: 1

            ColumnLayout {
                id: infoColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                anchors.topMargin: 4
                anchors.bottomMargin: 4
                spacing: 0

                Item {
                    Layout.fillWidth: true
                    implicitHeight: Math.max(46, authorRow.implicitHeight + 16)

                    RowLayout {
                        id: authorRow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 12

                        Rectangle {
                            Layout.preferredWidth: 26
                            Layout.preferredHeight: 26
                            Layout.alignment: Qt.AlignVCenter
                            radius: Tokens.radiusMd
                            color: Tokens.alphaColor(Tokens.brand, Tokens.dark ? 0.16 : 0.10)
                            Icon {
                                anchors.centerIn: parent
                                name: "user"
                                size: Tokens.iconMd
                                color: Tokens.brandText
                            }
                        }
                        Text {
                            Layout.preferredWidth: 64
                            text: qsTr("作者")
                            color: Tokens.textTertiary
                            font.pixelSize: Tokens.fontSmall
                            elide: Text.ElideRight
                        }
                        Text {
                            objectName: "aboutAuthor"
                            Layout.fillWidth: true
                            text: "Feelup"
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontLabel
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                        }
                    }
                }

                Item {
                    Layout.fillWidth: true
                    implicitHeight: Math.max(46, licenseRow.implicitHeight + 16)

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        height: 1
                        color: Tokens.alphaColor(Tokens.textPrimary, 0.08)
                    }
                    RowLayout {
                        id: licenseRow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 12

                        Rectangle {
                            Layout.preferredWidth: 26
                            Layout.preferredHeight: 26
                            Layout.alignment: Qt.AlignVCenter
                            radius: Tokens.radiusMd
                            color: Tokens.alphaColor(Tokens.brand, Tokens.dark ? 0.16 : 0.10)
                            Icon {
                                anchors.centerIn: parent
                                name: "license"
                                size: Tokens.iconMd
                                color: Tokens.brandText
                            }
                        }
                        Text {
                            Layout.preferredWidth: 64
                            text: qsTr("许可证")
                            color: Tokens.textTertiary
                            font.pixelSize: Tokens.fontSmall
                            elide: Text.ElideRight
                        }
                        Text {
                            objectName: "aboutLicense"
                            Layout.fillWidth: true
                            text: "GPL-3.0-or-later"
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontLabel
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                        }
                    }
                }

                Item {
                    Layout.fillWidth: true
                    implicitHeight: Math.max(46, homepageRow.implicitHeight + 16)

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        height: 1
                        color: Tokens.alphaColor(Tokens.textPrimary, 0.08)
                    }
                    RowLayout {
                        id: homepageRow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 12

                        Rectangle {
                            Layout.preferredWidth: 26
                            Layout.preferredHeight: 26
                            Layout.alignment: Qt.AlignVCenter
                            radius: Tokens.radiusMd
                            color: Tokens.alphaColor(Tokens.brand, Tokens.dark ? 0.16 : 0.10)
                            Icon {
                                anchors.centerIn: parent
                                name: "link"
                                size: Tokens.iconMd
                                color: Tokens.brandText
                            }
                        }
                        Text {
                            Layout.preferredWidth: 64
                            text: qsTr("主页")
                            color: Tokens.textTertiary
                            font.pixelSize: Tokens.fontSmall
                            elide: Text.ElideRight
                        }
                        Item {
                            Layout.fillWidth: true
                            implicitHeight: homepageValue.implicitHeight

                            RowLayout {
                                id: homepageValue
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 5

                                Text {
                                    objectName: "aboutHomepage"
                                    Layout.fillWidth: true
                                    text: "https://github.com/kvmassistant/kvm-assistant"
                                    color: Tokens.brandText
                                    // 12px 粗体保证完整 URL 单行显示；字号放大导致仍放不下时省略而不是折行。
                                    font.pixelSize: Tokens.fontSmall
                                    font.bold: true
                                    font.underline: homepageMouse.containsMouse
                                    elide: Text.ElideRight
                                }
                                Icon {
                                    Layout.alignment: Qt.AlignVCenter
                                    name: "external"
                                    size: Tokens.iconSm
                                    color: Tokens.brandText
                                    opacity: homepageMouse.containsMouse ? 1.0 : 0.78
                                }
                            }
                            MouseArea {
                                id: homepageMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: Qt.openUrlExternally("https://github.com/kvmassistant/kvm-assistant")
                            }
                        }
                    }
                }
            }
        }

        Item { Layout.fillHeight: true }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 18
            Item { Layout.fillWidth: true }
            D.Button {
                objectName: "aboutClose"
                text: qsTr("关闭")
                // 与 PreferencesDialog.prefClose 一致，「关闭」为次要按钮。
                highlighted: false
                onClicked: root.visible = false
            }
        }
    }
}
