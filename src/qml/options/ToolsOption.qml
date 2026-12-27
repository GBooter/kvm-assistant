// 设置 › 选项 › 客户机工具（独立 ScrollView，【方案】§7.3-6；【分配】§3.5）
// Windows 工具盘：检测/下载 spice-space.org 官方安装包并生成 spice-guest-tools.iso、
// 检查上游更新、挂载到当前 VM 光驱；Linux 客户机：提供安装命令并支持一键复制到剪贴板。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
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
    // Linux 发行版与对应安装命令：按包管理器拆分，界面一次只展示并复制当前发行版的命令。
    property int linuxDistroIndex: 0
    readonly property var linuxDistros: [
        // 仅安装 spice-vdagentd 后台服务不会应用分辨率；必须同时启用桌面会话里的
        // spice-vdagent 用户进程，否则宿主下发显示器配置后客户机不会改变分辨率。
        { label: "deepin / Ubuntu / Debian", command: "sudo apt-get update\nsudo apt-get install -y spice-vdagent spice-webdavd xserver-xorg-video-qxl\nsystemctl --user start spice-vdagent.service\nsudo systemctl enable --now serial-getty@ttyS0.service\nps -ef | grep spice-vdagent | grep -v grep" },
        { label: "Fedora / RHEL",   command: "sudo dnf install -y spice-vdagent spice-webdavd xorg-x11-drv-qxl\nsystemctl --user start spice-vdagent.service\nsudo systemctl enable --now serial-getty@ttyS0.service\nps -ef | grep spice-vdagent | grep -v grep" },
        { label: "Arch Linux",      command: "sudo pacman -S --noconfirm spice-vdagent spice-webdavd xf86-video-qxl\nsystemctl --user start spice-vdagent.service\nsudo systemctl enable --now serial-getty@ttyS0.service\nps -ef | grep spice-vdagent | grep -v grep" },
        { label: "openSUSE",        command: "sudo zypper install -y spice-vdagent spice-webdavd xf86-video-qxl\nsystemctl --user start spice-vdagent.service\nsudo systemctl enable --now serial-getty@ttyS0.service\nps -ef | grep spice-vdagent | grep -v grep" }
    ]
    readonly property var currentLinuxDistro: linuxDistros[Math.max(0, Math.min(linuxDistroIndex, linuxDistros.length - 1))]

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
            title: qsTr("客户机工具")
            subtitle: qsTr("剪贴板、自动分辨率与共享目录依赖客户机内安装 vdagent / spice-webdavd。")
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
                        text: qsTr("客户机工具盘（Windows: spice-guest-tools + spice-webdavd；Linux: spice-vdagent）")
                        color: Tokens.textSecondary
                        font.pixelSize: Tokens.fontSmall
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                    }
                }
            }
            FieldRow {
                label: qsTr("版本")
                Text {
                    objectName: "toolsVersionText"
                    text: root.cached ? root.cacheText : qsTr("未找到本机缓存的 Windows 客户机工具盘")
                    color: Tokens.textPrimary
                    font.pixelSize: Tokens.fontLabel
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
                                toolsHint.text = qsTr("尚未下载 Windows 客户机工具盘：请将 spice-guest-tools.iso 放入缓存目录，或 Linux 客户机改用下方安装命令。")
                                return
                            }
                            var err = (typeof ConfigCtl !== "undefined" && ConfigCtl)
                                      ? ConfigCtl.mountGuestTools() : qsTr("配置控制器不可用")
                            toolsHint.text = err === "" ? qsTr("已将客户机工具盘挂载到当前虚拟机光驱。") : err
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
            radius: Tokens.radiusMd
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
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                }
                Text {
                    objectName: "toolsUpdateResult"
                    Layout.fillWidth: true
                    visible: root.toolsUpdateText !== "" && !root.toolsBusy
                    text: root.toolsUpdateText
                    color: Tokens.textPrimary
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                }
            }
        }

        Text {
            id: toolsHint
            objectName: "toolsHintText"
            Layout.fillWidth: true
            color: Tokens.textSecondary
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
        }

        SectionTitle { text: qsTr("Linux 客户机工具") }
        Text {
            Layout.fillWidth: true
            text: qsTr("不同 Linux 发行版使用不同的包管理器。请先选择客户机对应的发行版，再复制下方命令到客户机终端执行，安装完成后重启客户机。")
            color: Tokens.textSecondary
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(1)
            Text {
                text: qsTr("选择发行版")
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontLabel
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: root.linuxDistros
                    delegate: D.Button {
                        objectName: "toolsLinuxDistro_" + index
                        text: modelData.label
                        checked: root.linuxDistroIndex === index
                        flat: true
                        leftPadding: 8
                        rightPadding: 8
                        Layout.preferredHeight: 28
                        onClicked: root.linuxDistroIndex = index
                    }
                }
            }
        }
        FormGrid {
            FieldRow {
                label: qsTr("安装命令")
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 88
                    radius: Tokens.radiusSm
                    color: Tokens.surface2
                    border.color: Tokens.border
                    border.width: 1
                    ScrollView {
                        anchors.fill: parent
                        anchors.margins: 6
                        clip: true
                        TextArea {
                            id: linuxCommand
                            objectName: "toolsLinuxCommand"
                            Accessible.name: qsTr("安装命令")
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextArea.NoWrap
                            font.family: Tokens.monoFamily
                            font.pixelSize: Tokens.fontSmall
                            color: Tokens.textPrimary
                            text: root.currentLinuxDistro.command
                            background: Rectangle { color: "transparent" }
                        }
                    }
                }
            }
            FieldRow {
                label: qsTr("操作")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    D.Button {
                        objectName: "toolsCopyLinuxButton"
                        text: qsTr("复制命令")
                        highlighted: true
                        onClicked: {
                            linuxCommand.selectAll()
                            linuxCommand.copy()
                            toolsHint.text = qsTr("已复制 %1 的安装命令到剪贴板，请在客户机终端中粘贴执行并重启客户机。")
                                             .arg(root.currentLinuxDistro.label)
                        }
                    }
                    Text {
                        objectName: "toolsLinuxDistroHint"
                        text: qsTr("当前发行版：%1").arg(root.currentLinuxDistro.label)
                        color: Tokens.textTertiary
                        font.pixelSize: Tokens.fontSmall
                        Layout.alignment: Qt.AlignVCenter
                    }
                }
            }
        }

        CollapsibleHelp {
            text: qsTr("Windows 客户机工具盘包含 spice-guest-tools 与 spice-webdavd 安装包，挂载后在客户机中依次运行；Windows 98/XP 不支持。Linux 客户机请安装 spice-vdagent 与 spice-webdavd；使用 QXL 显卡时还需安装 Xorg 的 qxl 驱动（如 Debian 系 xserver-xorg-video-qxl），否则 spice-server 会把显示器配置交给 QXL 设备而不会转发给 vdagent。使用 vmvga 时在 KVM 下客户机仅能放大分辨率、缩小会失败，自动调整分辨率建议改用 QXL 或 Virtio 显卡。GNOME/KDE/Treeland 等 Wayland 桌面下的用户会话目前无法被 vdagent 动态改分辨率（spice-vdagent 仅支持 X11 会话，QXL 内核驱动路径需要 Xorg qxl 驱动），此时需在客户机显示设置中手动调整或改用 X11/Xorg 会话。")
            Layout.fillWidth: true
        }
    }
}
