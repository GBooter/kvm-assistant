// 公共 ISO 选择弹层（实施计划 P4 /【分配】§3.9）：ISO 库 / 设置 / 控制台复用。
// 目标虚拟机来自 IsoCtl.targets（含光驱判定 isocontrol::canChangeMedia：无光驱或状态不允许时置灰并说明），
// 镜像候选来自 IsoCtl.mediaCandidates(query)（isocontrol::collectIsoCandidates/filterIsoCandidates）。
// 用法：anchors.fill: parent 后调用 openFor(isoPath)（isoPath 可空，为空时在候选列表里选）。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
import "."

Item {
    id: root
    objectName: "mediaPickerPopup"
    visible: false
    z: 70

    property string isoPath: ""
    property string selectedIso: ""
    property string selectedTarget: ""
    property string query: ""
    property string errorText: ""
    // 多实例共存时给内部 objectName 加前缀（主窗口入口用 "main"，避免与页面内实例重名）。
    property string namePrefix: ""
    // 非空时锁定目标虚拟机（设置 › CD/DVD 场景固定为当前配置的 VM，隐藏目标列表）。
    property string fixedTarget: ""
    // 插入成功信号（供嵌入方回填路径/状态）。
    signal inserted(string target, string isoPath)

    readonly property var targets: (typeof IsoCtl !== "undefined" && IsoCtl) ? IsoCtl.targets : []
    readonly property var candidates: {
        var _tick = (typeof IsoCtl !== "undefined" && IsoCtl) ? IsoCtl.entries : null
        return (typeof IsoCtl !== "undefined" && IsoCtl) ? IsoCtl.mediaCandidates(root.query) : []
    }

    function openFor(path) {
        root.isoPath = path || ""
        root.selectedIso = path || ""
        root.query = ""
        root.errorText = ""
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

    function close() { root.visible = false }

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

    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 0.35)
        MouseArea { anchors.fill: parent }

        Rectangle {
            width: Math.min(760, parent.width - 48)
            height: Math.min(500, parent.height - 48)
            anchors.centerIn: parent
            radius: Tokens.radius(12)
            color: Tokens.surface
            border.color: Tokens.surface3
            border.width: 1

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Tokens.spacing(4)
                spacing: Tokens.spacing(3)

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Tokens.spacing(2)
                    Text {
                        objectName: root.namePrefix + "mediaPickerTitle"
                        text: qsTr("插入到虚拟机")
                        color: Tokens.textPrimary
                        font.pixelSize: 16
                        font.bold: true
                    }
                    Text {
                        objectName: root.namePrefix + "mediaPickerIso"
                        Layout.fillWidth: true
                        text: root.selectedIso !== "" ? root.selectedIso : qsTr("请选择 ISO 镜像")
                        color: Tokens.textSecondary
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: Tokens.spacing(3)

                    // 左：目标虚拟机（固定目标时隐藏，仅展示 ISO 候选）
                    ColumnLayout {
                        visible: root.fixedTarget === ""
                        Layout.preferredWidth: root.fixedTarget === "" ? 260 : 0
                        Layout.fillHeight: true
                        spacing: Tokens.spacing(2)
                        Text {
                            text: qsTr("目标虚拟机")
                            color: Tokens.textSecondary
                            font.pixelSize: 12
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
                                spacing: Tokens.spacing(1)
                                Repeater {
                                    model: root.targets
                                    delegate: ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        D.Button {
                                            objectName: root.namePrefix + "mediaTarget_" + (modelData.name || "")
                                            Layout.fillWidth: true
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
                                            color: Tokens.textTertiary
                                            font.pixelSize: 11
                                            wrapMode: Text.Wrap
                                        }
                                    }
                                }
                                Text {
                                    objectName: root.namePrefix + "mediaTargetsEmpty"
                                    visible: root.targets.length === 0
                                    text: qsTr("没有可用的虚拟机")
                                    color: Tokens.textTertiary
                                    font.pixelSize: 12
                                }
                            }
                        }
                    }

                    Rectangle {
                        visible: root.fixedTarget === ""
                        Layout.preferredWidth: root.fixedTarget === "" ? 1 : 0
                        Layout.fillHeight: true
                        color: Tokens.surface3
                    }

                    // 右：ISO 候选（搜索 + 列表）
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: Tokens.spacing(2)
                        TextField {
                            objectName: root.namePrefix + "mediaSearch"
                            Layout.fillWidth: true
                            placeholderText: qsTr("搜索 ISO 文件名、来源或路径…")
                            onTextChanged: root.query = text
                        }
                        ListView {
                            objectName: root.namePrefix + "mediaIsoList"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 2
                            model: root.candidates
                            delegate: Rectangle {
                                objectName: root.namePrefix + "mediaIso_" + index
                                width: ListView.view ? ListView.view.width : 0
                                height: 40
                                radius: Tokens.radius(8)
                                color: root.selectedIso === modelData.path ? Tokens.surface3
                                       : (isoMouse.containsMouse ? Tokens.surface2 : "transparent")
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: Tokens.spacing(2)
                                    anchors.rightMargin: Tokens.spacing(2)
                                    spacing: Tokens.spacing(2)
                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.fileName || ""
                                        color: Tokens.textPrimary
                                        font.pixelSize: 13
                                        elide: Text.ElideMiddle
                                    }
                                    Text {
                                        text: modelData.sizeText || ""
                                        color: Tokens.textTertiary
                                        font.pixelSize: 12
                                    }
                                }
                                MouseArea {
                                    id: isoMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: {
                                        if (root.isoPath === "")
                                            root.selectedIso = modelData.path || ""
                                        root.errorText = ""
                                    }
                                }
                            }
                            Text {
                                objectName: root.namePrefix + "mediaIsoEmpty"
                                visible: root.candidates.length === 0
                                text: qsTr("未找到 ISO 镜像")
                                color: Tokens.textTertiary
                                font.pixelSize: 12
                            }
                        }
                    }
                }

                Text {
                    objectName: root.namePrefix + "mediaPickerError"
                    Layout.fillWidth: true
                    visible: root.errorText !== ""
                    text: root.errorText
                    color: Tokens.danger
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Tokens.spacing(2)
                    Item { Layout.fillWidth: true }
                    D.Button {
                        objectName: root.namePrefix + "mediaPickerCancel"
                        text: qsTr("取消")
                        onClicked: root.close()
                    }
                    D.Button {
                        objectName: root.namePrefix + "mediaInsertButton"
                        text: qsTr("插入")
                        highlighted: true
                        enabled: root.selectedTarget !== "" && root.selectedIso !== ""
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
