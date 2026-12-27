// 环境管家安装/修复/卸载面板（设计图场景 8 安装面板）：
// 六包清单提示 + 修复/修复软件包/卸载入口 + 进度（阶段/百分比/取消）+ 结果（成功/错误）
// + 包/授权状态 + 折叠日志。数据与动作全部来自 EnvCtl（EnvController）。
import QtQuick 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "."

Rectangle {
    id: root
    objectName: "envInstallPanel"
    property bool showLog: false
    property var ctl: (typeof EnvCtl !== "undefined" && EnvCtl) ? EnvCtl : null

    implicitHeight: col.implicitHeight + 24
    radius: Tokens.radiusMd
    color: Tokens.surface
    border.color: Tokens.surface3
    border.width: 1

    ColumnLayout {
        id: col
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            Text {
                objectName: "envInstallTitle"
                text: qsTr("一键安装清单（%1）").arg(root.ctl ? root.ctl.installListText : "")
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontLabel
                font.bold: true
                Layout.fillWidth: true
                wrapMode: Text.Wrap
            }
            D.Button {
                height: Tokens.controlHeightSm
                leftPadding: 10; rightPadding: 10
                font.pixelSize: Tokens.fontSmall
                objectName: "envRepairButton"
                text: qsTr("一键修复")
                enabled: root.ctl ? root.ctl.canRepair : false
                onClicked: if (root.ctl) root.ctl.repair()
            }
            D.Button {
                height: Tokens.controlHeightSm
                leftPadding: 10; rightPadding: 10
                font.pixelSize: Tokens.fontSmall
                objectName: "envRepairPackagesButton"
                text: qsTr("修复软件包")
                enabled: root.ctl ? root.ctl.canRepair : false
                onClicked: if (root.ctl) root.ctl.repairPackages()
            }
            D.Button {
                height: Tokens.controlHeightSm
                leftPadding: 10; rightPadding: 10
                font.pixelSize: Tokens.fontSmall
                objectName: "envUninstallButton"
                text: qsTr("卸载环境…")
                enabled: root.ctl ? root.ctl.canRepair : false
                onClicked: if (root.ctl) root.ctl.requestUninstall()
            }
        }

        Text {
            objectName: "envInstallHint"
            Layout.fillWidth: true
            text: qsTr("若检测到缺失，将在此显示安装进度、错误原因与修复建议；需要管理员权限时由系统 polkit 弹窗授权（最多 2 次：装包、加组/服务）。")
            color: Tokens.textSecondary
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
        }

        // 阶段 / 进度 / 取消
        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            visible: root.ctl ? (root.ctl.progressVisible
                                 || (root.ctl.stageKey !== "S0" && root.ctl.stageKey !== "S6")) : false
            Text {
                objectName: "envStageText"
                text: root.ctl ? root.ctl.stageText : ""
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontSmall
                font.bold: true
                Layout.fillWidth: true
                wrapMode: Text.Wrap
            }
            D.Button {
                objectName: "envCancelButton"
                text: qsTr("取消安装")
                visible: root.ctl ? root.ctl.canCancel : false
                onClicked: if (root.ctl) root.ctl.cancel()
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(1)
            visible: root.ctl ? root.ctl.progressVisible : false
            Rectangle {
                objectName: "envProgressTrack"
                Layout.fillWidth: true
                Layout.preferredHeight: 6
                radius: height / 2
                color: Tokens.surface3
                Rectangle {
                    objectName: "envProgressFill"
                    height: parent.height
                    radius: height / 2
                    color: Tokens.brand
                    width: {
                        if (!root.ctl)
                            return 0;
                        var p = root.ctl.progressPercent;
                        if (p < 0)
                            return parent.width * 0.35;
                        return parent.width * Math.min(100, p) / 100;
                    }
                }
            }
            Text {
                objectName: "envProgressText"
                Layout.fillWidth: true
                text: root.ctl ? root.ctl.progressText : ""
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontSmall
                wrapMode: Text.Wrap
            }
        }

        Text {
            objectName: "envNoticeText"
            Layout.fillWidth: true
            visible: text !== ""
            text: root.ctl ? root.ctl.noticeText : ""
            color: Tokens.success
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
        }
        Text {
            objectName: "envErrorText"
            Layout.fillWidth: true
            visible: text !== ""
            text: root.ctl ? root.ctl.errorText : ""
            color: Tokens.danger
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
        }
        Text {
            objectName: "envPackageStatus"
            Layout.fillWidth: true
            visible: text !== ""
            text: root.ctl ? root.ctl.packageStatus : ""
            color: Tokens.textTertiary
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            D.Button {
                objectName: "envLogToggle"
                text: root.showLog ? qsTr("收起日志") : qsTr("查看日志")
                flat: true
                onClicked: root.showLog = !root.showLog
            }
            Item { Layout.fillWidth: true }
        }
        Rectangle {
            objectName: "envLogBox"
            visible: root.showLog
            Layout.fillWidth: true
            implicitHeight: logText.implicitHeight + Tokens.spacing(3)
            radius: Tokens.radiusMd
            color: Tokens.surface2
            Text {
                id: logText
                objectName: "envLogText"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Tokens.spacing(2)
                text: root.ctl ? (root.ctl.logText !== "" ? root.ctl.logText
                                                          : qsTr("暂无日志"))
                               : qsTr("暂无日志")
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontSmall
                wrapMode: Text.Wrap
            }
        }
    }
}
