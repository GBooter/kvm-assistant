// 新建向导第 2 步：安装介质（拖拽/浏览本地 ISO + 内联 ISO 库 + QEMU 只读授权）。
// 规则：本地浏览/拖入文件仅用于本次，不加入 ISO 库；不可读时先申请最小只读 ACL。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../../dtk" as D
import "../../components"

Item {
    id: root
    objectName: "wizardMediaStep"

    property string localError: ""
    readonly property var isoEntries: (typeof IsoCtl !== "undefined" && IsoCtl)
                                      ? IsoCtl.entries : []
    readonly property bool hasIso: (typeof WizardCtl !== "undefined" && WizardCtl)
                                   ? WizardCtl.isoPath !== "" : false
    readonly property bool laterIso: (typeof WizardCtl !== "undefined" && WizardCtl)
                                     ? WizardCtl.isoLater : false
    readonly property bool selectedInLibrary: {
        if (!hasIso)
            return false
        var p = WizardCtl ? WizardCtl.isoPath : ""
        for (var i = 0; i < isoEntries.length; ++i) {
            if ((isoEntries[i].path || "") === p)
                return true
        }
        return false
    }

    function selectLibrary(path) {
        root.localError = ""
        if (typeof WizardCtl !== "undefined" && WizardCtl)
            WizardCtl.isoPath = path
    }

    function selectLocal(path) {
        if (typeof WizardCtl === "undefined" || !WizardCtl)
            return
        root.localError = WizardCtl.setIsoPathFromUrl(path)
    }

    Component.onCompleted: if (typeof IsoCtl !== "undefined" && IsoCtl) IsoCtl.refresh()

    ScrollView {
        id: scroll
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: scroll.availableWidth
            spacing: Tokens.spacing(2)

            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: qsTr("安装介质")
                    color: Tokens.textPrimary
                    font.pixelSize: Tokens.fontSubtitle
                    font.bold: true
                }
                Item { Layout.fillWidth: true }
                D.Switch {
                    objectName: "wizardLaterIso"
                    Layout.fillWidth: false
                    width: implicitWidth
                    text: qsTr("稍后安装操作系统")
                    checked: (typeof WizardCtl !== "undefined" && WizardCtl)
                             ? WizardCtl.isoLater : false
                    onCheckedChanged: if (typeof WizardCtl !== "undefined" && WizardCtl
                                          && checked !== WizardCtl.isoLater)
                                          WizardCtl.isoLater = checked
                }
            }

            Rectangle {
                objectName: "wizardLaterPlaceholder"
                visible: root.laterIso
                Layout.fillWidth: true
                Layout.preferredHeight: visible ? 96 : 0
                radius: Tokens.radiusMd
                color: Tokens.surface2
                border.color: Tokens.border
                border.width: 1
                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 12
                    Rectangle {
                        width: 36; height: 36; radius: Tokens.radiusMd
                        color: Tokens.infoBg
                        Icon { anchors.centerIn: parent; name: "disc"; size: Tokens.iconXl; color: Tokens.brand }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text {
                            text: qsTr("稍后安装操作系统")
                            color: Tokens.textPrimary
                            font.pixelSize: Tokens.fontBody
                            font.bold: true
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("本次仅创建空磁盘；创建完成后可在虚拟机设置中挂载 ISO。")
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontSmall
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }

            IsoMediaPanel {
                id: mediaPanel
                objectName: "wizardMediaPanel"
                visible: !root.laterIso
                Layout.fillWidth: true
                Layout.preferredHeight: visible ? implicitHeight : 0
                namePrefix: "wizard"
                libraryHeight: 132
                entries: root.isoEntries
                selectedPath: root.hasIso ? WizardCtl.isoPath : ""
                selectedSourceLabel: root.hasIso
                                     ? (root.selectedInLibrary ? qsTr("ISO 库") : qsTr("本地文件 · 仅本次"))
                                     : ""
                selectedIsLibrary: root.selectedInLibrary
                selectedSizeText: root.hasIso ? WizardCtl.isoSizeText : ""
                selectedOsText: (root.hasIso && WizardCtl.detectedOsLabel !== "")
                                ? qsTr("已识别：%1").arg(WizardCtl.detectedOsLabel) : ""
                laterSelected: root.laterIso
                showPermissionPrompt: root.hasIso && WizardCtl.isoNeedsPermission
                granting: root.hasIso && WizardCtl.isoGranting
                grantRequiresAdmin: root.hasIso && WizardCtl.isoGrantRequiresAdmin
                permissionMessage: root.hasIso && WizardCtl.isoNeedsPermission
                                   ? qsTr("QEMU 当前无法读取此文件，需要授予只读访问权限。")
                                   : ""
                permissionSummary: (root.hasIso && WizardCtl.isoNeedsPermission)
                                   ? WizardCtl.isoPermissionText : ""
                permissionError: (root.hasIso && WizardCtl.isoNeedsPermission)
                                 ? WizardCtl.isoAccessError : ""
                dropErrorText: root.localError
                onLibrarySelected: function(path) { root.selectLibrary(path) }
                onLocalSelected: function(path) { root.selectLocal(path) }
                onClearRequested: {
                    root.localError = ""
                    if (typeof WizardCtl !== "undefined" && WizardCtl)
                        WizardCtl.isoPath = ""
                }
                onGrantRequested: if (typeof WizardCtl !== "undefined" && WizardCtl)
                                      WizardCtl.grantIsoAccess()
            }

            Text {
                objectName: "wizardIsoHint"
                Layout.fillWidth: true
                text: (typeof WizardCtl !== "undefined" && WizardCtl) ? WizardCtl.isoHint : ""
                color: Tokens.textSecondary
                font.pixelSize: Tokens.fontSmall
                wrapMode: Text.Wrap
            }
            Text {
                objectName: "wizardDetectedOs"
                Layout.fillWidth: true
                visible: text !== ""
                text: (typeof WizardCtl !== "undefined" && WizardCtl
                       && WizardCtl.detectedOsLabel !== "")
                      ? qsTr("已识别：%1").arg(WizardCtl.detectedOsLabel) : ""
                color: Tokens.success
                font.pixelSize: Tokens.fontSmall
            }
            CollapsibleHelp {
                Layout.fillWidth: true
                text: qsTr("浏览或拖入的本地 ISO 仅用于本次，不加入 ISO 库；若 QEMU 无法读取，将仅申请该文件的最小只读权限，不复制文件。")
            }

            // 兼容旧对象树契约（不再直接暴露手输路径与下拉库选择）。
            TextField {
                objectName: "wizardIsoPath"
                visible: false
                width: 0; height: 0
                text: (typeof WizardCtl !== "undefined" && WizardCtl) ? WizardCtl.isoPath : ""
                onTextChanged: if (typeof WizardCtl !== "undefined" && WizardCtl
                                   && text !== WizardCtl.isoPath)
                                   WizardCtl.isoPath = text
            }
            ComboBox {
                objectName: "wizardIsoLibrary"
                visible: false
                width: 0; height: 0
                model: root.isoEntries
                textRole: "fileName"
            }
        }
    }
}
