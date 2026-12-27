// ISO 导入/下载对话框（实施计划 P4）：模式 import（本地 ISO → 存储池）/ download（URL → 下载并导入默认池）。
// 校验由 IsoCtl.importIso / downloadFromUrl 负责（isolibrary/downloadlogic），失败信息显示在对话框内。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

D.DialogWindow {
    id: root
    objectName: "isoImportDialog"
    visible: false
    // 响应式尺寸：不超过可用屏幕，并声明最小尺寸以启用边缘缩放。
    width: Math.min(560, Math.max(420, Screen.width - 48))
    height: Math.min(380, Math.max(320, Screen.height - 48))
    minimumWidth: 420
    minimumHeight: 320
    modality: Qt.ApplicationModal
    title: root.mode === "download" ? qsTr("下载镜像") : qsTr("导入 ISO")

    property string mode: "import"        // import | download

    function openFor(mode, initialPath) {
        root.mode = mode === "download" ? "download" : "import"
        isoImportPath.text = initialPath || ""
        isoDownloadUrl.text = ""
        isoDownloadSha.text = ""
        isoDownloadName.text = ""
        isoImportError.text = ""
        var names = (typeof IsoCtl !== "undefined" && IsoCtl) ? IsoCtl.poolNames : []
        if (names.length > 0) {
            var idx = names.indexOf(IsoCtl.defaultPool)
            isoImportPool.currentIndex = idx >= 0 ? idx : 0
        }
        root.visible = true
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Tokens.spacing(4)
        spacing: Tokens.spacing(3)

        // 表单可滚动：缩到最小高度（320）或英文长文案时不裁切字段
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: parent.width
                spacing: Tokens.spacing(3)

                // ---- 导入本地 ISO ----
                FormGrid {
                    visible: root.mode === "import"
                    Layout.fillWidth: true
                    FieldRow {
                        label: qsTr("ISO 文件")
                        TextField {
                            id: isoImportPath
                            objectName: "isoImportPath"
                            Accessible.name: qsTr("ISO 文件")
                            Layout.fillWidth: true
                            placeholderText: qsTr("/path/to/install.iso")
                        }
                    }
                    FieldRow {
                        label: qsTr("目标池")
                        ComboBox {
                            id: isoImportPool
                            objectName: "isoImportPool"
                            Accessible.name: qsTr("目标池")
                            Layout.fillWidth: true
                            model: (typeof IsoCtl !== "undefined" && IsoCtl) ? IsoCtl.poolNames : []
                        }
                    }
                }

                // ---- 从 URL 下载 ----
                FormGrid {
                    visible: root.mode === "download"
                    Layout.fillWidth: true
                    FieldRow {
                        label: qsTr("下载地址")
                        TextField {
                            id: isoDownloadUrl
                            objectName: "isoDownloadUrl"
                            Accessible.name: qsTr("下载地址")
                            Layout.fillWidth: true
                            placeholderText: "https://example.com/ubuntu.iso"
                        }
                    }
                    FieldRow {
                        label: qsTr("SHA-256")
                        TextField {
                            id: isoDownloadSha
                            objectName: "isoDownloadSha"
                            Accessible.name: qsTr("SHA-256")
                            Layout.fillWidth: true
                            placeholderText: qsTr("可选，64 位十六进制")
                        }
                    }
                    FieldRow {
                        label: qsTr("文件名")
                        TextField {
                            id: isoDownloadName
                            objectName: "isoDownloadName"
                            Accessible.name: qsTr("文件名")
                            Layout.fillWidth: true
                            placeholderText: qsTr("留空则按地址自动命名")
                        }
                    }
                }

                CollapsibleHelp {
                    Layout.fillWidth: true
                    text: root.mode === "download"
                          ? qsTr("下载需要系统已安装 aria2c；完成后自动导入默认存储池，并清理临时下载文件。")
                          : qsTr("导入会复制到目标存储池并占用池空间，原始文件保留。目标池需处于活动状态。")
                }

                Text {
                    id: isoImportError
                    objectName: "isoImportError"
                    Layout.fillWidth: true
                    visible: text !== ""
                    color: Tokens.danger
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing(2)
            Item { Layout.fillWidth: true }
            D.Button {
                objectName: "isoImportCancel"
                text: qsTr("取消")
                onClicked: root.visible = false
            }
            D.Button {
                objectName: "isoImportOk"
                text: root.mode === "download" ? qsTr("下载") : qsTr("导入")
                highlighted: true
                onClicked: {
                    if (typeof IsoCtl === "undefined" || !IsoCtl)
                        return
                    var problem = ""
                    if (root.mode === "download") {
                        problem = IsoCtl.downloadFromUrl(isoDownloadUrl.text,
                                                         isoDownloadSha.text,
                                                         isoDownloadName.text)
                    } else {
                        var names = IsoCtl.poolNames
                        var pool = (isoImportPool.currentIndex >= 0 && isoImportPool.currentIndex < names.length)
                                   ? names[isoImportPool.currentIndex] : ""
                        problem = IsoCtl.importIso(isoImportPath.text, pool)
                    }
                    if (problem === "")
                        root.visible = false
                    else
                        isoImportError.text = problem
                }
            }
        }
    }
}
