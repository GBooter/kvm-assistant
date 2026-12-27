// 环境管家工具标签（【分配】§3.8、设计图场景 8）：
// 状态汇总徽标 + 重新检测 + 一键安装缺失项；九项检测卡片（3×3，三态 + 修复建议 + 可选自动动作）；
// 安装/修复/卸载面板（进度/取消/日志）；重启/重登横幅；卸载预检确认遮罩。
// 数据与门控全部来自 EnvCtl（EnvController），envReady/envMissingCount 已同步 Shell chip/库/主页。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

Item {
    id: root
    objectName: "envManagerView"
    property var ctl: (typeof EnvCtl !== "undefined" && EnvCtl) ? EnvCtl : null

    // 九卡文案英文映射（C++ envmanagerlogic 提供稳定 key/中文源；QML 以 qsTr 承载译文，
    // 中文环境译文=源文案，与 envmanagerlogic 文案保持一致；英文切换由 retranslate 即时刷新）。
    function cardTitleFor(key, fallback) {
        switch (key) {
        case "cpuVirt":     return qsTr("CPU 虚拟化");
        case "kvmModule":   return qsTr("KVM 内核模块");
        case "devKvm":      return qsTr("/dev/kvm 设备");
        case "packages":    return qsTr("组件包");
        case "libvirtd":    return qsTr("libvirtd 服务");
        case "groups":      return qsTr("用户组权限");
        case "defaultNet":  return qsTr("default 网络");
        case "defaultPool": return qsTr("default 存储池");
        case "win11Ready":  return qsTr("Win11 就绪度");
        default:            return fallback;
        }
    }
    function stateTextFor(key, fallback) {
        switch (key) {
        case "green":  return qsTr("正常");
        case "yellow": return qsTr("注意");
        case "red":    return qsTr("需处理");
        default:       return fallback;
        }
    }
    function passDetailFor(key, fallback) {
        switch (key) {
        case "cpuVirt":     return qsTr("硬件虚拟化已启用");
        case "kvmModule":   return qsTr("kvm 模块已加载");
        case "devKvm":      return qsTr("/dev/kvm 可读写");
        case "packages":    return qsTr("所需组件均已安装");
        case "libvirtd":    return qsTr("服务正在运行");
        case "groups":      return qsTr("当前用户已在 libvirt 组");
        case "defaultNet":  return qsTr("NAT 网络已激活");
        case "defaultPool": return qsTr("存储池已激活");
        case "win11Ready":  return qsTr("OVMF 与 vTPM 已就绪");
        default:            return fallback;
        }
    }
    function guidanceFor(key, fallback) {
        switch (key) {
        case "biosEnable":  return qsTr("需在 BIOS/UEFI 中开启 CPU 虚拟化（VT-x / AMD-V），本应用无法代改。");
        case "tcgOnly":     return qsTr("当前无硬件虚拟化，虚拟机只能以 TCG 软件模拟运行，性能明显下降。");
        case "reloadModule": return qsTr("KVM 内核模块未加载：可尝试重载 kvm 模块，或重启后再检测。");
        case "passthroughOrNested":
            return qsTr("虚拟化能力存在但 /dev/kvm 不存在：请确认虚拟化设备已透传，或宿主机已开启嵌套虚拟化；这不是用户组权限问题。");
        case "addGroups":   return qsTr("当前用户不在 libvirt/kvm 组：加入后需重启系统才能生效。");
        case "relogin":     return qsTr("权限已写入，但当前会话尚未生效：请重启系统。");
        case "installPackages": return qsTr("缺少 KVM 组件包：可用一键安装补齐。");
        case "repairPackages":  return qsTr("软件包处于半配置状态：需修复包系统后再继续。");
        case "startService":    return qsTr("libvirtd 不可连接：可尝试启动服务；仍失败请查看服务日志。");
        case "defineNet":       return qsTr("default 网络缺失或未激活：可自动定义、启动并设为自启。");
        case "definePool":      return qsTr("default 存储池缺失或未激活：可自动定义、启动并设为自启。");
        case "installOvmfSwtpm": return qsTr("缺少 ovmf / swtpm：补齐后可创建 Win11 虚拟机。");
        default:            return fallback;
        }
    }
    function actionLabelFor(key, fallback) {
        switch (key) {
        case "installPackages":
        case "installOvmfSwtpm": return qsTr("一键安装");
        case "repairPackages":   return qsTr("修复软件包");
        case "addGroups":        return qsTr("加入用户组");
        case "relogin":          return qsTr("重启生效");
        case "startService":     return qsTr("启动服务");
        case "defineNet":
        case "definePool":       return qsTr("自动补齐");
        default:                 return fallback;
        }
    }
    // 非绿卡失败详情：按 C++ 暴露的稳定 detailKey 走 qsTr（避免英文界面残留中文源）。
    function cardDetailFor(key, detailKey, stateKey, fallback) {
        if (stateKey === "green")
            return passDetailFor(key, fallback);
        if (detailKey === "libvirtDisconnected")
            return qsTr("libvirt 尚未连接");
        if (detailKey === "waitingSnapshot")
            return qsTr("等待 libvirt 快照");
        return fallback;
    }
    function badgeText() {
        if (!root.ctl || !root.ctl.loaded)
            return qsTr("尚未检测");
        return qsTr("%1 / %2 项就绪").arg(root.ctl.greenCount).arg(root.ctl.cardCount);
    }
    function summaryText() {
        if (!root.ctl || !root.ctl.loaded)
            return qsTr("尚未检测");
        if (root.ctl.yellowCount === 0 && root.ctl.redCount === 0)
            return qsTr("九项检测全部正常");
        return qsTr("九项检测：正常 %1 · 注意 %2 · 需处理 %3")
                .arg(root.ctl.greenCount).arg(root.ctl.yellowCount).arg(root.ctl.redCount);
    }
    function hostText() {
        if (!root.ctl)
            return "";
        var parts = [];
        if (root.ctl.hostThreads > 0)
            parts.push(qsTr("CPU %1 线程").arg(root.ctl.hostThreads));
        if (root.ctl.hostMemoryGiB > 0)
            parts.push(qsTr("内存 %1 GiB").arg(root.ctl.hostMemoryGiB.toFixed(1)));
        return parts.length > 0 ? parts.join(" · ") : qsTr("宿主资源未知");
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: headCol.implicitHeight + 24
            color: Tokens.surface
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.border }
            PageHeader {
                id: headCol
                anchors.left: parent.left; anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 20; anchors.rightMargin: 20; anchors.topMargin: 12
                titleSize: 16
                title: qsTr("环境管家")
                subtitle: qsTr("检测 KVM / libvirt 运行环境；缺失项可一键安装或修复，检测结果与修改前一致")
                actions: [
                    StatusBadge {
                        objectName: "envSummaryBadge"
                        state: root.ctl && root.ctl.loaded
                               ? (root.ctl.envReady ? "running" : "notready") : "saved"
                        customText: root.badgeText()
                    },
                    D.Button {
                        objectName: "envRefreshButton"
                        text: qsTr("重新检测")
                        iconName: "refresh"
                        height: Tokens.controlHeightSm
                        enabled: root.ctl ? !root.ctl.detecting : false
                        onClicked: if (root.ctl) root.ctl.refresh()
                    },
                    D.Button {
                        objectName: "envInstallButton"
                        text: qsTr("一键安装缺失项")
                        highlighted: true
                        height: Tokens.controlHeightSm
                        enabled: root.ctl ? root.ctl.canInstall : false
                        onClicked: if (root.ctl) root.ctl.install()
                    }
                ]
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.topMargin: 12
            Layout.bottomMargin: 12
            spacing: 10

        // 重启/重登行动横幅（不自动重启/注销，由用户确认后继续）
        Banner {
            objectName: "envBanner"
            Layout.fillWidth: true
            visible: root.ctl ? root.ctl.bannerVisible : false
            kind: "warning"
            message: root.ctl ? root.ctl.bannerText : ""
        }
        RowLayout {
            Layout.fillWidth: true
            visible: root.ctl ? root.ctl.bannerVisible : false
            spacing: Tokens.spacing(2)
            D.Button {
                objectName: "envBannerRecheckButton"
                text: qsTr("我已重启，重新检测")
                highlighted: true
                onClicked: {
                    if (!root.ctl)
                        return
                    root.ctl.refresh()
                    root.ctl.resume()
                }
            }
            D.Button {
                objectName: "envBannerDismissButton"
                text: qsTr("稍后再说")
                flat: true
                onClicked: if (root.ctl) root.ctl.dismissBanner()
            }
            Item { Layout.fillWidth: true }
        }

        // 检测结果概要（汇总 + 宿主资源）：窄宽时汇总省略、宿主资源换行不溢出
        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(3)
            Text {
                objectName: "envSummaryText"
                text: root.summaryText()
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontLabel
                font.bold: true
                Layout.fillWidth: false
                elide: Text.ElideRight
                Layout.preferredWidth: Math.min(implicitWidth, Math.round(260 * Math.max(1.0, Tokens.fontScale)))
                Layout.maximumWidth: Math.round(260 * Math.max(1.0, Tokens.fontScale))
                Layout.minimumWidth: 0
            }
            Text {
                objectName: "envHostText"
                text: root.hostText()
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontSmall
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
        }

        ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: scroll.availableWidth
                spacing: Tokens.spacing(3)

                GridLayout {
                    objectName: "envCardGrid"
                    Layout.fillWidth: true
                    // 响应式列数：按可用宽 3 → 2 → 1 列（窄窗口/大字号下卡片不被压扁）
                    readonly property real colUnit: Math.max(200, Math.round(200 * Math.max(1.0, Tokens.fontScale)))
                    columns: width <= 0 ? 3 : Math.max(1, Math.min(3, Math.floor((width + columnSpacing) / (colUnit + columnSpacing))))
                    columnSpacing: Tokens.spacing(3)
                    rowSpacing: Tokens.spacing(3)

                    Repeater {
                        model: root.ctl ? root.ctl.cards : []
                        delegate: CheckCard {
                            objectName: "envCard_" + (modelData.key || "")
                            Layout.fillWidth: true
                            title: root.cardTitleFor(modelData.key || "", modelData.title || "")
                            detail: root.cardDetailFor(modelData.key || "",
                                                       modelData.detailKey || "",
                                                       modelData.stateKey || "",
                                                       modelData.detail || "")
                            state: modelData.stateKey || ""
                            stateText: root.stateTextFor(modelData.stateKey || "",
                                                         modelData.stateText || "")
                            guidance: root.guidanceFor(modelData.guidanceKey || "",
                                                       modelData.guidance || "")
                            actionLabel: root.actionLabelFor(modelData.guidanceKey || "",
                                                             modelData.actionLabel || "")
                            actionEnabled: modelData.actionEnabled === true
                            actionObjectName: "envCardAction_" + (modelData.key || "")
                            onActionTriggered: if (root.ctl) root.ctl.runCardAction(index)
                        }
                    }
                }

                EmptyState {
                    objectName: "envCardsEmpty"
                    Layout.fillWidth: true
                    icon: "check"
                    visible: !root.ctl || !root.ctl.loaded || (root.ctl.cards.length === 0)
                    implicitHeight: 96
                    message: (root.ctl && root.ctl.detecting) ? qsTr("正在检测环境…")
                                                              : qsTr("正在准备环境检测…")
                }

                InstallPanel {
                    objectName: "envInstallPanel"
                    Layout.fillWidth: true
                }

                CollapsibleHelp {
                    Layout.fillWidth: true
                    text: qsTr("九项检测覆盖 CPU 虚拟化、KVM 内核模块、/dev/kvm 设备、组件包、libvirtd 服务、用户组权限、default 网络、default 存储池与 Win11 固件支持；检测不修改系统，安装/修复/卸载需管理员授权。")
                }
            }
        }
        }
    }

    // 卸载预检确认遮罩
    Rectangle {
        id: uninstallOverlay
        objectName: "envUninstallOverlay"
        visible: root.ctl ? root.ctl.precheckVisible : false
        anchors.fill: parent
        z: 60
        color: Tokens.scrim

        MouseArea { anchors.fill: parent }

        Rectangle {
            width: Math.min(500, parent.width - 48)
            height: uninstallCol.implicitHeight + Tokens.spacing(4) * 2
            anchors.centerIn: parent
            radius: Tokens.radiusLg
            color: Tokens.surface
            border.color: Tokens.surface3
            border.width: 1

            ColumnLayout {
                id: uninstallCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Tokens.spacing(4)
                spacing: Tokens.spacing(3)

                Text {
                    objectName: "envUninstallTitle"
                    text: qsTr("卸载环境")
                    color: Tokens.textPrimary
                    font.pixelSize: Tokens.fontSubtitle
                    font.bold: true
                }
                Text {
                    objectName: "envUninstallSummary"
                    Layout.fillWidth: true
                    text: root.ctl ? (root.ctl.precheckSummary + "\n" + root.ctl.precheckExplain) : ""
                    color: Tokens.textPrimary
                    font.pixelSize: Tokens.fontLabel
                    wrapMode: Text.Wrap
                }
                Text {
                    objectName: "envUninstallBlocked"
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: root.ctl ? root.ctl.precheckBlockReason : ""
                    color: Tokens.danger
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                }
                D.Switch {
                    objectName: "envUninstallDeleteData"
                    text: qsTr("彻底删除 default 池内全部卷（池目录保留，不可恢复）")
                    enabled: root.ctl ? root.ctl.precheckCanDeleteData : false
                    checked: false
                }
                D.Switch {
                    objectName: "envUninstallPurgeConfig"
                    text: qsTr("同时清除 libvirt 配置（/etc/libvirt）")
                    enabled: root.ctl ? root.ctl.precheckCanPurgeConfig : false
                    checked: false
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Tokens.spacing(2)
                    Item { Layout.fillWidth: true }
                    D.Button {
                        objectName: "envUninstallCancel"
                        text: qsTr("取消")
                        onClicked: if (root.ctl) root.ctl.dismissUninstall()
                    }
                    D.Button {
                        objectName: "envUninstallConfirm"
                        text: qsTr("卸载")
                        highlighted: true
                        enabled: root.ctl ? !root.ctl.precheckBlocked : false
                        onClicked: if (root.ctl)
                            root.ctl.confirmUninstall(envUninstallDeleteData.checked,
                                                      envUninstallPurgeConfig.checked)
                    }
                }
            }
        }
    }
}
