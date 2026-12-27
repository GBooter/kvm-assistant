// 主页（【分配】§3.1 / 【方案】§4.1）：
// - 欢迎区仅标题；环境已就绪时不显示副标题与环境提示条（§7.3-5）；
// - 仅未就绪时显示黄色警示条（缺失项摘要 + 一键安装 + 打开环境管家）；
// - 三张快捷卡（创建/导入/打开 ISO 镜像库）+ 虚拟机列表（VmTable）+ 空态 + 连接异常横幅。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

Item {
    id: root
    objectName: "homeView"
    property bool envReady: (typeof Shell !== "undefined" && Shell) ? Shell.envReady : true
    property int envMissing: (typeof Shell !== "undefined" && Shell) ? Shell.envMissingCount : 0
    property string connError: (typeof Shell !== "undefined" && Shell) ? Shell.connectionError : ""
    property int vmCount: (typeof Vm !== "undefined" && Vm) ? Vm.vmCount : 0
    readonly property var missingTitles: (typeof EnvCtl !== "undefined" && EnvCtl && EnvCtl.missingTitles)
                                         ? EnvCtl.missingTitles : []
    // C++ missingTitles 为中文源标题；用 EnvManagerView 上下文的同源译文按当前语言求值。
    function missingTitleText(title) {
        return qsTranslate("EnvManagerView", title || "");
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 28
        anchors.rightMargin: 28
        anchors.topMargin: 22
        anchors.bottomMargin: 24
        spacing: 16

        // 欢迎区（仅标题；副标题只在未就绪时出现）
        Text {
            objectName: "homeWelcomeTitle"
            text: qsTr("欢迎使用 KVM 助手")
            color: Tokens.textPrimary
            font.pixelSize: Tokens.fontHero
            font.bold: true
        }
        Text {
            objectName: "homeWelcomeSubtitle"
            visible: !root.envReady
            text: qsTr("运行环境尚未就绪，请先完成环境检查与修复。")
            color: Tokens.textSecondary
            font.pixelSize: Tokens.fontLabel
        }

        // 环境警示条：仅未就绪时显示（就绪时不渲染/不可见）；高度随 2 行文案与字号自适应
        Rectangle {
            objectName: "envStrip"
            visible: !root.envReady
            Layout.fillWidth: true
            implicitHeight: Math.max(48, stripRow.implicitHeight + Tokens.spacing(2) * 2)
            radius: Tokens.radiusMd
            color: Tokens.warningBg
            border.color: Tokens.warning
            border.width: 1
            RowLayout {
                id: stripRow
                anchors.fill: parent
                anchors.leftMargin: Tokens.spacing(3)
                anchors.rightMargin: Tokens.spacing(3)
                spacing: Tokens.spacing(2)
                Text {
                    objectName: "envStripText"
                    text: qsTr("环境缺失 %1 项，创建虚拟机前需要修复。").arg(root.envMissing)
                          + (root.missingTitles.length > 0
                             ? qsTr("（%1）").arg(root.missingTitles.map(root.missingTitleText)
                                                   .join(qsTr("、"))) : "")
                    color: Tokens.warning
                    font.pixelSize: Tokens.fontLabel
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                }
                D.Button {
                    objectName: "envInstallButton"
                    text: qsTr("一键安装")
                    highlighted: true
                    onClicked: if (Shell) Shell.envInstallRequested()
                }
                D.Button {
                    objectName: "envOpenManagerButton"
                    text: qsTr("打开环境管家")
                    onClicked: {
                        if (typeof EnvCtl !== "undefined" && EnvCtl)
                            EnvCtl.refresh();
                        if (Shell)
                            Shell.openToolTab("env");
                    }
                }
            }
        }

        // 连接异常横幅（红色 + 重试）
        Rectangle {
            objectName: "homeConnError"
            visible: root.connError !== ""
            Layout.fillWidth: true
            implicitHeight: 42
            radius: Tokens.radiusMd
            color: Tokens.dangerBg
            border.color: Tokens.danger
            border.width: 1
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Tokens.spacing(3)
                anchors.rightMargin: Tokens.spacing(3)
                spacing: Tokens.spacing(2)
                Text {
                    objectName: "homeConnErrorText"
                    text: qsTr("无法连接 libvirt：%1").arg(root.connError)
                    color: Tokens.danger
                    font.pixelSize: Tokens.fontLabel
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }
                D.Button {
                    objectName: "homeConnRetry"
                    text: qsTr("重试")
                    onClicked: if (typeof Vm !== "undefined" && Vm) Vm.refresh()
                }
            }
        }

        // 三张快捷卡：窄宽时自动换行（每张最小 190px，避免卡片内两行文字被压扁）
        Flow {
            Layout.fillWidth: true
            // Flow 的 implicitHeight 为只读，改用 Layout.preferredHeight 上报内容高度
            Layout.preferredHeight: childrenRect.height
            spacing: 11
            readonly property real cardMinWidth: Math.max(190, Math.round(190 * Math.max(1.0, Tokens.fontScale)))
            readonly property int perRow: width <= 0 ? 3 : Math.max(1, Math.min(3, Math.floor((width + spacing) / (cardMinWidth + spacing))))
            readonly property real cardWidth: width <= 0 ? cardMinWidth
                                                       : Math.floor((width - spacing * (perRow - 1)) / perRow)
            QuickAction {
                objectName: "homeQuickCreate"
                width: parent.cardWidth
                height: 66
                title: qsTr("创建新的虚拟机")
                subtitle: qsTr("使用向导选择 ISO 并创建虚拟机")
                iconName: "plus"
                accent: "brand"
                onClicked: if (Shell) Shell.wizardRequested()
            }
            QuickAction {
                objectName: "homeQuickImport"
                width: parent.cardWidth
                height: 66
                title: qsTr("导入虚拟机")
                subtitle: qsTr("从备份目录导入已有虚拟机")
                iconName: "import"
                accent: "success"
                onClicked: if (Shell) Shell.importRequested()
            }
            QuickAction {
                objectName: "homeQuickIso"
                width: parent.cardWidth
                height: 66
                title: qsTr("打开 ISO 镜像库")
                subtitle: qsTr("管理可用的安装镜像")
                iconName: "disc"
                accent: "violet"
                onClicked: if (Shell) Shell.openToolTab("iso")
            }
        }

        // 虚拟机列表标题行（设计稿 sec-h + 刷新）
        RowLayout {
            visible: root.vmCount > 0
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 8
            Text {
                text: qsTr("虚拟机")
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontSubtitle
                font.bold: true
                Layout.fillWidth: true
            }
            D.Button {
                text: qsTr("刷新")
                iconName: "refresh"
                iconSize: Tokens.iconMd
                flat: true
                height: Tokens.controlHeightSm
                leftPadding: 8; rightPadding: 8
                onClicked: if (typeof Vm !== "undefined" && Vm) Vm.refresh()
            }
        }

        // 虚拟机列表 / 空态（不显示空表）
        VmTable {
            objectName: "homeVmTable"
            visible: root.vmCount > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
        }

        Item {
            objectName: "homeEmptyState"
            visible: root.vmCount === 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            ColumnLayout {
                anchors.centerIn: parent
                spacing: Tokens.spacing(3)
                EmptyState {
                    objectName: "homeEmptyStateView"
                    Layout.alignment: Qt.AlignHCenter
                    icon: "monitor"
                    message: qsTr("还没有虚拟机")
                    width: 320
                    height: 96
                }
            }
        }
    }
}
