// 设置 › 选项 › 客机工具（独立 ScrollView，【方案】§7.3-6；【分配】§3.5）
// Windows 工具盘：检测/下载 spice-space.org 官方安装包并生成 spice-guest-tools.iso、
// 检查上游更新、挂载到当前 VM 光驱；Linux 客机：提供安装命令并支持一键复制到剪贴板。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../components"

ScrollView {
    id: root
    objectName: "toolsSectionScroll"
    contentWidth: availableWidth
    clip: true

    property bool cached: false
    property string cacheText: ""
    readonly property bool toolsBusy: (typeof ConfigCtl !== "undefined" && ConfigCtl)
                                      ? ConfigCtl.guestToolsBusy : false
    readonly property int toolsPercent: (typeof ConfigCtl !== "undefined" && ConfigCtl)
                                        ? ConfigCtl.guestToolsPercent : 0
    readonly property string toolsStatus: (typeof ConfigCtl !== "undefined" && ConfigCtl)
                                          ? ConfigCtl.guestToolsStatus : ""
    readonly property string toolsUpdateText: (typeof ConfigCtl !== "undefined" && ConfigCtl)
                                              ? ConfigCtl.guestToolsUpdateText : ""

    function refresh() {
        cached = (typeof ConfigCtl !== "undefined" && ConfigCtl)
                 ? ConfigCtl.guestToolsIsoPath() !== "" : false
        cacheText = (typeof ConfigCtl !== "undefined" && ConfigCtl)
                    ? ConfigCtl.guestToolsCacheText() : ""
    }
    Component.onCompleted: refresh()
    Connections {
        target: (typeof ConfigCtl !== "undefined") ? ConfigCtl : null
        function onGuestToolsChanged() { root.refresh() }
    }

    ColumnLayout {
        width: root.availableWidth
        spacing: Tokens.spacing(3)

        PageHeader {
            title: qsTr("客机工具")
            subtitle: qsTr("剪贴板、自动分辨率与共享目录依赖客机内安装 vdagent / spice-webdavd。")
        }

        SectionTitle { text: qsTr("安装状态") }
        FormGrid {
            FieldRow {
                label: qsTr("状态")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    StatusBadge {
                        objectName: "toolsStatusBadge"
                        state: root.cached ? "running" : "notready"
                        customText: root.cached ? qsTr("工具盘已缓存") : qsTr("未缓存")
                    }
                    Text {
                        text: qsTr("客机工具盘（Windows: spice-guest-tools + spice-webdavd；Linux: spice-vdagent）")
                        color: Tokens.textSecondary
                        font.pixelSize: 12
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                    }
                }
            }
            FieldRow {
                label: qsTr("版本")
                Text {
                    objectName: "toolsVersionText"
                    text: root.cached ? root.cacheText : qsTr("未找到本机缓存的 Windows 客机工具盘")
                    color: Tokens.textPrimary
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
            }
            FieldRow {
                label: qsTr("操作")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    D.Button {
                        objectName: "toolsInstallButton"
                        text: qsTr("安装 / 检测")
                        highlighted: true
                        onClicked: {
                            root.refresh()
                            if (!root.cached) {
                                toolsHint.text = qsTr("尚未下载 Windows 客机工具盘：请将 spice-guest-tools.iso 放入缓存目录，或 Linux 客机改用下方安装命令。")
                                return
                            }
                            var err = (typeof ConfigCtl !== "undefined" && ConfigCtl)
                                      ? ConfigCtl.mountGuestTools() : qsTr("配置控制器不可用")
                            toolsHint.text = err === "" ? qsTr("已将客机工具盘挂载到当前虚拟机光驱。") : err
                        }
                    }
                    D.Button {
                        objectName: "toolsDownloadButton"
                        text: root.cached ? qsTr("重新下载工具盘") : qsTr("下载工具盘")
                        enabled: !root.toolsBusy
                        onClicked: {
                            var err = (typeof ConfigCtl !== "undefined" && ConfigCtl)
                                      ? ConfigCtl.downloadGuestTools() : qsTr("配置控制器不可用")
                            toolsHint.text = err === "" ? qsTr("正在从 spice-space.org 下载官方安装包并生成工具盘…")
                                                        : err
                        }
                    }
                    D.Button {
                        objectName: "toolsUpdateButton"
                        text: qsTr("检查更新")
                        enabled: !root.toolsBusy && root.cached
                        onClicked: {
                            var err = (typeof ConfigCtl !== "undefined" && ConfigCtl)
                                      ? ConfigCtl.checkGuestToolsUpdate() : qsTr("配置控制器不可用")
                            toolsHint.text = err === "" ? qsTr("正在检查工具更新…") : err
                        }
                    }
                    D.Button {
                        objectName: "toolsCancelButton"
                        text: qsTr("取消")
                        visible: root.toolsBusy
                        onClicked: if (typeof ConfigCtl !== "undefined" && ConfigCtl) ConfigCtl.cancelGuestTools()
                    }
                    D.Button {
                        objectName: "toolsCheckButton"
                        text: qsTr("刷新状态")
                        onClicked: {
                            root.refresh()
                            toolsHint.text = root.cached ? qsTr("已刷新工具盘缓存状态。")
                                                         : qsTr("未找到工具盘缓存。")
                        }
                    }
                }
            }
        }

        // 下载/检查进度与结果（来自 ConfigCtl）
        Rectangle {
            objectName: "toolsProgressBox"
            Layout.fillWidth: true
            visible: root.toolsBusy || root.toolsStatus !== ""
            implicitHeight: toolsProgressCol.implicitHeight + Tokens.spacing(4)
            radius: Tokens.radius(8)
            color: Tokens.surface2
            border.color: Tokens.surface3
            border.width: 1
            ColumnLayout {
                id: toolsProgressCol
                anchors.fill: parent
                anchors.margins: Tokens.spacing(2)
                spacing: Tokens.spacing(1)
                ProgressBar {
                    objectName: "toolsProgressBar"
                    Layout.fillWidth: true
                    visible: root.toolsBusy
                    from: 0
                    to: 100
                    value: root.toolsPercent
                }
                Text {
                    objectName: "toolsProgressText"
                    Layout.fillWidth: true
                    visible: root.toolsStatus !== ""
                    text: root.toolsStatus
                    color: Tokens.textSecondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
                Text {
                    objectName: "toolsUpdateResult"
                    Layout.fillWidth: true
                    visible: root.toolsUpdateText !== "" && !root.toolsBusy
                    text: root.toolsUpdateText
                    color: Tokens.textPrimary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }
        }

        Text {
            id: toolsHint
            objectName: "toolsHintText"
            Layout.fillWidth: true
            color: Tokens.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }

        SectionTitle { text: qsTr("Linux 客机工具") }
        FormGrid {
            FieldRow {
                label: qsTr("安装命令")
                ScrollView {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 84
                    clip: true
                    TextArea {
                        id: linuxCommand
                        objectName: "toolsLinuxCommand"
                        readOnly: true
                        wrapMode: TextArea.Wrap
                        text: "if command -v apt-get >/dev/null 2>&1; then sudo apt-get update && sudo apt-get install -y spice-vdagent spice-webdavd; elif command -v dnf >/dev/null 2>&1; then sudo dnf install -y spice-vdagent spice-webdavd; elif command -v pacman >/dev/null 2>&1; then sudo pacman -S --noconfirm spice-vdagent spice-webdavd; else echo '请用发行版包管理器安装 spice-vdagent 和 spice-webdavd'; fi"
                    }
                }
            }
            FieldRow {
                label: qsTr("操作")
                D.Button {
                    objectName: "toolsCopyLinuxButton"
                    text: qsTr("复制命令")
                    onClicked: {
                        linuxCommand.selectAll()
                        linuxCommand.copy()
                        toolsHint.text = qsTr("Linux 安装命令已复制到剪贴板，请在客机终端中粘贴执行并重启客机。")
                    }
                }
            }
        }

        CollapsibleHelp {
            text: qsTr("Windows 客机工具盘包含 spice-guest-tools 与 spice-webdavd 安装包，挂载后在客机中依次运行；Windows 98/XP 不支持。Linux 客机请安装 spice-vdagent 与 spice-webdavd。")
            Layout.fillWidth: true
        }
    }
}
