// 设置 › 硬件 › 硬盘 / CD/DVD（同一组件按 mode 切换；各自独立 ScrollView，【方案】§7.3-6）
// CD/DVD：ISO 路径 + 浏览…（起始目录按 Settings.isoStartDir，选后记忆目录）+ 从 ISO 库选择（复用公共 MediaPickerPopup）。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Dialogs
import org.deepin.dtk 1.0 as D
import "../components"

Item {
    id: root
    objectName: "diskSectionRoot"
    property string mode: "disk"            // disk | cdrom
    property string selectedTarget: ""
    property var filteredDisks: {
        if (!ConfigCtl)
            return []
        var out = []
        for (var i = 0; i < ConfigCtl.disks.length; ++i) {
            var d = ConfigCtl.disks[i]
            if (root.mode === "cdrom" ? d.isCdrom : !d.isCdrom)
                out.push(d)
        }
        return out
    }

    function urlToPath(u) {
        var s = String(u)
        if (s.indexOf("file://") === 0)
            s = s.substring(7)
        try {
            return decodeURIComponent(s)
        } catch (e) {
            return s
        }
    }

    function openIsoBrowse() {
        // 延迟实例化系统文件对话框（仅点击“浏览…”时创建，避免未使用时的平台插件开销）。
        if (!browseLoader.active)
            browseLoader.active = true
        var dlg = browseLoader.item
        if (!dlg)
            return
        var start = (typeof Settings !== "undefined" && Settings) ? Settings.isoStartDir() : ""
        if (start !== "")
            dlg.currentFolder = "file://" + start
        dlg.open()
    }

    function applyBrowsedFile(fileUrl) {
        var path = root.urlToPath(fileUrl)
        if (path === "")
            return
        isoPathField.text = path
        diskSectionStatus.text = ""
        if (typeof Settings !== "undefined" && Settings) {
            var idx = path.lastIndexOf("/")
            if (idx > 0)
                Settings.applyIsoDirectory(path.substring(0, idx))
        }
    }

    function openLibraryPicker() {
        mediaPicker.fixedTarget = (typeof ConfigCtl !== "undefined" && ConfigCtl) ? ConfigCtl.domain : ""
        mediaPicker.openFor(isoPathField.text)
    }

    ScrollView {
        id: scroll
        objectName: "diskSectionScroll"
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: scroll.availableWidth
            spacing: Tokens.spacing(3)

            PageHeader {
                title: root.mode === "cdrom" ? qsTr("CD/DVD") : qsTr("硬盘")
                subtitle: root.mode === "cdrom"
                          ? qsTr("选择 ISO 镜像并挂载到光驱；写入为即时操作。")
                          : qsTr("磁盘增删改需在关机状态下进行；备份导出要求已关机。")
            }

            SectionTitle { text: root.mode === "cdrom" ? qsTr("CD/DVD") : qsTr("磁盘列表") }

            // 设备表（自建 ListView/Repeater，Q3 不引 TreeView/TableView）
            Column {
                objectName: root.mode === "cdrom" ? "cdromList" : "diskList"
                Layout.fillWidth: true
                spacing: 2
                Repeater {
                    model: root.filteredDisks
                    delegate: Rectangle {
                        objectName: "configDiskRow_" + (modelData.target || "")
                        width: parent.width
                        height: 34
                        radius: Tokens.radius(6)
                        color: root.selectedTarget === modelData.target ? Tokens.surface3 : "transparent"
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Tokens.spacing(2)
                            anchors.rightMargin: Tokens.spacing(2)
                            spacing: Tokens.spacing(2)
                            Text { text: modelData.target || "-"; color: Tokens.textPrimary; font.pixelSize: 13; Layout.preferredWidth: 52 }
                            Text { text: modelData.bus || "-"; color: Tokens.textSecondary; font.pixelSize: 13; Layout.preferredWidth: 52 }
                            Text { text: (modelData.capacityGiB || 0) + " GiB"; color: Tokens.textPrimary; font.pixelSize: 13; Layout.preferredWidth: 70 }
                            Text { text: modelData.format || "-"; color: Tokens.textTertiary; font.pixelSize: 12; Layout.preferredWidth: 46 }
                            Text {
                                text: modelData.path || "-"
                                color: Tokens.textTertiary
                                font.pixelSize: 12
                                elide: Text.ElideMiddle
                                Layout.fillWidth: true
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: root.selectedTarget = modelData.target || ""
                        }
                    }
                }
                Text {
                    objectName: "diskEmptyText"
                    visible: root.filteredDisks.length === 0
                    text: root.mode === "cdrom" ? qsTr("未挂载光驱/ISO") : qsTr("没有磁盘")
                    color: Tokens.textTertiary
                    font.pixelSize: 13
                }
            }

            // 状态反馈（错误/提示）
            Text {
                id: diskSectionStatus
                objectName: "diskSectionStatus"
                Layout.fillWidth: true
                color: Tokens.textSecondary
                font.pixelSize: 12
                wrapMode: Text.Wrap
                text: ConfigCtl ? ConfigCtl.statusMessage : ""
                visible: text !== ""
            }

            // ---- 硬盘动作 ----
            ColumnLayout {
                visible: root.mode === "disk"
                Layout.fillWidth: true
                spacing: Tokens.spacing(2)

                SectionTitle { text: qsTr("添加磁盘") }
                FormGrid {
                    FieldRow {
                        label: qsTr("存储池")
                        ComboBox {
                            objectName: "diskAddPool"
                            Layout.fillWidth: true
                            model: ConfigCtl ? ConfigCtl.pools : []
                            textRole: "name"
                        }
                    }
                    FieldRow {
                        label: qsTr("容量 (GiB)")
                        SpinBox {
                            objectName: "diskAddSize"
                            from: 1; to: 2048; value: 20
                        }
                    }
                    FieldRow {
                        label: qsTr("操作")
                        RowLayout {
                            spacing: Tokens.spacing(2)
                            D.Button {
                                objectName: "addDiskButton"
                                text: qsTr("添加磁盘…")
                                onClicked: {
                                    var pool = diskAddPool.currentText
                                    var err = ConfigCtl.addDisk(pool, diskAddSize.value)
                                    diskSectionStatus.text = err
                                }
                            }
                            D.Button {
                                objectName: "resizeDiskButton"
                                text: qsTr("扩容所选 +8 GiB")
                                enabled: root.selectedTarget !== ""
                                onClicked: {
                                    var cur = 0
                                    for (var i = 0; i < ConfigCtl.disks.length; ++i)
                                        if (ConfigCtl.disks[i].target === root.selectedTarget)
                                            cur = ConfigCtl.disks[i].capacityGiB
                                    var err = ConfigCtl.resizeDisk(root.selectedTarget, cur + 8)
                                    diskSectionStatus.text = err
                                }
                            }
                            D.Button {
                                objectName: "migrateDiskButton"
                                text: qsTr("迁移存储…")
                                enabled: root.selectedTarget !== "" && diskAddPool.currentText !== ""
                                onClicked: diskSectionStatus.text = ConfigCtl.migrateDisks(diskAddPool.currentText, false)
                            }
                            D.Button {
                                objectName: "removeDiskButton"
                                text: qsTr("移除磁盘")
                                enabled: root.selectedTarget !== ""
                                onClicked: diskRemoveConfirm.open()
                            }
                        }
                    }
                }
                CollapsibleHelp {
                    text: qsTr("扩容后需在 guest 内扩展分区/文件系统：deepin 磁盘管理器、Windows 磁盘管理，或在 Linux 中执行 growpart + resize2fs/xfs_growfs。")
                    Layout.fillWidth: true
                }
            }

            // ---- CD/DVD 动作 ----
            ColumnLayout {
                visible: root.mode === "cdrom"
                Layout.fillWidth: true
                spacing: Tokens.spacing(2)

                SectionTitle { text: qsTr("挂载 ISO") }
                FormGrid {
                    FieldRow {
                        label: qsTr("ISO 路径")
                        TextField {
                            id: isoPathField
                            objectName: "isoPathField"
                            Layout.fillWidth: true
                            placeholderText: qsTr("/path/to/image.iso")
                        }
                    }
                    FieldRow {
                        label: qsTr("操作")
                        RowLayout {
                            spacing: Tokens.spacing(2)
                            D.Button {
                                objectName: "browseIsoButton"
                                text: qsTr("浏览…")
                                onClicked: root.openIsoBrowse()
                            }
                            D.Button {
                                objectName: "pickFromLibraryButton"
                                text: qsTr("从 ISO 库选择")
                                onClicked: root.openLibraryPicker()
                            }
                            D.Button {
                                objectName: "insertMediaButton"
                                text: qsTr("挂载 ISO")
                                highlighted: true
                                onClicked: diskSectionStatus.text = ConfigCtl.insertMedia(isoPathField.text)
                            }
                            D.Button {
                                objectName: "ejectMediaButton"
                                text: qsTr("弹出光驱")
                                onClicked: diskSectionStatus.text = ConfigCtl.ejectMedia()
                            }
                            D.Button {
                                objectName: "openIsoLibraryButton"
                                text: qsTr("打开 ISO 镜像库")
                                onClicked: if (Shell) Shell.openToolTab("iso")
                            }
                        }
                    }
                }
                CollapsibleHelp {
                    text: qsTr("“浏览…”以上次使用的 ISO 目录作为起始位置；也可从 ISO 库选择已扫描或池内的镜像。")
                    Layout.fillWidth: true
                }
            }
        }
    }

    // 浏览文件对话框（起始目录按 settingslogic::isoStartDir；选定后记忆所在目录）。
    // 仅在点击“浏览…”时实例化：非原生实现依赖 Qt.labs.folderlistmodel（见 debian/control）。
    Loader {
        id: browseLoader
        objectName: "isoBrowseLoader"
        active: false
        sourceComponent: Component {
            FileDialog {
                id: isoBrowseDialog
                objectName: "isoBrowseDialog"
                title: qsTr("选择 ISO 镜像")
                nameFilters: [qsTr("ISO 镜像 (*.iso)"), qsTr("所有文件 (*)")]
                onAccepted: root.applyBrowsedFile(selectedFile)
            }
        }
    }

    // 公共 ISO 选择弹层（固定当前设置 VM 为目标，与 ISO 库/控制台同源门控）。
    MediaPickerPopup {
        id: mediaPicker
        objectName: "diskMediaPicker"
        namePrefix: "disk"
        anchors.fill: parent
    }
    Connections {
        target: mediaPicker
        function onInserted(vmTarget, isoPath) {
            isoPathField.text = isoPath
            var name = isoPath.split("/").pop()
            diskSectionStatus.text = qsTr("已将「%1」插入到「%2」的光驱").arg(name).arg(vmTarget)
        }
    }

    // 设置窗口内二次确认用覆盖层（避免在子页 Loader 内嵌独立 DialogWindow 带来生命周期问题）。
    ModalConfirm {
        id: diskRemoveConfirm
        namePrefix: "diskRemoveConfirm"
        anchors.fill: parent
        titleText: qsTr("移除磁盘")
        message: qsTr("确定移除磁盘 %1 吗？磁盘卷默认保留，可在存储池中手动清理。").arg(root.selectedTarget)
        danger: true
        onAccepted: diskSectionStatus.text = ConfigCtl.removeDisk(root.selectedTarget, false)
    }
}
