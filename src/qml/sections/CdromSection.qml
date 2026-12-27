// 设置 › 硬件 › CD/DVD（以光驱为中心，2026-12-27 重设计）
// 结构：当前光驱卡 → 两个来源入口（应用内 ISO 镜像库 / deepin 系统文件管理器）→「准备挂载」确认 →
//       手动输入路径折叠（高级）。挂载/弹出即时生效，不进入事务脏状态；页脚由 ConfigDialog 按页切换。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

ScrollView {
    id: root
    objectName: "cdromSectionScroll"
    property string mode: "cdrom"
    contentWidth: availableWidth
    clip: true

    // 页面级反馈：由 ConfigDialog 的 OperationToast 呈现；导航摘要回写左侧「CD/DVD」副标题。
    signal toastRequested(string message, string kind)
    signal navStatusChanged(string text)
    signal popupOpenChanged(bool open)

    /* ============================================================
       设备与镜像库数据
       ============================================================ */
    readonly property var cdromDisks: {
        var out = []
        if (typeof ConfigCtl === "undefined" || !ConfigCtl || !ConfigCtl.disks)
            return out
        var list = ConfigCtl.disks
        for (var i = 0; i < list.length; ++i) {
            if (list[i].isCdrom === true)
                out.push(list[i])
        }
        return out
    }
    readonly property var cdromInfo: {
        var list = root.cdromDisks
        var first = null
        for (var i = 0; i < list.length; ++i) {
            if (String(list[i].path || "") !== "")
                return list[i]
            if (first === null)
                first = list[i]
        }
        return first
    }
    readonly property string mountedPath: (root.cdromInfo && root.cdromInfo.path)
                                         ? String(root.cdromInfo.path) : ""
    readonly property string deviceLabel: {
        if (!root.cdromInfo)
            return ""
        var target = String(root.cdromInfo.target || "")
        var bus = String(root.cdromInfo.bus || "").toUpperCase()
        if (target === "" && bus === "")
            return ""
        return bus !== "" ? (target + " · " + bus) : target
    }
    readonly property var libraryEntries: {
        if (typeof IsoCtl === "undefined" || !IsoCtl || !IsoCtl.entries)
            return []
        return IsoCtl.entries
    }
    readonly property var mountedEntry: {
        var p = root.mountedPath
        var list = root.libraryEntries
        if (p === "")
            return null
        for (var i = 0; i < list.length; ++i) {
            if (String(list[i].path || "") === p)
                return list[i]
        }
        return null
    }
    readonly property string mountedName: root.mountedPath !== ""
                                         ? root.mountedPath.split("/").pop() : ""
    readonly property string mountedSizeText: {
        if (root.mountedPath === "")
            return ""
        if (root.mountedEntry && root.mountedEntry.sizeText)
            return String(root.mountedEntry.sizeText)
        if (typeof ConfigCtl !== "undefined" && ConfigCtl) {
            var info = ConfigCtl.isoFileInfo(root.mountedPath)
            if (info && info.exists === true)
                return String(info.sizeText || "")
        }
        return ""
    }
    readonly property string mountedMeta: root.mountedSizeText !== ""
                                         ? (root.mountedSizeText + " · " + qsTr("只读镜像"))
                                         : qsTr("只读镜像")

    /* ============================================================
       页面状态
       ============================================================ */
    property bool hasPending: pendingPath !== ""
    property string pendingPath: ""
    property string pendingName: ""
    property string pendingSizeText: ""
    property string pendingDetail: ""
    property string pendingSource: ""
    property bool pendingBusy: false
    property string pendingBusyName: ""
    property string pendingError: ""
    property var pendingAccess: ({})
    property bool granting: false
    property bool ejectBusy: false
    property string sourceError: ""
    property bool fileDialogBusy: false
    // 手动路径区「浏览…」进行中标记：选中结果回填 manualInput 而非进入待挂载流程。
    property bool manualBrowsePending: false
    property string manualError: ""
    property bool advOpen: false
    property string _navStatus: ""

    readonly property string pendingSourceLabel: {
        switch (pendingSource) {
        case "library": return qsTr("ISO 镜像库")
        case "manual":  return qsTr("手动输入")
        default:        return qsTr("本地文件")
        }
    }
    readonly property string pendingMeta: {
        var parts = []
        parts.push(root.pendingSizeText !== "" ? root.pendingSizeText : qsTr("大小待读取"))
        if (root.pendingDetail !== "")
            parts.push(root.pendingDetail)
        return parts.join(" · ")
    }
    readonly property bool pendingAlreadyMounted: {
        return root.hasPending && root.mountedPath !== ""
               && root.mountedPath === root.pendingPath
    }
    readonly property bool needsPermission: {
        return root.hasPending && root.pendingAccess
               && root.pendingAccess.exists === true
               && root.pendingAccess.readable === false
    }
    readonly property bool pendingGrantRequiresAdmin: {
        return root.needsPermission && root.pendingAccess
               && root.pendingAccess.requiresAdmin === true
    }
    readonly property bool pendingFileOk: {
        if (!root.hasPending)
            return false
        if (!root.pendingAccess || root.pendingAccess.exists === undefined)
            return true
        return root.pendingAccess.exists === true && root.pendingAccess.isIso !== false
    }
    readonly property bool canMount: {
        return root.hasPending && root.pendingFileOk && !root.pendingBusy
               && !root.pendingAlreadyMounted && !root.needsPermission
               && !root.granting && !root.ejectBusy
    }
    readonly property bool sourceEnabled: {
        return !root.pendingBusy && !root.ejectBusy && !root.fileDialogBusy
    }

    /* ============================================================
       工具函数
       ============================================================ */
    function shortPath(path) {
        var parts = String(path || "").split("/").filter(function(s) { return s.length > 0 })
        if (parts.length <= 3)
            return String(path || "")
        return "…/" + parts.slice(-3).join("/")
    }
    function fileNameOf(path) {
        var parts = String(path || "").replace(/\/+$/, "").split("/")
        return parts[parts.length - 1] || String(path || "")
    }
    function notify(message, kind) {
        if (message)
            root.toastRequested(message, kind || "success")
    }
    function syncNavStatus() {
        // 直接读 pendingPath 而非派生 hasPending：onPendingPathChanged 可能早于绑定重算。
        var text = root.pendingPath !== "" ? qsTr("待挂载")
                 : (root.mountedPath !== "" ? qsTr("已挂载") : qsTr("光驱为空"))
        if (root._navStatus === text)
            return
        root._navStatus = text
        root.navStatusChanged(text)
    }
    function focusMountButton() {
        Qt.callLater(function() {
            if (mountBtn && root.pendingPath !== "")
                mountBtn.forceActiveFocus()
        })
    }

    function clearPending() {
        root.pendingPath = ""
        root.pendingName = ""
        root.pendingSizeText = ""
        root.pendingDetail = ""
        root.pendingSource = ""
        root.pendingBusy = false
        root.pendingBusyName = ""
        root.pendingError = ""
        root.pendingAccess = ({})
        root.granting = false
    }

    function refreshPendingAccess() {
        if (root.pendingPath === "" || typeof IsoCtl === "undefined" || !IsoCtl) {
            root.pendingAccess = ({})
            return
        }
        root.pendingAccess = IsoCtl.checkIsoAccess(root.pendingPath)
    }

    function setPending(path, fileName, sizeText, detail, sourceKey) {
        root.clearPending()
        root.sourceError = ""
        root.manualError = ""
        root.pendingPath = String(path || "")
        root.pendingName = (fileName !== undefined && fileName !== "") ? String(fileName)
                                                                      : root.fileNameOf(path)
        root.pendingSizeText = String(sizeText || "")
        root.pendingDetail = String(detail || "")
        root.pendingSource = String(sourceKey || "file")
        root.refreshPendingAccess()
        root.focusMountButton()
    }

    function openLibraryPicker() {
        if (!root.sourceEnabled)
            return
        root.sourceError = ""
        if (typeof IsoCtl !== "undefined" && IsoCtl)
            IsoCtl.refresh()
        libraryDialog.openFor(root.pendingSource === "library" ? root.pendingPath : "")
    }

    function openLocalPicker() {
        if (!root.sourceEnabled)
            return
        root.sourceError = ""
        if (typeof ConfigCtl === "undefined" || !ConfigCtl) {
            root.sourceError = qsTr("配置控制器不可用，无法打开系统文件管理器。")
            return
        }
        var start = (typeof Settings !== "undefined" && Settings) ? Settings.isoStartDir() : ""
        var initial = root.pendingSource === "file" ? root.pendingPath : ""
        root.fileDialogBusy = true
        ConfigCtl.browseIsoFile(qsTr("选择 ISO 镜像"), start, initial,
                                [qsTr("ISO 镜像 (*.iso)"), qsTr("所有文件 (*)")])
    }

    // 手动路径区的「浏览…」：同样调起 deepin 系统文件选择器，但结果回填手动输入框，
    // 由用户再点「使用此路径」确认。
    function browseManualPath() {
        if (!root.sourceEnabled)
            return
        root.sourceError = ""
        if (typeof ConfigCtl === "undefined" || !ConfigCtl) {
            root.sourceError = qsTr("配置控制器不可用，无法打开系统文件管理器。")
            return
        }
        var start = (typeof Settings !== "undefined" && Settings) ? Settings.isoStartDir() : ""
        root.manualBrowsePending = true
        root.fileDialogBusy = true
        ConfigCtl.browseIsoFile(qsTr("选择 ISO 镜像"), start, "",
                                [qsTr("ISO 镜像 (*.iso)"), qsTr("所有文件 (*)")])
    }

    function acceptSystemFile(path) {
        if (!path)
            return
        var info = (typeof ConfigCtl !== "undefined" && ConfigCtl) ? ConfigCtl.isoFileInfo(path) : ({})
        if (!info || info.exists !== true) {
            root.sourceError = qsTr("找不到所选 ISO 文件，请重新选择。")
            return
        }
        if (info.isIso !== true) {
            root.sourceError = qsTr("仅支持 .iso 镜像文件，请重新选择。")
            return
        }
        var dir = String(path).substring(0, String(path).lastIndexOf("/"))
        if (dir !== "" && typeof Settings !== "undefined" && Settings)
            Settings.applyIsoDirectory(dir)
        root.setPending(String(info.path || path), String(info.fileName || root.fileNameOf(path)),
                        String(info.sizeText || ""), qsTr("仅本次使用"), "file")
    }

    function mountPending() {
        if (!root.canMount) {
            if (root.pendingAlreadyMounted)
                root.notify(qsTr("这张镜像已经在光驱中。"), "warning")
            return
        }
        if (typeof ConfigCtl === "undefined" || !ConfigCtl) {
            root.pendingError = qsTr("配置控制器不可用。")
            return
        }
        root.pendingError = ""
        root.pendingBusyName = root.pendingName
        root.pendingBusy = true
        var err = ConfigCtl.insertMedia(root.pendingPath)
        if (err !== "") {
            root.pendingBusy = false
            root.pendingBusyName = ""
            root.pendingError = err
            root.notify(err, "danger")
        }
    }

    function ejectMounted() {
        if (root.ejectBusy || root.mountedPath === "" || root.pendingBusy)
            return
        if (typeof ConfigCtl === "undefined" || !ConfigCtl)
            return
        root.pendingError = ""
        root.ejectBusy = true
        var err = ConfigCtl.ejectMedia()
        if (err !== "") {
            root.ejectBusy = false
            root.pendingError = err
            root.notify(err, "danger")
        }
    }

    function copyMountedPath() {
        if (root.mountedPath === "")
            return
        clipboard.text = root.mountedPath
        clipboard.selectAll()
        clipboard.copy()
        clipboard.text = ""
        root.notify(qsTr("已复制完整镜像路径"), "success")
    }

    function grantPendingAccess() {
        if (root.granting || root.pendingPath === "" || typeof IsoCtl === "undefined" || !IsoCtl)
            return
        root.granting = true
        root.pendingError = ""
        IsoCtl.grantIsoAccess(root.pendingPath)
    }

    function handleStatusMessage(msg) {
        var message = msg === undefined || msg === null ? "" : String(msg)
        if (root.pendingBusy) {
            if (message === "")
                return
            if (message.indexOf("已更换安装介质") >= 0) {
                var name = root.pendingBusyName || root.pendingName
                root.clearPending()
                root.notify(qsTr("已挂载「%1」").arg(name), "success")
            } else {
                root.pendingBusy = false
                root.pendingBusyName = ""
                root.pendingError = message
                root.notify(message, "danger")
            }
            return
        }
        if (root.ejectBusy) {
            if (message === "")
                return
            if (message.indexOf("已弹出光驱") >= 0) {
                root.ejectBusy = false
                root.notify(qsTr("已弹出光驱"), "success")
            } else {
                root.ejectBusy = false
                root.pendingError = message
                root.notify(message, "danger")
            }
        }
    }

    function handleMountedPathChange() {
        root.syncNavStatus()
        if (root.pendingBusy && root.pendingPath !== "" && root.mountedPath === root.pendingPath) {
            var name = root.pendingBusyName || root.pendingName
            root.clearPending()
            root.notify(qsTr("已挂载「%1」").arg(name), "success")
        }
    }

    function toggleAdvanced() {
        root.advOpen = !root.advOpen
        root.manualError = ""
        if (root.advOpen)
            Qt.callLater(function() { if (manualInput) manualInput.forceActiveFocus() })
    }

    function useManualPath() {
        var raw = manualInput.text.trim()
        root.manualError = ""
        if (raw === "") {
            root.manualError = qsTr("请输入 ISO 文件路径")
            manualInput.forceActiveFocus()
            return
        }
        if (raw.toLowerCase().slice(-4) !== ".iso") {
            root.manualError = qsTr("路径需以 .iso 结尾，例如 /home/user/image.iso")
            manualInput.forceActiveFocus()
            return
        }
        var info = (typeof ConfigCtl !== "undefined" && ConfigCtl) ? ConfigCtl.isoFileInfo(raw) : ({})
        if (!info || info.exists !== true) {
            root.manualError = qsTr("找不到该 ISO 文件，请检查路径")
            manualInput.forceActiveFocus()
            return
        }
        root.advOpen = false
        manualInput.text = ""
        root.setPending(String(info.path || raw), String(info.fileName || root.fileNameOf(raw)),
                        String(info.sizeText || ""), qsTr("仅本次使用"), "manual")
    }

    onPendingPathChanged: root.syncNavStatus()
    onMountedPathChanged: root.handleMountedPathChange()
    Component.onCompleted: root.syncNavStatus()

    Connections {
        target: (typeof ConfigCtl !== "undefined" && ConfigCtl) ? ConfigCtl : null
        function onStatusMessageChanged() {
            root.handleStatusMessage(ConfigCtl ? ConfigCtl.statusMessage : "")
        }
        function onIsoFileDialogSelected(path) {
            root.fileDialogBusy = false
            if (root.manualBrowsePending) {
                root.manualBrowsePending = false
                manualInput.text = String(path || "")
                manualInput.focus = true
                return
            }
            root.acceptSystemFile(String(path || ""))
        }
        function onIsoFileDialogRejected() {
            root.fileDialogBusy = false
            root.manualBrowsePending = false
        }
        function onIsoFileDialogFailed(message) {
            root.fileDialogBusy = false
            root.manualBrowsePending = false
            root.sourceError = String(message || qsTr("无法打开 deepin 文件管理器。"))
            root.notify(root.sourceError, "danger")
        }
    }

    Connections {
        target: (typeof IsoCtl !== "undefined" && IsoCtl) ? IsoCtl : null
        function onIsoAccessFinished(path, ok, message) {
            if (root.pendingPath === "" || String(path) !== root.pendingPath)
                return
            root.granting = false
            root.refreshPendingAccess()
            if (ok) {
                root.pendingError = ""
            } else {
                root.pendingError = message || qsTr("授权失败")
                root.notify(root.pendingError, "danger")
            }
        }
    }

    // 隐藏剪贴板载体：用于「复制完整路径」。
    TextEdit {
        id: clipboard
        visible: false
        width: 1
        height: 1
    }

    /* ============================================================
       页面主体
       ============================================================ */
    ColumnLayout {
        id: page
        width: root.availableWidth
        spacing: Tokens.spacing(3)

        // 页头：标题只出现一次 + 即时生效徽标
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Text {
                    objectName: "cdromPageTitle"
                    text: qsTr("CD/DVD")
                    color: Tokens.textPrimary
                    font.pixelSize: Tokens.fontHero
                    font.bold: true
                }
                Rectangle {
                    implicitWidth: liveRow.implicitWidth + 16
                    implicitHeight: 22
                    radius: 11
                    color: Tokens.surface
                    border.width: 1
                    border.color: Tokens.border
                    RowLayout {
                        id: liveRow
                        anchors.centerIn: parent
                        spacing: 4
                        Icon {
                            name: "bolt"
                            size: Tokens.iconSm
                            color: Tokens.brand
                        }
                        Text {
                            objectName: "cdromLiveChipText"
                            text: qsTr("即时生效 · 无需保存")
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontCaption
                        }
                    }
                }
                Item { Layout.fillWidth: true }
            }
            Text {
                objectName: "cdromPageSubtitle"
                Layout.fillWidth: true
                text: qsTr("查看当前光盘，从 ISO 镜像库选择，或交给系统文件管理器挑选本地 ISO。")
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontSmall
                wrapMode: Text.Wrap
            }
        }

        // 当前光驱卡
        Rectangle {
            id: driveCard
            objectName: "cdromCard"
            Layout.fillWidth: true
            implicitHeight: driveColumn.implicitHeight + 26
            radius: Tokens.radiusLg
            color: Tokens.surface
            border.width: root.mountedPath !== "" ? 1 : 0
            border.color: Tokens.border

            DashedBorder {
                anchors.fill: parent
                visible: root.mountedPath === ""
                cornerRadius: driveCard.radius
                color: Tokens.borderStrong
            }

            ColumnLayout {
                id: driveColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                anchors.topMargin: 13
                spacing: 9

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 7
                    Text {
                        text: qsTr("当前光驱")
                        color: Tokens.textPrimary
                        font.pixelSize: Tokens.fontLabel
                        font.bold: true
                    }
                    Rectangle {
                        visible: root.deviceLabel !== ""
                        implicitWidth: deviceText.implicitWidth + 12
                        implicitHeight: 20
                        radius: Tokens.radiusSm
                        color: Tokens.surface2
                        border.width: 1
                        border.color: Tokens.border
                        Text {
                            id: deviceText
                            anchors.centerIn: parent
                            text: root.deviceLabel
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontCaption
                            font.family: Tokens.monoFamily
                        }
                    }
                    Item { Layout.fillWidth: true }
                    Rectangle {
                        implicitWidth: statusRow.implicitWidth + 16
                        implicitHeight: 22
                        radius: 11
                        color: root.mountedPath !== "" ? Tokens.successBg : Tokens.surface2
                        border.width: 1
                        border.color: root.mountedPath !== "" ? Tokens.successBg : Tokens.border
                        RowLayout {
                            id: statusRow
                            anchors.centerIn: parent
                            spacing: 5
                            Rectangle {
                                width: 5
                                height: 5
                                radius: 2.5
                                color: root.mountedPath !== "" ? Tokens.success : "transparent"
                                border.width: root.mountedPath !== "" ? 0 : 1
                                border.color: Tokens.textSecondary
                            }
                            Text {
                                objectName: "cdromStatusText"
                                text: root.mountedPath !== "" ? qsTr("已挂载") : qsTr("光驱为空")
                                color: root.mountedPath !== "" ? Tokens.success : Tokens.textSecondary
                                font.pixelSize: Tokens.fontCaption
                                font.bold: root.mountedPath !== ""
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    Rectangle {
                        Layout.preferredWidth: 54
                        Layout.preferredHeight: 54
                        Layout.alignment: Qt.AlignVCenter
                        radius: Tokens.radiusLg
                        color: root.mountedPath !== "" ? Tokens.brandWeak : Tokens.surface2
                        border.width: 1
                        border.color: root.mountedPath !== "" ? Tokens.brandWeak : Tokens.border
                        Icon {
                            anchors.centerIn: parent
                            name: "disc"
                            size: root.mountedPath !== "" ? 28 : 24
                            color: root.mountedPath !== "" ? Tokens.brand : Tokens.textTertiary
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 1

                        Text {
                            objectName: "cdromMountedName"
                            visible: root.mountedPath !== ""
                            Layout.fillWidth: true
                            text: root.mountedName
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontBody
                            font.bold: true
                            elide: Text.ElideMiddle
                        }
                        Text {
                            objectName: "cdromMountedMeta"
                            visible: root.mountedPath !== ""
                            Layout.fillWidth: true
                            text: root.mountedMeta
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontCaption
                            elide: Text.ElideRight
                        }
                        RowLayout {
                            visible: root.mountedPath !== ""
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                objectName: "cdromMountedPath"
                                Layout.fillWidth: true
                                text: root.shortPath(root.mountedPath)
                                color: Tokens.textTertiary
                                font.pixelSize: Tokens.fontCaption
                                font.family: Tokens.monoFamily
                                elide: Text.ElideMiddle
                            }
                            D.Button {
                                objectName: "cdromCopyPathButton"
                                flat: true
                                iconName: "copy"
                                iconSize: Tokens.iconSm
                                height: 22
                                leftPadding: 4
                                rightPadding: 4
                                Accessible.name: qsTr("复制完整镜像路径")
                                onClicked: root.copyMountedPath()
                            }
                        }

                        Text {
                            objectName: "cdromEmptyTitle"
                            visible: root.mountedPath === ""
                            Layout.fillWidth: true
                            text: qsTr("光驱里还没有光盘")
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontBody
                            font.bold: true
                        }
                        Text {
                            objectName: "cdromEmptyDesc"
                            visible: root.mountedPath === ""
                            Layout.fillWidth: true
                            text: qsTr("从下方选择一个 ISO 镜像，挂载后立即可用。")
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontSmall
                            wrapMode: Text.Wrap
                        }
                    }

                    D.Button {
                        objectName: "ejectMediaButton"
                        visible: root.mountedPath !== ""
                        Layout.alignment: Qt.AlignVCenter
                        text: root.ejectBusy ? qsTr("正在弹出…") : qsTr("弹出光驱")
                        iconName: "eject"
                        height: Tokens.controlHeightMd
                        leftPadding: 10
                        rightPadding: 11
                        enabled: root.mountedPath !== "" && !root.ejectBusy && !root.pendingBusy
                        onClicked: root.ejectMounted()
                    }
                }
            }
        }

        // 来源区标题
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Text {
                objectName: "cdromSourceTitle"
                text: qsTr("选择 ISO 镜像")
                color: Tokens.textPrimary
                font.pixelSize: Tokens.fontLabel
                font.bold: true
            }
            Item { Layout.fillWidth: true }
            Text {
                text: qsTr("选中后再确认挂载")
                color: Tokens.textTertiary
                font.pixelSize: Tokens.fontCaption
            }
        }

        // 双来源入口：应用内 ISO 镜像库 / deepin 系统文件管理器
        GridLayout {
            id: sourceGrid
            Layout.fillWidth: true
            columns: sourceGrid.width < 560 * Math.max(1.0, Tokens.fontScale) ? 1 : 2
            columnSpacing: 10
            rowSpacing: 10

            CdromSourceCard {
                id: librarySource
                objectName: "pickFromLibraryButton"
                Layout.fillWidth: true
                iconName: "library"
                title: qsTr("ISO 镜像库")
                badgeText: qsTr("推荐")
                description: qsTr("从已扫描或已入池的镜像中选择")
                enabled: root.sourceEnabled
                onClicked: root.openLibraryPicker()
            }
            CdromSourceCard {
                id: fileSource
                objectName: "browseIsoButton"
                Layout.fillWidth: true
                iconName: "folder"
                title: qsTr("浏览本地文件…")
                description: qsTr("由 deepin 文件管理器选择 .iso")
                enabled: root.sourceEnabled
                onClicked: root.openLocalPicker()
            }
        }

        // 系统文件对话框失败/无效文件提示
        RowLayout {
            visible: root.sourceError !== ""
            Layout.fillWidth: true
            spacing: 6
            Icon {
                name: "alert"
                size: Tokens.iconSm
                color: Tokens.danger
                Layout.alignment: Qt.AlignTop
            }
            Text {
                objectName: "cdromSourceError"
                Layout.fillWidth: true
                text: root.sourceError
                color: Tokens.danger
                font.pixelSize: Tokens.fontSmall
                wrapMode: Text.Wrap
            }
        }

        // 未选择镜像：虚线占位
        Rectangle {
            objectName: "pendingPlaceholder"
            visible: !root.hasPending
            Layout.fillWidth: true
            implicitHeight: 50
            radius: Tokens.radiusLg
            color: "transparent"
            DashedBorder {
                anchors.fill: parent
                cornerRadius: parent.radius
                color: Tokens.borderStrong
            }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 8
                Rectangle {
                    Layout.preferredWidth: 22
                    Layout.preferredHeight: 22
                    radius: 11
                    color: Tokens.surface
                    border.width: 1
                    border.color: Tokens.border
                    Icon {
                        anchors.centerIn: parent
                        name: "arrow-down"
                        size: Tokens.iconSm
                        color: Tokens.textTertiary
                    }
                }
                Text {
                    Layout.fillWidth: true
                    text: qsTr("选择镜像后，在这里确认并挂载到光驱")
                    color: Tokens.textTertiary
                    font.pixelSize: Tokens.fontSmall
                    elide: Text.ElideRight
                }
            }
        }

        // 已选择待挂载：确认条 + 权限提示
        ColumnLayout {
            objectName: "pendingMountGroup"
            visible: root.hasPending
            Layout.fillWidth: true
            spacing: 8

            Rectangle {
                objectName: "pendingMountPanel"
                Layout.fillWidth: true
                implicitHeight: pendingRow.implicitHeight + 22
                radius: Tokens.radiusLg
                color: Tokens.brandWeak
                border.width: 1
                border.color: Tokens.alphaColor(Tokens.brand, 0.36)

                RowLayout {
                    id: pendingRow
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 12
                    anchors.rightMargin: 11
                    spacing: 10

                    Rectangle {
                        Layout.preferredWidth: 36
                        Layout.preferredHeight: 36
                        Layout.alignment: Qt.AlignVCenter
                        radius: Tokens.radiusMd
                        color: Tokens.surface
                        border.width: 1
                        border.color: Tokens.alphaColor(Tokens.brand, 0.36)
                        Icon {
                            anchors.centerIn: parent
                            name: "disc"
                            size: Tokens.iconXl
                            color: Tokens.brand
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 1

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 5
                            Text {
                                objectName: "pendingStateText"
                                text: root.pendingAlreadyMounted ? qsTr("已在光驱中")
                                      : (root.pendingBusy ? qsTr("正在挂载到光驱…") : qsTr("准备挂载"))
                                color: Tokens.selectedFg
                                font.pixelSize: Tokens.fontCaption
                                font.bold: true
                            }
                            Text {
                                text: "·"
                                color: Tokens.selectedFg
                                opacity: 0.6
                                font.pixelSize: Tokens.fontCaption
                            }
                            Text {
                                objectName: "pendingSourceText"
                                Layout.fillWidth: true
                                text: qsTr("来自 %1").arg(root.pendingSourceLabel)
                                color: Tokens.selectedFg
                                font.pixelSize: Tokens.fontCaption
                                elide: Text.ElideRight
                            }
                        }
                        Text {
                            objectName: "pendingIsoName"
                            Layout.fillWidth: true
                            text: root.pendingName
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontLabel
                            font.bold: true
                            elide: Text.ElideMiddle
                        }
                        Text {
                            objectName: "pendingIsoMeta"
                            Layout.fillWidth: true
                            text: root.pendingMeta
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontCaption
                            elide: Text.ElideRight
                        }
                    }

                    RowLayout {
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 6
                        D.Button {
                            objectName: "cancelPendingButton"
                            text: qsTr("取消")
                            flat: true
                            height: Tokens.controlHeightSm
                            leftPadding: 8
                            rightPadding: 8
                            enabled: !root.pendingBusy
                            onClicked: {
                                root.clearPending()
                                Qt.callLater(function() { if (librarySource) librarySource.forceActiveFocus() })
                            }
                        }
                        D.Button {
                            id: mountBtn
                            objectName: "insertMediaButton"
                            text: root.pendingAlreadyMounted ? qsTr("已在光驱中")
                                  : (root.pendingBusy ? qsTr("正在挂载…") : qsTr("挂载到光驱"))
                            highlighted: true
                            height: Tokens.controlHeightSm
                            iconName: root.pendingAlreadyMounted ? "check" : "disc"
                            iconSize: Tokens.iconMd
                            leftPadding: 10
                            rightPadding: 11
                            enabled: root.canMount
                            onClicked: root.mountPending()
                        }
                    }
                }
            }

            // QEMU 只读授权：本地 / 手动路径镜像对 QEMU 用户不可读时就地申请，不弹额外窗口
            Rectangle {
                objectName: "pendingPermissionPanel"
                visible: root.needsPermission
                Layout.fillWidth: true
                implicitHeight: permissionColumn.implicitHeight + 22
                radius: Tokens.radiusMd
                color: Tokens.warningBg
                border.width: 1
                border.color: Tokens.alphaColor(Tokens.warning, 0.45)

                ColumnLayout {
                    id: permissionColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    anchors.topMargin: 10
                    spacing: 5

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Icon {
                            name: "alert"
                            size: Tokens.iconMd
                            color: Tokens.warning
                            Layout.alignment: Qt.AlignTop
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("QEMU 当前无法读取此文件，需要授予只读访问权限。")
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontLabel
                            font.bold: true
                            wrapMode: Text.Wrap
                        }
                    }
                    Text {
                        objectName: "pendingPermissionSummary"
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: (root.pendingAccess && root.pendingAccess.summary)
                              ? root.pendingAccess.summary.join("\n") : ""
                        color: Tokens.textSecondary
                        font.pixelSize: Tokens.fontCaption
                        wrapMode: Text.Wrap
                        lineHeight: 1.15
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        D.Button {
                            objectName: "pendingGrantButton"
                            text: root.granting ? qsTr("正在申请授权…")
                                  : (root.pendingGrantRequiresAdmin
                                     ? qsTr("允许 QEMU 读取（需管理员授权）")
                                     : qsTr("允许 QEMU 读取此文件"))
                            highlighted: true
                            height: Tokens.controlHeightSm
                            leftPadding: 10
                            rightPadding: 10
                            enabled: !root.granting
                            onClicked: root.grantPendingAccess()
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: root.pendingGrantRequiresAdmin && !root.granting
                            text: qsTr("将弹出系统授权窗口")
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontCaption
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }

        // 挂载 / 弹出 / 授权错误（独立于待挂载组，空光驱弹出失败时也可见）
        RowLayout {
            visible: root.pendingError !== ""
            Layout.fillWidth: true
            spacing: 6
            Icon {
                name: "alert"
                size: Tokens.iconSm
                color: Tokens.danger
                Layout.alignment: Qt.AlignTop
            }
            Text {
                objectName: "pendingErrorText"
                Layout.fillWidth: true
                text: root.pendingError
                color: Tokens.danger
                font.pixelSize: Tokens.fontSmall
                wrapMode: Text.Wrap
            }
        }

        // 高级：手动输入 ISO 路径（默认折叠）
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            Rectangle {
                id: advToggle
                objectName: "manualPathToggle"
                Layout.fillWidth: true
                implicitHeight: 27
                radius: Tokens.radiusSm
                color: toggleMouse.containsMouse ? Tokens.hover : "transparent"
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("手动输入 ISO 路径")
                Accessible.checked: root.advOpen
                signal clicked()
                onClicked: root.toggleAdvanced()
                Keys.onReturnPressed: advToggle.clicked()
                Keys.onEnterPressed: advToggle.clicked()
                Keys.onSpacePressed: advToggle.clicked()

                RowLayout {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 2
                    spacing: 5
                    Icon {
                        name: "chev"
                        size: Tokens.iconSm
                        color: Tokens.textSecondary
                        rotation: root.advOpen ? 90 : 0
                        Behavior on rotation { NumberAnimation { duration: 120 } }
                    }
                    Text {
                        text: qsTr("手动输入 ISO 路径")
                        color: Tokens.textSecondary
                        font.pixelSize: Tokens.fontSmall
                    }
                    Rectangle {
                        implicitWidth: advBadge.implicitWidth + 10
                        implicitHeight: 18
                        radius: Tokens.radiusSm
                        color: Tokens.surface2
                        border.width: 1
                        border.color: Tokens.border
                        Text {
                            id: advBadge
                            anchors.centerIn: parent
                            text: qsTr("高级")
                            color: Tokens.textTertiary
                            font.pixelSize: Tokens.fontMicro
                        }
                    }
                }

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -Tokens.focusRingWidth
                    radius: parent.radius + Tokens.focusRingWidth
                    color: "transparent"
                    border.width: Tokens.focusRingWidth
                    border.color: Tokens.focusRing
                    visible: parent.activeFocus
                    z: 5
                }
                MouseArea {
                    id: toggleMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: advToggle.clicked()
                }
            }

            Rectangle {
                id: manualBody
                objectName: "manualPathBody"
                visible: root.advOpen
                Layout.fillWidth: true
                Layout.topMargin: 6
                implicitHeight: manualColumn.implicitHeight + 20
                radius: Tokens.radiusMd
                color: Tokens.surface2
                border.width: 1
                border.color: Tokens.border

                ColumnLayout {
                    id: manualColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    anchors.topMargin: 10
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Tokens.controlHeightMd
                            radius: Tokens.radiusSm
                            color: Tokens.surface
                            border.width: 1
                            border.color: root.manualError !== "" ? Tokens.danger
                                          : (manualInput.activeFocus ? Tokens.brand : Tokens.borderStrong)

                            TextInput {
                                id: manualInput
                                objectName: "manualIsoPathField"
                                anchors.fill: parent
                                anchors.leftMargin: 9
                                anchors.rightMargin: 9
                                verticalAlignment: TextInput.AlignVCenter
                                color: Tokens.textPrimary
                                selectionColor: Tokens.brand
                                selectedTextColor: Tokens.inverseText
                                font.pixelSize: Tokens.fontSmall
                                font.family: Tokens.monoFamily
                                clip: true
                                selectByMouse: true
                                Accessible.role: Accessible.EditableText
                                Accessible.name: qsTr("ISO 路径")
                                onTextChanged: if (root.manualError !== "") root.manualError = ""
                                Keys.onReturnPressed: root.useManualPath()
                                Keys.onEnterPressed: root.useManualPath()
                                Keys.onEscapePressed: {
                                    root.advOpen = false
                                    root.manualError = ""
                                }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: manualInput.text.length === 0
                                    text: "/path/to/image.iso"
                                    color: Tokens.textTertiary
                                    font.pixelSize: Tokens.fontSmall
                                    font.family: Tokens.monoFamily
                                }
                            }
                        }
                        D.Button {
                            objectName: "manualPathBrowseButton"
                            text: qsTr("浏览…")
                            height: Tokens.controlHeightMd
                            leftPadding: 11
                            rightPadding: 11
                            enabled: !root.pendingBusy && !root.ejectBusy && !root.fileDialogBusy
                            onClicked: root.browseManualPath()
                        }
                        D.Button {
                            objectName: "manualPathUseButton"
                            text: qsTr("使用此路径")
                            height: Tokens.controlHeightMd
                            leftPadding: 11
                            rightPadding: 11
                            enabled: !root.pendingBusy && !root.ejectBusy
                            onClicked: root.useManualPath()
                        }
                    }

                    RowLayout {
                        visible: root.manualError !== ""
                        Layout.fillWidth: true
                        spacing: 5
                        Icon {
                            name: "alert"
                            size: Tokens.iconSm
                            color: Tokens.danger
                            Layout.alignment: Qt.AlignTop
                        }
                        Text {
                            objectName: "manualPathError"
                            Layout.fillWidth: true
                            text: root.manualError
                            color: Tokens.danger
                            font.pixelSize: Tokens.fontSmall
                            wrapMode: Text.Wrap
                        }
                    }

                    Text {
                        objectName: "manualIsoHint"
                        Layout.fillWidth: true
                        text: qsTr("适合已拿到完整路径的高级用户；本地路径仅本次使用，不会写入 ISO 镜像库。")
                        color: Tokens.textTertiary
                        font.pixelSize: Tokens.fontCaption
                        wrapMode: Text.Wrap
                    }
                }
            }
        }

        // 页脚提示：低频说明收为一行
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 2
            spacing: 6
            Icon {
                name: "info"
                size: Tokens.iconSm
                color: Tokens.textTertiary
                Layout.alignment: Qt.AlignTop
            }
            Text {
                objectName: "cdromPageTip"
                Layout.fillWidth: true
                text: qsTr("ISO 镜像库中的镜像可重复使用；本地文件由 deepin 文件管理器选择，仅本次使用。")
                color: Tokens.textTertiary
                font.pixelSize: Tokens.fontCaption
                wrapMode: Text.Wrap
            }
        }
    }

    // ISO 镜像库单层弹层（覆盖整个设置窗口）
    IsoLibraryDialog {
        id: libraryDialog
        entries: root.libraryEntries
        mountedPath: root.mountedPath
        onAboutToShow: root.popupOpenChanged(true)
        onAboutToHide: root.popupOpenChanged(false)
        onIsoChosen: function(path, fileName, sizeText, source) {
            root.setPending(path, fileName, sizeText, source, "library")
        }
    }
}
