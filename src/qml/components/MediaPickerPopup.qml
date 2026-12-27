// 公共 ISO 选择弹层（ISO 库 / 设置 / 控制台复用）。
// 支持直接点选 ISO 库、浏览本地文件、拖拽本地 .iso；本地文件不入库。
// QEMU 读不到所选文件时先显示最小只读授权提示，不自动复制。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "."

Item {
    id: root
    objectName: "mediaPickerPopup"
    visible: false
    z: 70

    property string isoPath: ""
    property string selectedIso: ""
    property bool selectedInLibrary: false
    property string selectedTarget: ""
    property string query: ""
    property string errorText: ""
    property var accessInfo: ({})
    property bool granting: false
    property string accessError: ""
    property string chooseError: ""
    // 多实例共存时给内部 objectName 加前缀（主窗口入口用 "main"，避免与页面内实例重名）。
    property string namePrefix: ""
    // 非空时锁定目标虚拟机（设置 › CD/DVD 场景固定为当前配置的 VM，隐藏目标列表）。
    property string fixedTarget: ""
    // 插入成功信号（供嵌入方回填路径/状态）。
    signal inserted(string target, string isoPath)

    readonly property var targets: (typeof IsoCtl !== "undefined" && IsoCtl) ? IsoCtl.targets : []
    readonly property var candidates: {
        if (typeof IsoCtl === "undefined" || !IsoCtl)
            return []
        return IsoCtl.mediaCandidates(root.query)
    }
    readonly property bool needsPermission: {
        return root.selectedIso !== "" && root.accessInfo
               && root.accessInfo.exists === true && root.accessInfo.readable === false
    }
    readonly property bool canInsert: {
        return root.selectedTarget !== "" && root.selectedIso !== ""
               && !root.needsPermission && !root.granting
    }

    function openFor(path) {
        if (typeof IsoCtl !== "undefined" && IsoCtl)
            IsoCtl.refresh()
        root.isoPath = path || ""
        root.selectedIso = path || ""
        root.query = ""
        root.errorText = ""
        root.chooseError = ""
        root.accessError = ""
        root.granting = false
        root.updateSelectedSource()
        root.refreshAccess()
        // 固定目标优先；否则默认选中第一个可更换介质的目标
        var pick = root.fixedTarget !== "" ? root.fixedTarget : ""
        if (pick === "") {
            for (var i = 0; i < root.targets.length; ++i) {
                if (root.targets[i].canChangeMedia === true) {
                    pick = root.targets[i].name
                    break
                }
            }
        }
        root.selectedTarget = pick
        root.visible = true
        if (typeof IsoCtl !== "undefined" && IsoCtl)
            IsoCtl.refreshTargets()
    }

    function close() {
        root.visible = false
    }

    function updateSelectedSource() {
        root.selectedInLibrary = false
        if (root.selectedIso === "" || typeof IsoCtl === "undefined" || !IsoCtl)
            return
        var entries = IsoCtl.entries || []
        for (var i = 0; i < entries.length; ++i) {
            if ((entries[i].path || "") === root.selectedIso) {
                root.selectedInLibrary = true
                return
            }
        }
    }

    function refreshAccess() {
        if (root.selectedIso === "" || typeof IsoCtl === "undefined" || !IsoCtl) {
            root.accessInfo = ({})
            return
        }
        root.accessInfo = IsoCtl.checkIsoAccess(root.selectedIso)
    }

    function selectLibrary(path) {
        if (!path)
            return
        root.selectedIso = path
        root.isoPath = path
        root.selectedInLibrary = true
        root.errorText = ""
        root.chooseError = ""
        root.accessError = ""
        root.refreshAccess()
    }

    function selectLocal(path) {
        if (!path)
            return
        root.selectedIso = path
        root.isoPath = path
        root.selectedInLibrary = false
        root.errorText = ""
        root.chooseError = ""
        root.accessError = ""
        root.refreshAccess()
    }

    function clearSelected() {
        root.selectedIso = ""
        root.isoPath = ""
        root.selectedInLibrary = false
        root.accessInfo = ({})
        root.errorText = ""
        root.chooseError = ""
        root.accessError = ""
    }

    function sizeTextOf(path) {
        if (typeof IsoCtl === "undefined" || !IsoCtl)
            return ""
        var entries = IsoCtl.entries || []
        for (var i = 0; i < entries.length; ++i) {
            if ((entries[i].path || "") === path)
                return entries[i].sizeText || ""
        }
        return ""
    }

    function stateText(key) {
        switch (key) {
        case "running": return qsTr("运行中");
        case "paused":  return qsTr("已暂停");
        case "saved":   return qsTr("已保存状态");
        case "crashed": return qsTr("异常");
        case "shutoff": return qsTr("已关机");
        default:        return qsTr("未知");
        }
    }

    Connections {
        target: (typeof IsoCtl !== "undefined" && IsoCtl) ? IsoCtl : null
        function onIsoAccessFinished(path, ok, message) {
            if (!root.visible || path !== root.selectedIso)
                return
            root.granting = false
            root.refreshAccess()
            if (ok) {
                root.accessError = ""
                root.errorText = ""
            } else {
                root.accessError = message || qsTr("授权失败")
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Tokens.scrim
        MouseArea { anchors.fill: parent }

        Rectangle {
            id: dialogCard
            objectName: root.namePrefix + "mediaPickerDialog"
            // 尺寸随可用空间收缩，绝不超出父区域：小窗口（如设置窗口内嵌）不再出现
            // 内容溢出、底部按钮被裁切或与列表空态/搜索行重叠（列表区可压缩）。
            width: Math.min(860, Math.max(0, parent.width - 32))
            height: Math.min(560, Math.max(0, parent.height - 24))
            anchors.centerIn: parent
            radius: Tokens.radiusLg
            color: Tokens.surface
            border.color: Tokens.border
            border.width: 1
            clip: true

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 18
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Icon { name: "disc"; size: Tokens.iconXl; color: Tokens.brand }
                    Text {
                        objectName: root.namePrefix + "mediaPickerTitle"
                        text: qsTr("更换 ISO 镜像")
                        color: Tokens.textPrimary
                        font.pixelSize: Tokens.fontSubtitle
                        font.bold: true
                    }
                    Text {
                        objectName: root.namePrefix + "mediaPickerIso"
                        Layout.fillWidth: true
                        text: root.selectedIso !== "" ? root.selectedIso : qsTr("请选择 ISO 镜像")
                        color: Tokens.textSecondary
                        font.pixelSize: Tokens.fontSmall
                        elide: Text.ElideMiddle
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 14

                    // 左：目标虚拟机（固定目标时隐藏，仅展示 ISO 选择）
                    ColumnLayout {
                        visible: root.fixedTarget === ""
                        Layout.preferredWidth: root.fixedTarget === "" ? 236 : 0
                        Layout.minimumWidth: root.fixedTarget === "" ? 180 : 0
                        Layout.maximumWidth: 236
                        Layout.fillHeight: true
                        spacing: 8
                        Text {
                            text: qsTr("目标虚拟机")
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontSmall
                            font.bold: true
                        }
                        ScrollView {
                            objectName: root.namePrefix + "mediaTargetScroll"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            contentWidth: availableWidth
                            ColumnLayout {
                                width: parent.width
                                spacing: 4
                                Repeater {
                                    model: root.targets
                                    delegate: ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        D.Button {
                                            objectName: root.namePrefix + "mediaTarget_" + (modelData.name || "")
                                            Layout.fillWidth: true
                                            height: Tokens.controlHeightMd
                                            text: (modelData.name || "") + "  ·  " + root.stateText(modelData.stateKey)
                                            enabled: modelData.canChangeMedia === true
                                            checked: root.selectedTarget === modelData.name
                                            onClicked: {
                                                root.selectedTarget = modelData.name || ""
                                                root.errorText = ""
                                            }
                                        }
                                        Text {
                                            objectName: root.namePrefix + "mediaTargetReason_" + (modelData.name || "")
                                            visible: modelData.canChangeMedia !== true
                                            Layout.fillWidth: true
                                            text: modelData.hasCdrom === false
                                                  ? qsTr("无光驱设备（CD/DVD），无法插入")
                                                  : qsTr("当前状态不可更换介质")
                                            color: Tokens.textSecondary
                                            font.pixelSize: Tokens.fontSmall
                                            wrapMode: Text.Wrap
                                        }
                                    }
                                }
                                Text {
                                    objectName: root.namePrefix + "mediaTargetsEmpty"
                                    visible: root.targets.length === 0
                                    text: qsTr("没有可用的虚拟机")
                                    color: Tokens.textSecondary
                                    font.pixelSize: Tokens.fontLabel
                                }
                            }
                        }
                    }

                    Rectangle {
                        visible: root.fixedTarget === ""
                        Layout.preferredWidth: root.fixedTarget === "" ? 1 : 0
                        Layout.fillHeight: true
                        color: Tokens.border
                    }

                    IsoMediaPanel {
                        id: mediaPanel
                        objectName: root.namePrefix + "mediaPanel"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        namePrefix: root.namePrefix
                        libraryHeight: 150
                        entries: root.candidates
                        selectedPath: root.selectedIso
                        selectedSourceLabel: root.selectedIso === ""
                                             ? ""
                                             : (root.selectedInLibrary ? qsTr("ISO 库") : qsTr("本地文件 · 仅本次"))
                        selectedIsLibrary: root.selectedInLibrary
                        selectedSizeText: root.sizeTextOf(root.selectedIso)
                        showPermissionPrompt: root.needsPermission
                        granting: root.granting
                        grantRequiresAdmin: root.accessInfo && root.accessInfo.requiresAdmin === true
                        permissionMessage: root.needsPermission
                                           ? qsTr("QEMU 当前无法读取此文件，需要授予只读访问权限。")
                                           : ""
                        permissionSummary: (root.needsPermission && root.accessInfo)
                                           ? (root.accessInfo.summary || []).join("\n") : ""
                        permissionError: root.accessError
                        dropErrorText: root.chooseError
                        onLibrarySelected: function(path) { root.selectLibrary(path) }
                        onLocalSelected: function(path) { root.selectLocal(path) }
                        onClearRequested: root.clearSelected()
                        onGrantRequested: {
                            if (typeof IsoCtl === "undefined" || !IsoCtl || root.selectedIso === "")
                                return
                            root.granting = true
                            root.accessError = ""
                            IsoCtl.grantIsoAccess(root.selectedIso)
                            // 无密码路径可能同步完成，结果由 Connections 刷新。
                            if (typeof IsoCtl !== "undefined" && IsoCtl && !root.granting)
                                root.refreshAccess()
                        }
                    }
                }

                Text {
                    objectName: root.namePrefix + "mediaPickerError"
                    Layout.fillWidth: true
                    visible: root.errorText !== ""
                    text: root.errorText
                    color: Tokens.danger
                    font.pixelSize: Tokens.fontSmall
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Text {
                        Layout.fillWidth: true
                        text: root.needsPermission
                              ? qsTr("请先允许 QEMU 读取该文件，或改选 ISO 库中的镜像。")
                              : qsTr("ISO 库仅展示库中已有镜像；浏览的本地文件仅本次使用，不写入库。")
                        color: Tokens.textSecondary
                        font.pixelSize: Tokens.fontSmall
                        elide: Text.ElideRight
                    }
                    D.Button {
                        objectName: root.namePrefix + "mediaPickerCancel"
                        text: qsTr("取消")
                        height: Tokens.controlHeightSm
                        onClicked: root.close()
                    }
                    D.Button {
                        objectName: root.namePrefix + "mediaInsertButton"
                        text: qsTr("使用此 ISO")
                        highlighted: true
                        height: Tokens.controlHeightSm
                        enabled: root.canInsert
                        onClicked: {
                            var problem = ""
                            if (typeof IsoCtl !== "undefined" && IsoCtl) {
                                problem = IsoCtl.insertIso(root.selectedTarget, root.selectedIso)
                            } else if (typeof ConfigCtl !== "undefined" && ConfigCtl) {
                                problem = ConfigCtl.insertMedia(root.selectedIso)
                            } else {
                                problem = qsTr("ISO 控制器不可用")
                            }
                            if (problem === "") {
                                root.inserted(root.selectedTarget, root.selectedIso)
                                root.close()
                            } else {
                                root.errorText = problem
                            }
                        }
                    }
                }
            }
        }
    }
}
