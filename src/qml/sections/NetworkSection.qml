// 设置 › 硬件 › 网络适配器（以网卡为中心）
// 设计目标（对齐《网络设置-网卡为中心重设计稿.html》v2.1 与 deepin/DTK 规范）：
//   1. 网卡是主角：进入页面第一眼即显示全部网卡，每张网卡一张卡片，可就地改连接方式、
//      删除、展开更多设置（型号/自定义 MAC），无需折叠，符合「直接操纵」直觉。
//   2. 「上网方式」退为纯说明区：解释 NAT / 仅主机 / 桥接是什么意思，不承载操作。
//   3. 不显示开关机状态：改连接方式相当于换一根网线，开机/关机均无影响；只有增删网卡
//      受运行状态约束，由后端提示。
//   4. 改连接方式走 ConfigCtl.setNicNetwork（修改现有网卡 source network），而非
//      connectNat/connectHostOnly 的「追加网卡」，从根上避免双网卡默认路由冲突导致 NAT 上不了网。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

ScrollView {
    id: root
    objectName: "networkSectionScroll"
    contentWidth: availableWidth
    clip: true

    readonly property var nics: ConfigCtl ? ConfigCtl.nics : []
    readonly property bool canManage: ConfigCtl && ConfigCtl.loaded
    property string localStatus: ""

    // 网络选项：value 为 libvirt 虚拟网络名，label 为用户能懂的用途描述。
    // 私有网络由「网络编辑器」创建，创建后自动出现在这里供每块网卡选择。
    readonly property var networkOptions: {
        var opts = [
            { value: "default",   label: "正常上网（NAT）· 能上网",        short: "正常上网" },
            { value: "hostonly0", label: "只和这台电脑互通（仅主机）· 不能上外网", short: "只和本机互通" }
        ]
        var list = (typeof NetworkCtl !== "undefined" && NetworkCtl) ? NetworkCtl.networks : []
        for (var i = 0; i < list.length; ++i) {
            if (list[i].kind === "private") {
                opts.push({
                    value: list[i].name,
                    label: qsTr("私有网络 %1（%2）· 仅虚拟机之间互通，不能上外网")
                               .arg(list[i].name).arg(list[i].cidr || ""),
                    short: qsTr("私有网络")
                })
            }
        }
        opts.push({ value: "bridge", label: "加入本地局域网（桥接）· 暂未开放", short: "加入局域网" })
        return opts
    }

    function optionIndex(source) {
        for (var i = 0; i < networkOptions.length; ++i) {
            if (networkOptions[i].value === source)
                return i
        }
        return 0
    }

    function addNic() {
        // 型号沿用该 VM 已有网卡（与客户机系统匹配），无网卡时回退 virtio；网络默认 default。
        var model = root.nics.length > 0 && root.nics[0].model ? root.nics[0].model : "virtio"
        var err = ConfigCtl.addNic(model, "", "default")
        root.localStatus = err === "" ? qsTr("正在添加网卡…") : err
    }

    function removeNic(mac) {
        var err = ConfigCtl.removeNic(mac)
        root.localStatus = err === "" ? qsTr("正在移除网卡…") : err
    }

    function changeNetwork(mac, network) {
        var err = ConfigCtl.setNicNetwork(mac, network)
        root.localStatus = err === "" ? qsTr("正在切换连接方式…") : err
    }

    ColumnLayout {
        width: root.availableWidth
        spacing: Tokens.spacing(3)

        // ---- 页头（唯一实心主按钮「添加网卡」置于右上，不显示开关机状态）----
        PageHeader {
            title: qsTr("网络适配器")
            subtitle: qsTr("这里是这台虚拟机的全部网卡，直接给每块网卡选连接方式即可。")
            actions: D.Button {
                objectName: "addNicButton"
                text: qsTr("添加网卡")
                iconName: "plus"
                highlighted: true
                enabled: root.canManage
                onClicked: root.addNic()
            }
        }

        // ---- 网卡区（主角，置顶）----
        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            Text {
                text: qsTr("网卡")
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontBody
                font.bold: true
                Layout.fillWidth: true
            }
            Text {
                objectName: "nicCountLabel"
                text: qsTr("%1 块").arg(root.nics.length)
                color: Tokens.textTertiary
                font.pixelSize: Tokens.fontSmall
            }
        }

        Column {
            objectName: "nicList"
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)

            Repeater {
                model: root.nics
                delegate: Rectangle {
                    id: nicCard
                    objectName: "nicCard_" + (modelData.mac || "")
                    width: parent.width
                    // 内层 ColumnLayout 用 anchors 布局，父 Rectangle 必须用 implicitHeight 撑开；
                    // 否则卡片高度为 0，Column 列表会塌陷并让整页内容重叠。
                    implicitHeight: nicCardCol.implicitHeight + Tokens.spacing(3) * 2
                    radius: Tokens.radiusMd
                    color: Tokens.surface
                    border.color: Tokens.border
                    border.width: 1

                    ColumnLayout {
                        id: nicCardCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: Tokens.spacing(3)
                        spacing: Tokens.spacing(2)

                        // 卡片头：网卡图标 + 编号 + 删除
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Tokens.spacing(2)
                            Rectangle {
                                width: 28; height: 28
                                radius: Tokens.radiusSm
                                color: Tokens.brandWeak
                                border.color: Tokens.selectedBorder
                                border.width: 1
                                Icon {
                                    anchors.centerIn: parent
                                    name: "net"
                                    size: Tokens.iconMd
                                    color: Tokens.brand
                                }
                            }
                            Text {
                                text: qsTr("网卡 %1").arg(index + 1)
                                color: Tokens.textPrimary
                                font.pixelSize: Tokens.fontLabel
                                font.bold: true
                                Layout.fillWidth: true
                            }
                            D.Button {
                                objectName: "removeNicButton_" + (modelData.mac || "")
                                text: qsTr("删除")
                                iconName: "trash"
                                flat: true
                                danger: true
                                showAccent: false
                                enabled: root.canManage
                                onClicked: root.removeNic(modelData.mac)
                            }
                        }

                        // 连接方式（就地切换，无需额外按钮）
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Tokens.spacing(2)
                            Text {
                                text: qsTr("连接方式")
                                color: Tokens.textSecondary
                                font.pixelSize: Tokens.fontLabel
                                Layout.preferredWidth: 76
                            }
                            ComboBox {
                                objectName: "nicModeCombo_" + index
                                Accessible.name: qsTr("网卡 %1 的连接方式").arg(index + 1)
                                Layout.fillWidth: true
                                Layout.preferredHeight: Tokens.controlHeightMd
                                model: root.networkOptions
                                textRole: "label"
                                valueRole: "value"
                                currentIndex: root.optionIndex(modelData.source)
                                enabled: root.canManage && modelData.source !== "bridge"
                                // 仅用户主动选择时触发（onActivated 不会在初始化绑定 currentIndex 时误触发）。
                                onActivated: {
                                    var target = root.networkOptions[index].value
                                    if (modelData.source !== target && target !== "bridge")
                                        root.changeNetwork(modelData.mac, target)
                                }
                            }
                        }

                        // MAC 地址（只读展示）
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Tokens.spacing(2)
                            Text {
                                text: qsTr("MAC 地址")
                                color: Tokens.textSecondary
                                font.pixelSize: Tokens.fontLabel
                                Layout.preferredWidth: 76
                            }
                            Text {
                                objectName: "nicMacLabel_" + index
                                text: modelData.mac || "-"
                                color: Tokens.textTertiary
                                font.pixelSize: Tokens.fontSmall
                                font.family: Tokens.monoFamily
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                        }

                        // 更多设置（折叠：型号、自定义 MAC）
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 24
                            color: "transparent"
                            RowLayout {
                                anchors.fill: parent
                                Text {
                                    text: nicCard.moreOpen ? qsTr("▾ 更多设置") : qsTr("▸ 更多设置")
                                    color: Tokens.brandText
                                    font.pixelSize: Tokens.fontSmall
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: nicCard.moreOpen = !nicCard.moreOpen
                            }
                        }

                        ColumnLayout {
                            visible: nicCard.moreOpen
                            Layout.fillWidth: true
                            spacing: Tokens.spacing(2)
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Tokens.spacing(2)
                                Text {
                                    text: qsTr("网卡型号")
                                    color: Tokens.textSecondary
                                    font.pixelSize: Tokens.fontLabel
                                    Layout.preferredWidth: 76
                                }
                                Text {
                                    text: modelData.model || "-"
                                    color: Tokens.textPrimary
                                    font.pixelSize: Tokens.fontSmall
                                    Layout.fillWidth: true
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Tokens.spacing(2)
                                Text {
                                    text: qsTr("网络名称")
                                    color: Tokens.textSecondary
                                    font.pixelSize: Tokens.fontLabel
                                    Layout.preferredWidth: 76
                                }
                                Text {
                                    text: modelData.source || "-"
                                    color: Tokens.textPrimary
                                    font.pixelSize: Tokens.fontSmall
                                    font.family: Tokens.monoFamily
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }
                    property bool moreOpen: false
                }
            }

            // 空态
            Rectangle {
                objectName: "nicEmptyText"
                visible: root.nics.length === 0
                width: parent.width
                radius: Tokens.radiusMd
                color: Tokens.surface2
                border.color: Tokens.border
                border.width: 1
                implicitHeight: 92
                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 4
                    Text {
                        text: qsTr("还没有网卡")
                        color: Tokens.textPrimary
                        font.pixelSize: Tokens.fontLabel
                        font.bold: true
                        Layout.alignment: Qt.AlignHCenter
                    }
                    Text {
                        text: qsTr("点右上角「添加网卡」，给这台虚拟机加上第一块网卡。")
                        color: Tokens.textTertiary
                        font.pixelSize: Tokens.fontSmall
                        Layout.alignment: Qt.AlignHCenter
                    }
                }
            }
        }

        // 规则说明：改连接方式随时生效；增删网卡受运行状态约束。
        Text {
            objectName: "nicRuleHint"
            Layout.fillWidth: true
            text: qsTr("修改连接方式立即生效，相当于给网卡换一根网线；只有增删网卡受虚拟机运行状态限制，不可操作时系统会提示。")
            color: Tokens.textTertiary
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
        }

        // 操作反馈（成功/错误）
        Text {
            id: networkStatus
            objectName: "networkStatus"
            Layout.fillWidth: true
            visible: text !== ""
            color: Tokens.textSecondary
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
            text: root.localStatus !== "" ? root.localStatus
                                          : (ConfigCtl ? ConfigCtl.statusMessage : "")
        }
        Connections {
            target: (typeof ConfigCtl !== "undefined" && ConfigCtl) ? ConfigCtl : null
            function onStatusMessageChanged() { root.localStatus = "" }
        }

        // ---- 上网方式说明（纯科普，轻层级，不承载操作）----
        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Tokens.border }

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            Text {
                text: qsTr("上网方式说明")
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontBody
                font.bold: true
                Layout.fillWidth: true
            }
            D.Button {
                objectName: "openNetworkEditorButton"
                text: qsTr("管理网络…")
                flat: true
                showAccent: false
                onClicked: if (typeof Shell !== "undefined" && Shell) Shell.requestNetworkEditor()
            }
        }
        Text {
            Layout.fillWidth: true
            text: qsTr("这里只解释每种网络是什么意思，供给上方网卡选连接方式时参考；网段和私有网络请在「管理网络…」中设置。")
            color: Tokens.textTertiary
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
        }

        RowLayout {
            objectName: "networkLegendRow"
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)

            NetworkLegendCard {
                objectName: "networkModeCardNat"
                title: qsTr("正常上网")
                tech: "NAT"
                desc: qsTr("能访问互联网、装软件、更新系统；外部设备访问不到虚拟机，更安全。")
                usage: qsTr("适合：大多数人、日常使用")
            }
            NetworkLegendCard {
                objectName: "networkModeCardHostOnly"
                title: qsTr("只和本机互通")
                tech: qsTr("仅主机")
                desc: qsTr("不能上外网，只能和这台电脑互相传文件，与外界完全隔开。")
                usage: qsTr("适合：隔离测试、安全实验")
            }
            NetworkLegendCard {
                objectName: "networkModeCardBridge"
                icon: "panel"
                title: qsTr("加入局域网")
                tech: qsTr("桥接")
                desc: qsTr("像一台真电脑一样接入家里或公司的网络，局域网内其它设备可见。")
                usage: qsTr("暂未开放 · 宿主仅无线网卡")
                disabled: true
            }
        }
    }
}
