// 设置 › 选项 › 文件互通（独立 ScrollView，【方案】§7.3-6）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

ScrollView {
    id: root
    objectName: "shareSectionScroll"
    contentWidth: availableWidth
    clip: true

    // deepin 目录选择进行中标记："spice" / "smb"，空串表示无进行中的浏览。
    property string sharePickTarget: ""

    function browseShareFolder(target) {
        if (typeof ConfigCtl === "undefined" || !ConfigCtl)
            return
        var cur = (target === "smb") ? smbShareField.text.trim() : spiceShareField.text.trim()
        var start = (cur !== "" && cur.charAt(0) === "/") ? cur : ""
        sharePickTarget = target
        ConfigCtl.browseDirectory(qsTr("选择共享目录"), start)
    }

    ColumnLayout {
        width: root.availableWidth
        spacing: Tokens.spacing(3)

        PageHeader {
            title: qsTr("文件互通")
            subtitle: qsTr("SPICE 共享目录与 SMB 共享；目录需为已存在且当前用户可读写的绝对路径。")
        }

        SectionTitle { text: qsTr("SPICE 共享目录") }
        FormGrid {
            FieldRow {
                label: qsTr("共享目录")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    TextField {
                        objectName: "spiceShareField"
                        Accessible.name: qsTr("共享目录")
                        Layout.fillWidth: true
                        placeholderText: qsTr("未配置")
                        text: ConfigCtl ? ConfigCtl.spiceFolder : ""
                    }
                    D.Button {
                        objectName: "browseSpiceShareButton"
                        text: qsTr("浏览…")
                        onClicked: root.browseShareFolder("spice")
                    }
                }
            }
            FieldRow {
                label: qsTr("操作")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    D.Button {
                        objectName: "saveSpiceShareButton"
                        text: qsTr("保存")
                        onClicked: {
                            var path = spiceShareField.text.trim()
                            if (path !== "") {
                                var err = ConfigCtl.validateFolder(path)
                                if (err !== "") { shareStatus.text = err; return }
                            }
                            ConfigCtl.setSpiceFolder(path)
                            shareStatus.text = qsTr("SPICE 共享目录已更新。")
                        }
                    }
                }
            }
        }
        CollapsibleHelp {
            text: qsTr("SPICE 共享目录通过 virt-viewer 文件通道提供给客户机；Linux 需 spice-webdavd，Windows 需 spice-webdavd（独立安装包）。")
            Layout.fillWidth: true
        }

        SectionTitle { text: qsTr("SMB 共享") }
        FormGrid {
            FieldRow {
                label: qsTr("SMB 共享目录")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    TextField {
                        objectName: "smbShareField"
                        Accessible.name: qsTr("SMB 共享目录")
                        Layout.fillWidth: true
                        placeholderText: qsTr("未配置")
                        text: ConfigCtl ? ConfigCtl.smbFolder : ""
                    }
                    D.Button {
                        objectName: "browseSmbShareButton"
                        text: qsTr("浏览…")
                        onClicked: root.browseShareFolder("smb")
                    }
                }
            }
            FieldRow {
                label: qsTr("客户机访问地址")
                Text {
                    objectName: "smbUrlText"
                    color: Tokens.textPrimary
                    font.pixelSize: Tokens.fontLabel
                    text: (ConfigCtl && ConfigCtl.smbUrl) ? ConfigCtl.smbUrl : qsTr("未创建 SMB 共享")
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
            }
            FieldRow {
                label: qsTr("操作")
                RowLayout {
                    spacing: Tokens.spacing(2)
                    D.Button {
                        objectName: "saveSmbShareButton"
                        text: qsTr("保存")
                        onClicked: {
                            var path = smbShareField.text.trim()
                            if (path !== "") {
                                var err = ConfigCtl.validateFolder(path)
                                if (err !== "") { shareStatus.text = err; return }
                            }
                            ConfigCtl.setSmbFolder(path)
                            shareStatus.text = qsTr("SMB 共享目录已更新。")
                        }
                    }
                }
            }
        }

        Text {
            id: shareStatus
            objectName: "shareStatus"
            Layout.fillWidth: true
            color: Tokens.textSecondary
            font.pixelSize: Tokens.fontSmall
            wrapMode: Text.Wrap
        }
    }

    // deepin 系统目录选择回调（ConfigCtl.browseDirectory → dde-file-dialog 目录模式）。
    // sharePickTarget 守卫：仅本页发起的浏览才接收结果，避免与其他页面串扰。
    Connections {
        target: (typeof ConfigCtl !== "undefined" && ConfigCtl) ? ConfigCtl : null
        function onDirectoryDialogSelected(path) {
            if (root.sharePickTarget === "")
                return
            var target = root.sharePickTarget
            root.sharePickTarget = ""
            var chosen = String(path || "")
            if (chosen === "")
                return
            if (target === "smb")
                smbShareField.text = chosen
            else
                spiceShareField.text = chosen
            shareStatus.text = qsTr("已选择目录：%1（点击“保存”生效）").arg(chosen)
        }
        function onDirectoryDialogRejected() {
            root.sharePickTarget = ""
        }
        function onDirectoryDialogFailed(message) {
            root.sharePickTarget = ""
            shareStatus.text = message ? String(message) : qsTr("无法打开 deepin 文件选择器。")
        }
    }
}
