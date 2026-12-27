// 网络编辑器（编辑 › 网络编辑器…）：集中管理 NAT / 仅主机网络网段与私有网络。
// - NAT（default）默认建议 192.168.1.0/24，仅主机（hostonly0）默认建议 192.168.10.0/24；
//   若与主机网卡或其它虚拟网络冲突，会自动改用不冲突的候选网段，并在此实时校验提示。
// - 私有网络（forward mode='none'）：多台虚拟机接入同一网络时可互相通信，不能访问外部网络。
// - 修改网段会安全迁移：运行中的虚拟机先热摘网卡、重建网络后再热挂回，失败自动回滚。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

D.DialogWindow {
    id: root
    objectName: "networkEditorDialog"
    visible: false
    title: qsTr("网络编辑器")
    width: Math.min(780, Math.max(620, Screen.width - 48))
    height: Math.min(680, Math.max(500, Screen.height - 48))
    minimumWidth: 620
    minimumHeight: 500
    modality: Qt.ApplicationModal

    readonly property var ctl: (typeof NetworkCtl !== "undefined" && NetworkCtl) ? NetworkCtl : null
    readonly property var networks: ctl ? ctl.networks : []
    readonly property string statusText: ctl ? ctl.statusMessage : ""

    // 始终展示 NAT 与仅主机两项（尚未创建时显示建议网段与创建按钮），再追加私有/其它网络。
    readonly property var rows: {
        var out = []
        var list = root.networks || []
        var nat = null
        var host = null
        for (var i = 0; i < list.length; ++i) {
            if (list[i].name === "default") nat = list[i]
            else if (list[i].name === "hostonly0") host = list[i]
        }
        out.push(nat ? nat : {
            name: "default", kind: "nat", cidr: root.ctl ? root.ctl.suggestedNatSubnet() : "192.168.1.0/24",
            active: false, autostart: false, builtin: true, missing: true
        })
        out.push(host ? host : {
            name: "hostonly0", kind: "hostonly", cidr: root.ctl ? root.ctl.suggestedHostOnlySubnet() : "192.168.10.0/24",
            active: false, autostart: false, builtin: true, missing: true
        })
        for (var j = 0; j < list.length; ++j) {
            if (list[j].name === "default" || list[j].name === "hostonly0")
                continue
            out.push(list[j])
        }
        return out
    }

    property string localStatus: ""
    property string deleteTarget: ""

    function open() {
        localStatus = ""
        deleteTarget = ""
        if (ctl)
            ctl.refresh()
        newNameField.text = ""
        newCidrField.text = ctl ? ctl.suggestedPrivateSubnet() : "192.168.20.0/24"
        visible = true
    }

    function rowTitle(row) {
        if (row.kind === "nat" || row.name === "default")
            return qsTr("NAT 网络（正常上网）")
        if (row.kind === "hostonly" || row.name === "hostonly0")
            return qsTr("仅主机网络（只和本机互通）")
        if (row.kind === "private")
            return qsTr("私有网络 · %1").arg(row.name || "")
        return qsTr("其它网络 · %1").arg(row.name || "")
    }
    function rowDesc(row) {
        if (row.kind === "nat" || row.name === "default")
            return qsTr("虚拟机通过主机共享上网，可访问互联网，外部设备访问不到虚拟机。默认建议 192.168.1.0/24；若与主机网络冲突会自动改用不冲突网段。")
        if (row.kind === "hostonly" || row.name === "hostonly0")
            return qsTr("虚拟机只能和这台电脑互通，不能访问外网。默认建议 192.168.10.0/24。")
        if (row.kind === "private")
            return qsTr("接入同一私有网络的虚拟机之间可互相通信，不能访问外部网络，也不能被局域网其它设备访问。")
        return qsTr("不是 KVM 助手管理的网络，仅展示，不可修改。")
    }
    function rowState(row) {
        if (row.missing)
            return qsTr("尚未创建")
        var parts = []
        parts.push(row.active ? qsTr("运行中") : qsTr("未激活"))
        parts.push(row.autostart ? qsTr("开机自启") : qsTr("未设自启"))
        return parts.join(" · ")
    }
    function rowStatusError(row, text) {
        if (!ctl || text.trim() === "")
            return ""
        if (text.trim() === (row.cidr || ""))
            return ""
        return ctl.validateSubnet(text, row.name)
    }
    function applyRow(row, text) {
        if (!ctl)
            return
        var err = ctl.updateNetworkSubnet(row.name, text)
        root.localStatus = err
    }
    function createRow(row) {
        if (!ctl)
            return
        var err = (row.kind === "hostonly") ? ctl.ensureHostOnlyNetwork()
                                            : ctl.ensureDefaultNetwork()
        root.localStatus = err
    }
    function askDelete(name) {
        root.deleteTarget = name
        deleteConfirm.message = qsTr("删除私有网络「%1」后，接入该网络的虚拟机将无法互相通信。确定删除吗？").arg(name)
        deleteConfirm.open()
    }
    function createPrivate() {
        if (!ctl)
            return
        var err = ctl.createPrivateNetwork(newNameField.text, newCidrField.text)
        root.localStatus = err
        if (err === "") {
            newNameField.text = ""
            newCidrField.text = ctl.suggestedPrivateSubnet()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: Tokens.spacing(4)
        anchors.rightMargin: Tokens.spacing(4)
        anchors.topMargin: Tokens.spacing(3)
        anchors.bottomMargin: Tokens.spacing(3)
        spacing: Tokens.spacing(3)

        Text {
            Layout.fillWidth: true
            text: qsTr("在这里设置 NAT 与仅主机网络的网段，也可以创建只供虚拟机之间互相通信的私有网络。修改后立即生效，正在运行的虚拟机网卡会自动重连。")
            color: Tokens.textTertiary
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true

            ColumnLayout {
                width: parent.width
                spacing: Tokens.spacing(3)

                Repeater {
                    model: root.rows
                    delegate: Rectangle {
                        id: netCard
                        objectName: "networkEditorCard_" + (modelData.name || "")
                        Layout.fillWidth: true
                        implicitHeight: netCardCol.implicitHeight + Tokens.spacing(3) * 2
                        radius: Tokens.radiusMd
                        color: Tokens.surface
                        border.color: Tokens.border
                        border.width: 1

                        property string validationError: cidrField.visible
                            ? root.rowStatusError(modelData, cidrField.text) : ""

                        ColumnLayout {
                            id: netCardCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: Tokens.spacing(3)
                            spacing: Tokens.spacing(2)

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
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        Layout.fillWidth: true
                                        text: root.rowTitle(modelData)
                                        color: Tokens.textPrimary
                                        font.pixelSize: Tokens.fontLabel
                                        font.bold: true
                                        elide: Text.ElideRight
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: root.rowState(modelData)
                                        color: modelData.active ? Tokens.success : Tokens.textTertiary
                                        font.pixelSize: Tokens.fontSmall
                                    }
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: root.rowDesc(modelData)
                                color: Tokens.textSecondary
                                font.pixelSize: Tokens.fontSmall
                                wrapMode: Text.Wrap
                            }

                            // 尚未创建的内置网络：按建议网段一键创建
                            RowLayout {
                                visible: modelData.missing === true
                                Layout.fillWidth: true
                                spacing: Tokens.spacing(2)
                                Text {
                                    text: qsTr("建议网段：%1").arg(modelData.cidr || "")
                                    color: Tokens.textPrimary
                                    font.pixelSize: Tokens.fontLabel
                                    font.family: Tokens.monoFamily
                                    Layout.fillWidth: true
                                }
                                D.Button {
                                    objectName: "createNetworkButton_" + (modelData.name || "")
                                    text: qsTr("创建")
                                    highlighted: true
                                    onClicked: root.createRow(modelData)
                                }
                            }

                            // 已有网络：可修改网段（default / hostonly0 / 私有网络）
                            RowLayout {
                                visible: modelData.missing !== true && modelData.kind !== "other"
                                Layout.fillWidth: true
                                spacing: Tokens.spacing(2)
                                Text {
                                    text: qsTr("网段")
                                    color: Tokens.textSecondary
                                    font.pixelSize: Tokens.fontLabel
                                    Layout.preferredWidth: 44
                                }
                                TextField {
                                    id: cidrField
                                    objectName: "networkCidrField_" + (modelData.name || "")
                                    Accessible.name: qsTr("%1 的网段").arg(root.rowTitle(modelData))
                                    Layout.fillWidth: true
                                    text: modelData.cidr || ""
                                    placeholderText: qsTr("例如 192.168.10.0/24")
                                    font.family: Tokens.monoFamily
                                }
                                D.Button {
                                    objectName: "applyNetworkCidr_" + (modelData.name || "")
                                    text: qsTr("保存")
                                    highlighted: true
                                    enabled: cidrField.text.trim() !== ""
                                             && cidrField.text.trim() !== (modelData.cidr || "")
                                             && netCard.validationError === ""
                                    onClicked: root.applyRow(modelData, cidrField.text)
                                }
                                D.Button {
                                    objectName: "deleteNetwork_" + (modelData.name || "")
                                    visible: modelData.kind === "private"
                                    text: qsTr("删除")
                                    danger: true
                                    onClicked: root.askDelete(modelData.name)
                                }
                            }

                            Text {
                                visible: netCard.validationError !== ""
                                Layout.fillWidth: true
                                text: netCard.validationError
                                color: Tokens.danger
                                font.pixelSize: Tokens.fontSmall
                                wrapMode: Text.Wrap
                            }
                            Text {
                                visible: modelData.missing !== true && modelData.kind !== "other"
                                         && modelData.kind !== "private"
                                Layout.fillWidth: true
                                text: qsTr("内置网络不可删除；如需恢复默认建议网段，请把网段改为建议值后点「保存」。")
                                color: Tokens.textTertiary
                                font.pixelSize: Tokens.fontSmall
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }

                // ---- 新建私有网络 ----
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: newCol.implicitHeight + Tokens.spacing(3) * 2
                    radius: Tokens.radiusMd
                    color: Tokens.surface2
                    border.color: Tokens.border
                    border.width: 1

                    ColumnLayout {
                        id: newCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: Tokens.spacing(3)
                        spacing: Tokens.spacing(2)

                        Text {
                            Layout.fillWidth: true
                            text: qsTr("新建私有网络")
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontLabel
                            font.bold: true
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("私有网络不能访问外网，只用于多台虚拟机之间互相通信；创建后可在每台虚拟机的「设置 › 网络适配器」中把网卡连接到这个网络。")
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontSmall
                            wrapMode: Text.Wrap
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Tokens.spacing(2)
                            Text {
                                text: qsTr("名称")
                                color: Tokens.textSecondary
                                font.pixelSize: Tokens.fontLabel
                                Layout.preferredWidth: 44
                            }
                            TextField {
                                id: newNameField
                                objectName: "newPrivateNetworkName"
                                Accessible.name: qsTr("私有网络名称")
                                Layout.fillWidth: true
                                placeholderText: qsTr("例如：lab-net")
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Tokens.spacing(2)
                            Text {
                                text: qsTr("网段")
                                color: Tokens.textSecondary
                                font.pixelSize: Tokens.fontLabel
                                Layout.preferredWidth: 44
                            }
                            TextField {
                                id: newCidrField
                                objectName: "newPrivateNetworkCidr"
                                Accessible.name: qsTr("私有网络网段")
                                Layout.fillWidth: true
                                placeholderText: qsTr("例如：192.168.20.0/24")
                                font.family: Tokens.monoFamily
                            }
                            D.Button {
                                objectName: "suggestPrivateNetworkCidr"
                                text: qsTr("建议网段")
                                flat: true
                                showAccent: false
                                onClicked: newCidrField.text = root.ctl ? root.ctl.suggestedPrivateSubnet()
                                                                       : "192.168.20.0/24"
                            }
                            D.Button {
                                objectName: "createPrivateNetworkButton"
                                text: qsTr("创建私有网络")
                                highlighted: true
                                enabled: root.ctl !== null
                                         && newNameField.text.trim() !== ""
                                         && newCidrField.text.trim() !== ""
                                         && root.ctl.validateNetworkName(newNameField.text) === ""
                                         && root.ctl.validateSubnet(newCidrField.text, "") === ""
                                onClicked: root.createPrivate()
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: {
                                if (!root.ctl)
                                    return ""
                                if (newNameField.text.trim() !== "") {
                                    var nameError = root.ctl.validateNetworkName(newNameField.text)
                                    if (nameError !== "")
                                        return nameError
                                }
                                if (newCidrField.text.trim() !== "")
                                    return root.ctl.validateSubnet(newCidrField.text, "")
                                return ""
                            }
                            color: Tokens.danger
                            font.pixelSize: Tokens.fontSmall
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }

        // 操作反馈（本地校验错误优先，其次是 libvirt 返回结果）
        Text {
            objectName: "networkEditorStatus"
            Layout.fillWidth: true
            visible: text !== ""
            text: root.localStatus !== "" ? root.localStatus : root.statusText
            color: root.localStatus !== "" ? Tokens.danger : Tokens.textSecondary
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            D.Button {
                objectName: "networkEditorCloseButton"
                text: qsTr("关闭")
                onClicked: root.close()
            }
        }
    }

    ConfirmDialog {
        id: deleteConfirm
        objectName: "networkEditorDeleteConfirm"
        titleText: qsTr("删除私有网络")
        confirmText: qsTr("删除")
        danger: true
        onAccepted: {
            if (root.ctl && root.deleteTarget !== "")
                root.localStatus = root.ctl.deleteNetwork(root.deleteTarget)
            root.deleteTarget = ""
        }
        onRejected: root.deleteTarget = ""
    }
}
