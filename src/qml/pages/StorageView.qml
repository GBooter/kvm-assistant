// 存储池工具标签（【分配】§3.10 / 设计图场景 10）：主从布局 + 容量条 + 卷表 + 新建/默认池/删除确认。
// 数据与门控来自 StorageCtl（StorageController）：poolpolicy 校验/删除阻止/容量摘要在此复用。
// 入口单例：Shell.openToolTab("storage")（库底部/查看菜单/主页快捷卡共用）。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../dtk" as D
import "../components"

Item {
    id: root
    objectName: "storageView"
    property string query: ""
    property string sortKey: "name"

    readonly property var pools: (typeof StorageCtl !== "undefined" && StorageCtl) ? StorageCtl.pools : []
    readonly property var favorites: (typeof StorageCtl !== "undefined" && StorageCtl) ? StorageCtl.favorites : []
    readonly property var selected: (typeof StorageCtl !== "undefined" && StorageCtl) ? StorageCtl.selected : ({})
    readonly property var volumes: (typeof StorageCtl !== "undefined" && StorageCtl) ? StorageCtl.volumes : []
    property string deleteTarget: ""
    // 新建目录池弹窗与目录选择器状态
    property string poolNameError: ""
    property string poolPathError: ""
    property bool showFolderSummary: false
    property var folderSummary: ({})
    property bool suppressPathChange: false
    // deepin 目录选择进行中标记（见下方 Connections）
    property bool folderPickPending: false
    // 卷表「被引用」列宽：默认 180px，窄工作区按比例收缩（最小 90），避免挤破卷表。
    readonly property real usedByWidth: Math.max(90, Math.min(180, Math.round(root.width * 0.2)))
    // C++ 状态消息中文源 → 当前语言（正在读取存储池… 在英文界面无需等下次刷新）。
    function statusTextFor(msg) {
        if (!msg)
            return "";
        if (msg === "正在读取存储池…")
            return qsTr("正在读取存储池…");
        return msg;
    }
    readonly property var poolSortModel: {
        var _lang = (typeof I18n !== "undefined" && I18n) ? I18n.languageMode : "";
        return [qsTr("按名称"), qsTr("按可用容量")];
    }

    // 过滤 + 收藏置顶 + 排序（按名称 / 按可用容量）
    property var viewPools: {
        var src = root.pools
        var favs = root.favorites
        var q = (root.query || "").trim().toLowerCase()
        var shown = []
        for (var i = 0; i < src.length; ++i) {
            var p = src[i]
            if (q !== "" && (p.name || "").toLowerCase().indexOf(q) === -1
                && (p.path || "").toLowerCase().indexOf(q) === -1)
                continue
            shown.push(p)
        }
        shown.sort(function(a, b) {
            var af = favs.indexOf(a.name) !== -1
            var bf = favs.indexOf(b.name) !== -1
            if (af !== bf)
                return af ? -1 : 1
            if (root.sortKey === "available")
                return (b.availableGiB || 0) - (a.availableGiB || 0)
            return (a.name || "").localeCompare(b.name || "")
        })
        return shown
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: storageHead.implicitHeight + 24
            color: Tokens.surface
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Tokens.border }
            PageHeader {
                id: storageHead
                anchors.left: parent.left; anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 20; anchors.rightMargin: 20; anchors.topMargin: 12
                titleSize: 16
                title: qsTr("存储池")
                subtitle: qsTr("管理 libvirt 存储池与卷；新建虚拟机的磁盘默认落在「默认池」")
                actions: [
                    StatusBadge {
                        objectName: "storageDefaultBadge"
                        state: "saved"
                        customText: qsTr("默认池：%1").arg(
                            (typeof StorageCtl !== "undefined" && StorageCtl && StorageCtl.defaultPool !== "")
                            ? StorageCtl.defaultPool : "—")
                    },
                    D.Button {
                        objectName: "storageCreateButton"
                        text: qsTr("新建存储池…")
                        iconName: "plus"
                        iconSize: Tokens.iconMd
                        height: Tokens.controlHeightSm
                        onClicked: root.openCreate()
                    },
                    D.Button {
                        objectName: "storageRefreshButton"
                        text: qsTr("刷新")
                        iconName: "refresh"
                        iconSize: Tokens.iconMd
                        height: Tokens.controlHeightSm
                        onClicked: if (StorageCtl) StorageCtl.refresh()
                    }
                ]
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

        // 主从：左侧池列表 + 右侧详情/卷表（设计稿 .md-list 350px surface + .md-detail window-bg）
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // ---- 左侧：搜索 + 排序 + 池列表（默认保持设计稿 350px，工作区不足时为右侧详情让位） ----
            Rectangle {
                Layout.preferredWidth: Math.max(240, Math.min(350, root.width - 560))
                Layout.minimumWidth: 240
                Layout.maximumWidth: 350
                Layout.fillHeight: true
                radius: 0
                color: Tokens.surface
                border.width: 0
                Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Tokens.border }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 8

                    SearchBox {
                        objectName: "poolSearch"
                        Layout.fillWidth: true
                        placeholder: qsTr("搜索池名称或路径…")
                        onTextChanged: root.query = text
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Tokens.spacing(2)
                        ComboBox {
                            objectName: "poolSort"
                            Accessible.name: qsTr("排序方式")
                            Layout.fillWidth: true
                            Layout.preferredHeight: 28
                            background: Rectangle { color: Tokens.surface; border.color: Tokens.border; border.width: 1; radius: Tokens.radiusSm }
                            contentItem: Text {
                                leftPadding: 10
                                rightPadding: 20
                                text: parent.displayText
                                color: Tokens.textPrimary
                                font.pixelSize: Tokens.fontSmall
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                            }
                            indicator: Item {
                                width: 24; height: parent ? parent.height : 28
                                Icon { anchors.centerIn: parent; name: "chev-down"; size: Tokens.iconXs; color: Tokens.textTertiary }
                            }
                            model: root.poolSortModel
                            currentIndex: root.sortKey === "available" ? 1 : 0
                            onActivated: root.sortKey = index === 1 ? "available" : "name"
                        }
                    }

                    ListView {
                        objectName: "poolList"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: Tokens.spacing(1)
                        model: root.viewPools
                        delegate: Rectangle {
                            objectName: "poolRow_" + (modelData.name || "")
                            width: ListView.view ? ListView.view.width : 0
                            height: 52
                            radius: Tokens.radiusMd
                            color: (typeof StorageCtl !== "undefined" && StorageCtl
                                    && StorageCtl.selectedName === modelData.name)
                                   ? Tokens.active : "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Tokens.spacing(2)
                                anchors.rightMargin: Tokens.spacing(2)
                                spacing: Tokens.spacing(2)
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        objectName: "poolRowName"
                                        Layout.fillWidth: true
                                        text: (modelData.favorite ? "★ " : "") + (modelData.name || "")
                                        color: Tokens.textPrimary
                                        font.pixelSize: Tokens.fontLabel
                                        font.bold: true
                                        elide: Text.ElideRight
                                    }
                                    Text {
                                        objectName: "poolRowSub"
                                        Layout.fillWidth: true
                                        text: (modelData.active ? qsTr("活动") : qsTr("停用"))
                                              + " · " + qsTr("%1 GiB 可用").arg(modelData.availableGiB || 0)
                                        color: Tokens.textTertiary
                                        font.pixelSize: Tokens.fontCaption
                                        elide: Text.ElideRight
                                    }
                                }
                                StatusBadge {
                                    state: modelData.active ? "running" : "off"
                                    customText: modelData.active ? qsTr("活动") : qsTr("停用")
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: if (StorageCtl) StorageCtl.select(modelData.name || "")
                            }
                        }
                    }
                    Text {
                        objectName: "poolListEmpty"
                        visible: root.viewPools.length === 0
                        Layout.fillWidth: true
                        text: StorageCtl && StorageCtl.loaded ? qsTr("没有匹配的存储池") : qsTr("正在读取存储池…")
                        color: Tokens.textTertiary
                        font.pixelSize: Tokens.fontSmall
                        wrapMode: Text.Wrap
                    }
                }
            }

            // ---- 右侧：详情 / 容量条 / 卷表 ----
            Rectangle {
                objectName: "poolDetailPane"
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: 0
                color: Tokens.windowBg
                border.width: 0

                EmptyState {
                    objectName: "storageEmpty"
                    anchors.fill: parent
                    visible: root.selected.name === undefined
                    icon: "disk"
                    message: qsTr("请选择左侧存储池查看详情")
                }

                ScrollView {
                    id: detailScroll
                    objectName: "poolDetailScroll"
                    anchors.fill: parent
                    anchors.leftMargin: 20; anchors.rightMargin: 20
                    anchors.topMargin: 16; anchors.bottomMargin: 16
                    visible: root.selected.name !== undefined
                    clip: true
                    contentWidth: availableWidth

                    ColumnLayout {
                        width: detailScroll.availableWidth
                        spacing: Tokens.spacing(3)

                        // 标题行：名称 + 活动/默认池徽标
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Tokens.spacing(2)
                            Text {
                                objectName: "poolDetailName"
                                text: (root.selected.name || "") + " "
                                color: Tokens.textPrimary
                                font.pixelSize: Tokens.fontSubtitle
                                font.bold: true
                                Layout.fillWidth: true
                                Layout.minimumWidth: 60
                                elide: Text.ElideRight
                            }
                            StatusBadge {
                                objectName: "poolActiveBadge"
                                state: root.selected.active ? "running" : "off"
                                customText: root.selected.active ? qsTr("活动") : qsTr("停用")
                            }
                            StatusBadge {
                                objectName: "poolDefaultMark"
                                visible: root.selected.isDefault === true
                                state: "saved"
                                customText: qsTr("默认池")
                            }
                            StatusBadge {
                                objectName: "poolFavoriteMark"
                                visible: root.selected.favorite === true
                                state: "saved"
                                customText: qsTr("收藏")
                            }
                            Item { Layout.fillWidth: true }
                        }
                        Text {
                            objectName: "poolDetailSub"
                            Layout.fillWidth: true
                            text: (root.selected.path || "—") + " · " + qsTr("类型 dir")
                                  + " · " + qsTr("自动启动：%1")
                                  .arg(root.selected.autostart ? qsTr("是") : qsTr("否"))
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontSmall
                            wrapMode: Text.Wrap
                        }

                        // 容量使用条
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Tokens.spacing(1)
                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: qsTr("容量使用")
                                    color: Tokens.textSecondary
                                    font.pixelSize: Tokens.fontSmall
                                    Layout.fillWidth: true
                                }
                                Text {
                                    objectName: "poolUsageText"
                                    text: qsTr("%1 GiB / %2 GiB（%3%）")
                                          .arg(root.selected.usedGiB || 0)
                                          .arg(root.selected.capacityGiB || 0)
                                          .arg(root.selected.usagePercent || 0)
                                    color: Tokens.textSecondary
                                    font.pixelSize: Tokens.fontSmall
                                }
                            }
                            Rectangle {
                                objectName: "poolUsageTrack"
                                Layout.fillWidth: true
                                height: 8
                                radius: height / 2
                                color: Tokens.surface3
                                Rectangle {
                                    objectName: "poolUsageBar"
                                    height: parent.height
                                    radius: height / 2
                                    width: parent.width * Math.max(0, Math.min(100, root.selected.usagePercent || 0)) / 100
                                    color: Tokens.brand
                                }
                            }
                        }

                        // 摘要
                        FormGrid {
                            FieldRow {
                                label: qsTr("卷数量")
                                Text {
                                    objectName: "poolVolumeCount"
                                    text: qsTr("%1 个").arg(root.selected.volumeCount || 0)
                                    color: Tokens.textPrimary
                                    font.pixelSize: Tokens.fontLabel
                                }
                            }
                            FieldRow {
                                label: qsTr("可用空间")
                                Text {
                                    objectName: "poolAvailableText"
                                    text: qsTr("%1 GiB").arg(root.selected.availableGiB || 0)
                                    color: Tokens.textPrimary
                                    font.pixelSize: Tokens.fontLabel
                                }
                            }
                            FieldRow {
                                label: qsTr("新建虚拟机")
                                Text {
                                    text: root.selected.isDefault
                                          ? qsTr("默认将磁盘创建到该池")
                                          : qsTr("默认池为 %1；可在下方设为默认池")
                                            .arg((typeof StorageCtl !== "undefined" && StorageCtl) ? StorageCtl.defaultPool : "—")
                                    color: Tokens.textPrimary
                                    font.pixelSize: Tokens.fontLabel
                                    wrapMode: Text.Wrap
                                    Layout.fillWidth: true
                                }
                            }
                        }

                        // 操作：窄宽/英文长文案时自动换行，避免第 4 个按钮被右侧裁掉
                        Flow {
                            Layout.fillWidth: true
                            Layout.preferredHeight: childrenRect.height
                            spacing: Tokens.spacing(2)
                            D.Button {
                                objectName: "poolSetDefaultButton"
                                text: qsTr("设为默认池")
                                enabled: root.selected.name !== undefined && root.selected.isDefault !== true
                                onClicked: if (StorageCtl) StorageCtl.setDefaultPool(root.selected.name)
                            }
                            D.Button {
                                objectName: "poolFavoriteButton"
                                text: root.selected.favorite === true ? qsTr("取消收藏") : qsTr("收藏")
                                enabled: root.selected.name !== undefined
                                onClicked: if (StorageCtl) StorageCtl.toggleFavorite(root.selected.name)
                            }
                            D.Button {
                                objectName: "poolEnsureReadyButton"
                                visible: root.selected.name !== undefined
                                enabled: root.selected.name !== undefined
                                         && !(root.selected.active === true
                                              && root.selected.autostart === true)
                                text: (root.selected.active === true && root.selected.autostart === true)
                                      ? qsTr("已启动并自启")
                                      : ((root.selected.active !== true
                                          && root.selected.autostart !== true)
                                         ? qsTr("启动并设为自启")
                                         : (root.selected.active !== true
                                            ? qsTr("启动")
                                            : qsTr("设为开机自启")))
                                highlighted: enabled
                                onClicked: if (StorageCtl) StorageCtl.ensurePoolReady(root.selected.name)
                            }
                            D.Button {
                                objectName: "poolDeleteButton"
                                text: qsTr("删除存储池…")
                                enabled: root.selected.name !== undefined
                                onClicked: root.requestDelete()
                            }
                        }

                        // 状态反馈
                        Text {
                            objectName: "storageStatus"
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: (typeof StorageCtl !== "undefined" && StorageCtl)
                                  ? root.statusTextFor(StorageCtl.statusMessage) : ""
                            color: Tokens.textSecondary
                            font.pixelSize: Tokens.fontSmall
                            wrapMode: Text.Wrap
                        }

                        // 卷列表
                        SectionTitle { text: qsTr("卷列表") }
                        Rectangle {
                            objectName: "poolVolumesHeader"
                            Layout.fillWidth: true
                            height: 30
                            radius: Tokens.radiusMd
                            color: Tokens.surface2
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Tokens.spacing(2)
                                anchors.rightMargin: Tokens.spacing(2)
                                spacing: Tokens.spacing(2)
                                Text { text: qsTr("名称"); color: Tokens.textSecondary; font.pixelSize: Tokens.fontSmall; Layout.fillWidth: true; Layout.minimumWidth: 80; elide: Text.ElideRight }
                                Text { text: qsTr("容量"); color: Tokens.textSecondary; font.pixelSize: Tokens.fontSmall; Layout.preferredWidth: 70 }
                                Text { text: qsTr("格式"); color: Tokens.textSecondary; font.pixelSize: Tokens.fontSmall; Layout.preferredWidth: 60 }
                                Text { text: qsTr("被引用"); color: Tokens.textSecondary; font.pixelSize: Tokens.fontSmall; Layout.preferredWidth: root.usedByWidth; elide: Text.ElideRight }
                            }
                        }
                        Column {
                            objectName: "poolVolumesList"
                            Layout.fillWidth: true
                            spacing: 2
                            Repeater {
                                model: root.volumes
                                delegate: Rectangle {
                                    objectName: "poolVolumeRow_" + (modelData.name || "")
                                    width: parent.width
                                    height: 34
                                    radius: Tokens.radiusMd
                                    color: Tokens.surface2
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: Tokens.spacing(2)
                                        anchors.rightMargin: Tokens.spacing(2)
                                        spacing: Tokens.spacing(2)
                                        Text {
                                            text: modelData.name || "-"
                                            color: Tokens.textPrimary
                                            font.pixelSize: Tokens.fontSmall
                                            elide: Text.ElideMiddle
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 60
                                        }
                                        Text {
                                            text: qsTr("%1 GiB").arg(modelData.capacityGiB || 0)
                                            color: Tokens.textPrimary
                                            font.pixelSize: Tokens.fontSmall
                                            Layout.preferredWidth: 70
                                        }
                                        Text {
                                            text: modelData.format || qsTr("未知")
                                            color: Tokens.textTertiary
                                            font.pixelSize: Tokens.fontSmall
                                            Layout.preferredWidth: 60
                                        }
                                        Text {
                                            objectName: "poolVolumeUsedBy_" + (modelData.name || "")
                                            text: (modelData.usedBy && modelData.usedBy.length > 0)
                                                  ? modelData.usedBy.join("、") : qsTr("未引用")
                                            color: modelData.referenced ? Tokens.textPrimary : Tokens.textTertiary
                                            font.pixelSize: Tokens.fontSmall
                                            elide: Text.ElideRight
                                            Layout.preferredWidth: root.usedByWidth
                                        }
                                    }
                                }
                            }
                            Text {
                                objectName: "poolVolumesEmpty"
                                // 阶段 4：加载中只显示左侧「正在读取存储池…」，避免与「暂无卷」同现造成误导。
                                visible: root.volumes.length === 0 && StorageCtl && StorageCtl.loaded
                                width: parent.width
                                text: qsTr("该存储池暂无卷")
                                color: Tokens.textTertiary
                                font.pixelSize: Tokens.fontSmall
                            }
                        }

                        CollapsibleHelp {
                            Layout.fillWidth: true
                            text: qsTr("删除池仅移除定义，不删除目录中的文件；被虚拟机引用的池会阻止删除。")
                        }
                    }
                }
            }
        }
        }
    }

    // ---- 新建目录池遮罩 ----
    Rectangle {
        id: newPoolOverlay
        objectName: "newPoolOverlay"
        anchors.fill: parent
        visible: false
        z: 40
        color: Tokens.scrim
        MouseArea { anchors.fill: parent }

        Rectangle {
            id: newPoolDialog
            objectName: "newPoolDialog"
            width: Math.min(548, Math.max(320, parent.width - 40))
            height: newPoolLayout.implicitHeight
            anchors.centerIn: parent
            radius: Tokens.radiusXl
            color: Tokens.surface
            border.color: Tokens.border
            border.width: 1
            clip: true

            ColumnLayout {
                id: newPoolLayout
                width: parent.width
                spacing: 0

                // 标题栏
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: dialogHeadRow.implicitHeight + 35
                    color: Tokens.surface
                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 1
                        color: Tokens.border
                    }
                    RowLayout {
                        id: dialogHeadRow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 22
                        anchors.rightMargin: 20
                        anchors.topMargin: 20
                        spacing: 12
                        Rectangle {
                            width: 38
                            height: 38
                            radius: Tokens.radiusLg
                            color: Tokens.brandWeak
                            Icon {
                                anchors.centerIn: parent
                                name: "folder-plus"
                                size: Tokens.iconHero
                                color: Tokens.brand
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Layout.alignment: Qt.AlignVCenter
                            Text {
                                objectName: "newPoolTitle"
                                text: qsTr("新建目录池")
                                color: Tokens.textPrimary
                                font.pixelSize: Tokens.fontSubtitle
                                font.bold: true
                            }
                            Text {
                                Layout.fillWidth: true
                                text: qsTr("创建一个本地目录存储池，用于存放虚拟机磁盘镜像文件")
                                color: Tokens.textSecondary
                                font.pixelSize: Tokens.fontSmall
                                wrapMode: Text.Wrap
                            }
                        }
                        D.Button {
                            objectName: "newPoolClose"
                            flat: true
                            iconName: "x"
                            iconSize: Tokens.iconLg
                            leftPadding: 0
                            rightPadding: 0
                            Layout.preferredWidth: 28
                            Layout.preferredHeight: Tokens.controlHeightSm
                            Layout.alignment: Qt.AlignTop
                            onClicked: root.closeCreate()
                        }
                    }
                }

                // 表单主体
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 22
                    Layout.rightMargin: 22
                    Layout.topMargin: 18
                    Layout.bottomMargin: 16
                    spacing: 15

                    // 名称
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Text {
                                text: qsTr("名称")
                                color: Tokens.textPrimary
                                font.pixelSize: Tokens.fontSmall
                                font.bold: true
                                Layout.fillWidth: true
                            }
                            Text {
                                text: qsTr("必填")
                                color: Tokens.textTertiary
                                font.pixelSize: Tokens.fontCaption
                            }
                        }
                        Rectangle {
                            id: nameShell
                            objectName: "newPoolNameShell"
                            Layout.fillWidth: true
                            Layout.preferredHeight: 38
                            radius: Tokens.radiusMd
                            color: Tokens.surface
                            border.width: 1
                            border.color: newPoolName.activeFocus ? Tokens.brand
                                        : (root.poolNameError !== "" ? Tokens.danger : Tokens.borderStrong)
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 8
                                Icon {
                                    name: "disk"
                                    size: Tokens.iconMd
                                    color: Tokens.textTertiary
                                }
                                TextField {
                                    id: newPoolName
                                    objectName: "newPoolName"
                                    Accessible.name: qsTr("名称")
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    background: Item {}
                                    leftPadding: 0
                                    rightPadding: 0
                                    topPadding: 0
                                    bottomPadding: 0
                                    color: Tokens.textPrimary
                                    placeholderText: qsTr("例如：data")
                                    placeholderTextColor: Tokens.textTertiary
                                    font.pixelSize: Tokens.fontLabel
                                    selectByMouse: true
                                    verticalAlignment: TextInput.AlignVCenter
                                    onTextChanged: {
                                        if (!newPoolOverlay.visible)
                                            return
                                        root.validatePoolName(false)
                                    }
                                    onActiveFocusChanged: {
                                        if (!activeFocus && newPoolOverlay.visible)
                                            root.validatePoolName(true)
                                    }
                                }
                            }
                        }
                        RowLayout {
                            visible: root.poolNameError !== ""
                            Layout.fillWidth: true
                            spacing: 6
                            Icon {
                                name: "alert"
                                size: Tokens.iconMd
                                color: Tokens.danger
                                Layout.alignment: Qt.AlignTop
                            }
                            Text {
                                objectName: "newPoolError"
                                Layout.fillWidth: true
                                text: root.poolNameError
                                color: Tokens.danger
                                font.pixelSize: Tokens.fontSmall
                                wrapMode: Text.Wrap
                                lineHeight: 1.35
                            }
                        }
                        RowLayout {
                            visible: root.poolNameError === ""
                            Layout.fillWidth: true
                            spacing: 6
                            Icon {
                                name: "info"
                                size: Tokens.iconMd
                                color: Tokens.textTertiary
                                Layout.alignment: Qt.AlignTop
                            }
                            Text {
                                objectName: "newPoolNameHint"
                                Layout.fillWidth: true
                                text: qsTr("用于在存储池列表中识别，名称不能包含斜杠或空格")
                                color: Tokens.textSecondary
                                font.pixelSize: Tokens.fontSmall
                                wrapMode: Text.Wrap
                                lineHeight: 1.35
                            }
                        }
                    }

                    // 存储目录
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Text {
                                text: qsTr("存储目录")
                                color: Tokens.textPrimary
                                font.pixelSize: Tokens.fontSmall
                                font.bold: true
                            }
                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignRight
                                elide: Text.ElideRight
                                text: qsTr("可直接输入绝对路径，或点击右侧按钮选择")
                                color: Tokens.textTertiary
                                font.pixelSize: Tokens.fontCaption
                            }
                        }
                        Rectangle {
                            id: pathShell
                            objectName: "newPoolPathShell"
                            Layout.fillWidth: true
                            Layout.preferredHeight: 38
                            radius: Tokens.radiusMd
                            color: Tokens.surface
                            border.width: 1
                            border.color: newPoolPath.activeFocus ? Tokens.brand
                                        : (root.poolPathError !== "" ? Tokens.danger : Tokens.borderStrong)
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 4
                                spacing: 8
                                Icon {
                                    name: "folder"
                                    size: Tokens.iconMd
                                    color: Tokens.textTertiary
                                }
                                TextField {
                                    id: newPoolPath
                                    objectName: "newPoolPath"
                                    Accessible.name: qsTr("存储目录")
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    background: Item {}
                                    leftPadding: 0
                                    rightPadding: 0
                                    topPadding: 0
                                    bottomPadding: 0
                                    color: Tokens.textPrimary
                                    placeholderText: "/var/lib/libvirt/images"
                                    placeholderTextColor: Tokens.textTertiary
                                    font.pixelSize: Tokens.fontSmall
                                    font.family: Tokens.monoFamily
                                    selectByMouse: true
                                    verticalAlignment: TextInput.AlignVCenter
                                    onTextChanged: {
                                        if (root.suppressPathChange || !newPoolOverlay.visible)
                                            return
                                        root.showFolderSummary = false
                                        root.folderSummary = ({})
                                        root.validatePoolPath(false)
                                    }
                                    onActiveFocusChanged: {
                                        if (!activeFocus && newPoolOverlay.visible
                                                && text.trim() !== "")
                                            root.validatePoolPath(true)
                                    }
                                }
                                Rectangle {
                                    id: browseButton
                                    objectName: "newPoolBrowse"
                                    signal clicked()
                                    Layout.preferredWidth: browseRow.implicitWidth + 26
                                    Layout.preferredHeight: 32
                                    radius: Tokens.radiusSm
                                    color: browseMouse.containsMouse ? Tokens.brandWeak : Tokens.surface
                                    border.width: 1
                                    border.color: Tokens.brand
                                    RowLayout {
                                        id: browseRow
                                        anchors.centerIn: parent
                                        spacing: 6
                                        Icon {
                                            name: "folder-open"
                                            size: Tokens.iconMd
                                            color: Tokens.brand
                                        }
                                        Text {
                                            text: qsTr("浏览文件夹…")
                                            color: Tokens.brandText
                                            font.pixelSize: Tokens.fontLabel
                                            font.bold: true
                                        }
                                    }
                                    MouseArea {
                                        id: browseMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: browseButton.clicked()
                                    }
                                    onClicked: root.openFolderBrowser()
                                }
                            }
                        }
                        RowLayout {
                            visible: root.poolPathError !== ""
                            Layout.fillWidth: true
                            spacing: 6
                            Icon {
                                name: "alert"
                                size: Tokens.iconMd
                                color: Tokens.danger
                                Layout.alignment: Qt.AlignTop
                            }
                            Text {
                                objectName: "newPoolPathError"
                                Layout.fillWidth: true
                                text: root.poolPathError
                                color: Tokens.danger
                                font.pixelSize: Tokens.fontSmall
                                wrapMode: Text.Wrap
                                lineHeight: 1.35
                            }
                        }
                        RowLayout {
                            visible: root.poolPathError === ""
                            Layout.fillWidth: true
                            spacing: 6
                            Icon {
                                name: "info"
                                size: Tokens.iconMd
                                color: Tokens.textTertiary
                                Layout.alignment: Qt.AlignTop
                            }
                            Text {
                                objectName: "newPoolPathHint"
                                Layout.fillWidth: true
                                text: qsTr("建议选择空间充足、对 libvirt 服务可读写的目录；目录不存在时创建会自动新建")
                                color: Tokens.textSecondary
                                font.pixelSize: Tokens.fontSmall
                                wrapMode: Text.Wrap
                                lineHeight: 1.35
                            }
                        }

                        // 已选目录摘要卡
                        Rectangle {
                            objectName: "newPoolSummary"
                            visible: root.showFolderSummary
                            Layout.fillWidth: true
                            implicitHeight: summaryRow.implicitHeight + 20
                            radius: Tokens.radiusMd
                            color: Qt.rgba(Tokens.brand.r, Tokens.brand.g, Tokens.brand.b, 0.07)
                            border.width: 1
                            border.color: Qt.rgba(Tokens.brand.r, Tokens.brand.g, Tokens.brand.b, 0.3)
                            RowLayout {
                                id: summaryRow
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 10
                                Rectangle {
                                    width: 32
                                    height: 32
                                    radius: Tokens.radiusMd
                                    color: Tokens.brandWeak
                                    Icon {
                                        anchors.centerIn: parent
                                        name: "folder-open"
                                        size: Tokens.iconLg
                                        color: Tokens.brand
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        Text {
                                            objectName: "newPoolSummaryName"
                                            text: root.folderSummary.name || ""
                                            color: Tokens.textPrimary
                                            font.pixelSize: Tokens.fontSmall
                                            font.bold: true
                                            elide: Text.ElideRight
                                        }
                                        Rectangle {
                                            Layout.preferredWidth: summaryChipRow.implicitWidth + 14
                                            Layout.preferredHeight: 20
                                            radius: height / 2
                                            color: root.folderSummary.writable ? Tokens.successBg : Tokens.dangerBg
                                            Row {
                                                id: summaryChipRow
                                                anchors.centerIn: parent
                                                spacing: 4
                                                Rectangle {
                                                    width: 5
                                                    height: 5
                                                    radius: height / 2
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    color: root.folderSummary.writable ? Tokens.success : Tokens.danger
                                                }
                                                Text {
                                                    objectName: "newPoolSummaryWritable"
                                                    text: root.folderSummary.writable ? qsTr("可写") : qsTr("不可写")
                                                    color: root.folderSummary.writable ? Tokens.success : Tokens.danger
                                                    font.pixelSize: Tokens.fontMicro
                                                    font.bold: true
                                                }
                                            }
                                        }
                                        Item { Layout.fillWidth: true }
                                    }
                                    Text {
                                        objectName: "newPoolSummaryPath"
                                        Layout.fillWidth: true
                                        text: root.folderSummary.path || ""
                                        color: Tokens.textSecondary
                                        font.pixelSize: Tokens.fontCaption
                                        font.family: Tokens.monoFamily
                                        elide: Text.ElideMiddle
                                    }
                                }
                                ColumnLayout {
                                    Layout.alignment: Qt.AlignVCenter
                                    spacing: 3
                                    Text {
                                        objectName: "newPoolSummaryFree"
                                        Layout.alignment: Qt.AlignRight
                                        text: (root.folderSummary.freeText && root.folderSummary.freeText !== "")
                                              ? qsTr("可用 %1").arg(root.folderSummary.freeText)
                                              : qsTr("可用空间未知")
                                        color: Tokens.textSecondary
                                        font.pixelSize: Tokens.fontCaption
                                    }
                                    Text {
                                        objectName: "newPoolSummaryHint"
                                        Layout.alignment: Qt.AlignRight
                                        text: root.folderSummary.exists
                                              ? qsTr("已通过文件夹选择器选中")
                                              : qsTr("目录将在创建时检查/自动新建")
                                        color: Tokens.textTertiary
                                        font.pixelSize: Tokens.fontCaption
                                    }
                                }
                            }
                        }
                    }

                    // 说明条
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: infoNoteRow.implicitHeight + 18
                        radius: Tokens.radiusMd
                        color: Tokens.surface2
                        border.color: Tokens.border
                        border.width: 1
                        RowLayout {
                            id: infoNoteRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 11
                            anchors.rightMargin: 11
                            spacing: 8
                            Icon {
                                name: "info"
                                size: Tokens.iconMd
                                color: Tokens.brandText
                                Layout.alignment: Qt.AlignTop
                            }
                            Text {
                                Layout.fillWidth: true
                                textFormat: Text.StyledText
                                wrapMode: Text.Wrap
                                lineHeight: 1.35
                                text: qsTr("存储池会直接使用该目录存放磁盘镜像（qcow2/raw），<b>不会移动或删除目录中已有的文件</b>；创建后可在列表中查看容量与卷信息。")
                                color: Tokens.textSecondary
                                font.pixelSize: Tokens.fontCaption
                            }
                        }
                    }
                }

                // 底部操作栏
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 60
                    color: Tokens.surface2
                    Rectangle {
                        anchors.top: parent.top
                        width: parent.width
                        height: 1
                        color: Tokens.border
                    }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 20
                        anchors.rightMargin: 20
                        spacing: 8
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 5
                            Icon {
                                name: "check"
                                size: Tokens.iconMd
                                color: Tokens.success
                            }
                            Text {
                                Layout.fillWidth: true
                                text: qsTr("创建后可随时在存储池中管理卷")
                                color: Tokens.textTertiary
                                font.pixelSize: Tokens.fontCaption
                                elide: Text.ElideRight
                            }
                        }
                        D.Button {
                            objectName: "newPoolCancel"
                            text: qsTr("取消")
                            Layout.preferredHeight: Tokens.controlHeightMd
                            radius: Tokens.radiusSm
                            onClicked: root.closeCreate()
                        }
                        D.Button {
                            objectName: "newPoolOk"
                            text: qsTr("创建")
                            iconName: "plus"
                            iconSize: Tokens.iconMd
                            highlighted: true
                            Layout.preferredHeight: Tokens.controlHeightMd
                            radius: Tokens.radiusSm
                            onClicked: root.submitCreate()
                        }
                    }
                }
            }
        }
    }

    // deepin 系统目录选择回调（ConfigCtl.browseDirectory → dde-file-dialog 目录模式）。
    // folderPickPending 守卫：仅存储页发起的浏览才接收结果，避免与其他页面串扰。
    Connections {
        target: (typeof ConfigCtl !== "undefined") ? ConfigCtl : null
        function onDirectoryDialogSelected(path) {
            if (!root.folderPickPending)
                return
            root.folderPickPending = false
            root.applyBrowsedFolder(String(path || ""))
        }
        function onDirectoryDialogRejected() {
            root.folderPickPending = false
        }
        function onDirectoryDialogFailed(message) {
            root.folderPickPending = false
            if (root.newPoolOverlay.visible)
                storageToast.show(message ? String(message) : qsTr("无法打开 deepin 文件选择器。"), "danger")
        }
    }

    OperationToast {
        id: storageToast
        objectName: "storageToast"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 18
    }

    Shortcut {
        objectName: "storageEscapeShortcut"
        sequence: "Escape"
        enabled: newPoolOverlay.visible
        onActivated: root.closeCreate()
    }

    ModalConfirm {
        id: deleteConfirm
        objectName: "poolDeleteConfirmMask"
        namePrefix: "poolDeleteConfirm"
        anchors.fill: parent
        titleText: qsTr("删除存储池")
        confirmText: qsTr("删除")
        danger: true
        onAccepted: if (StorageCtl) StorageCtl.deletePool(root.deleteTarget)
    }

    // ---- 新建目录池 / 目录选择器逻辑 ----
    function normalizePath(p) {
        if (p === undefined || p === null)
            return ""
        var s = String(p).trim().replace(/\/+/g, "/")
        if (s.length > 1 && s.charAt(s.length - 1) === "/")
            s = s.slice(0, -1)
        return s
    }
    function parentPath(p) {
        var n = root.normalizePath(p)
        if (n === "" || n === "/")
            return "/"
        var idx = n.lastIndexOf("/")
        return idx <= 0 ? "/" : n.slice(0, idx)
    }
    function validatePoolName(showEmpty) {
        if (typeof StorageCtl === "undefined" || !StorageCtl)
            return true
        var v = newPoolName.text.trim()
        var problem = ""
        if (v === "") {
            if (showEmpty)
                problem = StorageCtl.poolNameError("")
        } else {
            problem = StorageCtl.poolNameError(v)
        }
        root.poolNameError = problem
        return problem === ""
    }
    function validatePoolPath(showEmpty) {
        if (typeof StorageCtl === "undefined" || !StorageCtl)
            return true
        var raw = newPoolPath.text
        var problem = ""
        if (raw.trim() === "") {
            if (showEmpty)
                problem = StorageCtl.poolPathError("")
        } else if (raw.trim().charAt(0) !== "/") {
            problem = StorageCtl.poolPathError(raw.trim())
        } else {
            problem = StorageCtl.poolPathError(root.normalizePath(raw))
        }
        root.poolPathError = problem
        return problem === ""
    }
    function submitCreate() {
        if (typeof StorageCtl === "undefined" || !StorageCtl)
            return
        var okName = root.validatePoolName(true)
        var okPath = root.validatePoolPath(true)
        if (!okName) {
            newPoolName.forceActiveFocus()
            return
        }
        if (!okPath) {
            newPoolPath.forceActiveFocus()
            return
        }
        var name = newPoolName.text.trim()
        var path = root.normalizePath(newPoolPath.text)
        var problem = StorageCtl.createPool(name, path)
        if (problem === "") {
            root.closeCreate()
            storageToast.show(qsTr("已创建存储池「%1」").arg(name), "success")
        } else if (problem.indexOf("名称") !== -1) {
            root.poolNameError = problem
        } else {
            root.poolPathError = problem
        }
    }
    function openCreate() {
        newPoolOverlay.visible = false
        root.poolNameError = ""
        root.poolPathError = ""
        root.showFolderSummary = false
        root.folderSummary = ({})
        root.suppressPathChange = true
        newPoolName.text = ""
        newPoolPath.text = ""
        root.suppressPathChange = false
        newPoolOverlay.visible = true
        newPoolName.forceActiveFocus()
    }
    function closeCreate() {
        newPoolOverlay.visible = false
        root.poolNameError = ""
        root.poolPathError = ""
        root.showFolderSummary = false
        root.folderSummary = ({})
    }
    function openFolderBrowser() {
        if (typeof StorageCtl === "undefined" || !StorageCtl)
            return
        if (typeof ConfigCtl === "undefined" || !ConfigCtl)
            return
        var start = ""
        var rawTyped = newPoolPath.text.trim()
        if (rawTyped.charAt(0) === "/") {
            var cur = root.normalizePath(rawTyped)
            while (cur !== "") {
                var info = StorageCtl.directoryInfo(cur)
                if (info.exists && info.isDir) {
                    if (info.readable)
                        start = info.path
                    break
                }
                if (cur === "/")
                    break
                cur = root.parentPath(cur)
            }
        }
        if (start === "" && root.showFolderSummary && root.folderSummary.path) {
            var prevInfo = StorageCtl.directoryInfo(root.folderSummary.path)
            if (prevInfo.exists && prevInfo.isDir && prevInfo.readable)
                start = prevInfo.path
        }
        if (start === "" && root.selected && root.selected.path) {
            var poolInfo = StorageCtl.directoryInfo(root.selected.path)
            if (poolInfo.exists && poolInfo.isDir && poolInfo.readable)
                start = poolInfo.path
        }
        if (start === "")
            start = StorageCtl.homeDirectory()
        root.folderPickPending = true
        ConfigCtl.browseDirectory(qsTr("选择存储目录"), start)
    }
    function applyBrowsedFolder(path) {
        if (typeof StorageCtl === "undefined" || !StorageCtl)
            return
        var chosen = root.normalizePath(String(path || ""))
        if (chosen === "" || chosen.charAt(0) !== "/")
            return
        root.suppressPathChange = true
        newPoolPath.text = chosen
        root.suppressPathChange = false
        root.validatePoolPath(false)
        root.folderSummary = StorageCtl.directoryInfo(chosen)
        root.showFolderSummary = true
        storageToast.show(qsTr("已选择目录：%1").arg(chosen), "success")
        newPoolPath.forceActiveFocus()
    }
    function requestDelete() {
        if (typeof StorageCtl === "undefined" || !StorageCtl)
            return
        var name = StorageCtl.selectedName
        if (!name)
            return
        var blocker = StorageCtl.deleteBlocker(name)
        if (blocker !== "") {
            StorageCtl.deletePool(name) // 触发拒绝并显示阻止原因（不开确认）
            return
        }
        root.deleteTarget = name
        deleteConfirm.message = StorageCtl.deleteConfirmText(name)
        deleteConfirm.open()
    }

}
