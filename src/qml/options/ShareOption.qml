// 设置 › 选项 › 文件互通（独立 ScrollView，【方案】§7.3-6）
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "../components"

ScrollView {
    id: root
    objectName: "shareSectionScroll"
    contentWidth: availableWidth
    clip: true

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
                TextField {
                    objectName: "spiceShareField"
                    Layout.fillWidth: true
                    placeholderText: qsTr("未配置")
                    text: ConfigCtl ? ConfigCtl.spiceFolder : ""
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
            text: qsTr("SPICE 共享目录通过 virt-viewer 文件通道提供给客机；Linux 需 spice-webdavd，Windows 需 spice-webdavd（独立安装包）。")
            Layout.fillWidth: true
        }

        SectionTitle { text: qsTr("SMB 共享") }
        FormGrid {
            FieldRow {
                label: qsTr("SMB 共享目录")
                TextField {
                    objectName: "smbShareField"
                    Layout.fillWidth: true
                    placeholderText: qsTr("未配置")
                    text: ConfigCtl ? ConfigCtl.smbFolder : ""
                }
            }
            FieldRow {
                label: qsTr("客机访问地址")
                Text {
                    objectName: "smbUrlText"
                    color: Tokens.textPrimary
                    font.pixelSize: 13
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
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
    }
}
