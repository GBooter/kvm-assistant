// 存储池工具标签（【分配】§3.10 / 设计图场景 10）：主从布局 + 容量条 + 卷表 + 新建/默认池/删除确认。
// 数据与门控来自 StorageCtl（StorageController）：poolpolicy 校验/删除阻止/容量摘要在此复用。
// 入口单例：Shell.openToolTab("storage")（库底部/查看菜单/主页快捷卡共用）。
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import org.deepin.dtk 1.0 as D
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
        anchors.margins: Tokens.spacing(4)
        spacing: Tokens.spacing(3)

        PageHeader {
            Layout.fillWidth: true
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
                    onClicked: root.openCreate()
                },
                D.Button {
                    objectName: "storageRefreshButton"
                    text: qsTr("刷新")
                    onClicked: if (StorageCtl) StorageCtl.refresh()
                }
            ]
        }

        // 主从：左侧池列表 + 右侧详情/卷表
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Tokens.spacing(3)

            // ---- 左侧：搜索 + 排序 + 池列表 ----
            Rectangle {
                Layout.preferredWidth: 300
                Layout.fillHeight: true
                radius: Tokens.radius(12)
                color: Tokens.surface
                border.color: Tokens.surface3
                border.width: 1

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Tokens.spacing(3)
                    spacing: Tokens.spacing(2)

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
                            Layout.fillWidth: true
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
                            height: 54
                            radius: Tokens.radius(8)
                            color: (typeof StorageCtl !== "undefined" && StorageCtl
                                    && StorageCtl.selectedName === modelData.name)
                                   ? Tokens.surface3 : "transparent"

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
                                        font.pixelSize: 13
                                        font.bold: true
                                        elide: Text.ElideRight
                                    }
                                    Text {
                                        objectName: "poolRowSub"
                                        Layout.fillWidth: true
                                        text: (modelData.active ? qsTr("活动") : qsTr("停用"))
                                              + " · " + qsTr("%1 GiB 可用").arg(modelData.availableGiB || 0)
                                        color: Tokens.textTertiary
                                        font.pixelSize: 11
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
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }
                }
            }

            // ---- 右侧：详情 / 容量条 / 卷表 ----
            Rectangle {
                objectName: "poolDetailPane"
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: Tokens.radius(12)
                color: Tokens.surface
                border.color: Tokens.surface3
                border.width: 1

                EmptyState {
                    objectName: "storageEmpty"
                    anchors.fill: parent
                    visible: root.selected.name === undefined
                    message: qsTr("请选择左侧存储池查看详情")
                }

                ScrollView {
                    id: detailScroll
                    objectName: "poolDetailScroll"
                    anchors.fill: parent
                    anchors.margins: Tokens.spacing(4)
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
                                font.pixelSize: 18
                                font.bold: true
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
                            font.pixelSize: 12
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
                                    font.pixelSize: 12
                                    Layout.fillWidth: true
                                }
                                Text {
                                    objectName: "poolUsageText"
                                    text: qsTr("%1 GiB / %2 GiB（%3%）")
                                          .arg(root.selected.usedGiB || 0)
                                          .arg(root.selected.capacityGiB || 0)
                                          .arg(root.selected.usagePercent || 0)
                                    color: Tokens.textSecondary
                                    font.pixelSize: 12
                                }
                            }
                            Rectangle {
                                objectName: "poolUsageTrack"
                                Layout.fillWidth: true
                                height: 8
                                radius: 4
                                color: Tokens.surface3
                                Rectangle {
                                    objectName: "poolUsageBar"
                                    height: parent.height
                                    radius: 4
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
                                    font.pixelSize: 13
                                }
                            }
                            FieldRow {
                                label: qsTr("可用空间")
                                Text {
                                    objectName: "poolAvailableText"
                                    text: qsTr("%1 GiB").arg(root.selected.availableGiB || 0)
                                    color: Tokens.textPrimary
                                    font.pixelSize: 13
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
                                    font.pixelSize: 13
                                    wrapMode: Text.Wrap
                                    Layout.fillWidth: true
                                }
                            }
                        }

                        // 操作
                        RowLayout {
                            Layout.fillWidth: true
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
                                objectName: "poolDeleteButton"
                                text: qsTr("删除存储池…")
                                enabled: root.selected.name !== undefined
                                onClicked: root.requestDelete()
                            }
                            Item { Layout.fillWidth: true }
                        }

                        // 状态反馈
                        Text {
                            objectName: "storageStatus"
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: (typeof StorageCtl !== "undefined" && StorageCtl)
                                  ? root.statusTextFor(StorageCtl.statusMessage) : ""
                            color: Tokens.textSecondary
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }

                        // 卷列表
                        SectionTitle { text: qsTr("卷列表") }
                        Rectangle {
                            objectName: "poolVolumesHeader"
                            Layout.fillWidth: true
                            height: 30
                            radius: Tokens.radius(8)
                            color: Tokens.surface2
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Tokens.spacing(2)
                                anchors.rightMargin: Tokens.spacing(2)
                                spacing: Tokens.spacing(2)
                                Text { text: qsTr("名称"); color: Tokens.textSecondary; font.pixelSize: 12; Layout.fillWidth: true }
                                Text { text: qsTr("容量"); color: Tokens.textSecondary; font.pixelSize: 12; Layout.preferredWidth: 70 }
                                Text { text: qsTr("格式"); color: Tokens.textSecondary; font.pixelSize: 12; Layout.preferredWidth: 60 }
                                Text { text: qsTr("被引用"); color: Tokens.textSecondary; font.pixelSize: 12; Layout.preferredWidth: 180 }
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
                                    radius: Tokens.radius(8)
                                    color: Tokens.surface2
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: Tokens.spacing(2)
                                        anchors.rightMargin: Tokens.spacing(2)
                                        spacing: Tokens.spacing(2)
                                        Text {
                                            text: modelData.name || "-"
                                            color: Tokens.textPrimary
                                            font.pixelSize: 12
                                            elide: Text.ElideMiddle
                                            Layout.fillWidth: true
                                        }
                                        Text {
                                            text: qsTr("%1 GiB").arg(modelData.capacityGiB || 0)
                                            color: Tokens.textPrimary
                                            font.pixelSize: 12
                                            Layout.preferredWidth: 70
                                        }
                                        Text {
                                            text: modelData.format || qsTr("未知")
                                            color: Tokens.textTertiary
                                            font.pixelSize: 12
                                            Layout.preferredWidth: 60
                                        }
                                        Text {
                                            objectName: "poolVolumeUsedBy_" + (modelData.name || "")
                                            text: (modelData.usedBy && modelData.usedBy.length > 0)
                                                  ? modelData.usedBy.join("、") : qsTr("未引用")
                                            color: modelData.referenced ? Tokens.textPrimary : Tokens.textTertiary
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                            Layout.preferredWidth: 180
                                        }
                                    }
                                }
                            }
                            Text {
                                objectName: "poolVolumesEmpty"
                                visible: root.volumes.length === 0
                                width: parent.width
                                text: qsTr("该存储池暂无卷")
                                color: Tokens.textTertiary
                                font.pixelSize: 12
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

    // ---- 新建目录池遮罩 ----
    Rectangle {
        id: newPoolOverlay
        objectName: "newPoolOverlay"
        anchors.fill: parent
        visible: false
        z: 40
        color: Qt.rgba(0, 0, 0, 0.35)
        MouseArea { anchors.fill: parent }

        Rectangle {
            width: 440
            height: 250
            anchors.centerIn: parent
            radius: Tokens.radius(12)
            color: Tokens.surface
            border.color: Tokens.surface3
            border.width: 1

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Tokens.spacing(4)
                spacing: Tokens.spacing(3)
                Text {
                    objectName: "newPoolTitle"
                    text: qsTr("新建目录池")
                    color: Tokens.textPrimary
                    font.pixelSize: 16
                    font.bold: true
                }
                FormGrid {
                    FieldRow {
                        label: qsTr("名称")
                        TextField {
                            id: newPoolName
                            objectName: "newPoolName"
                            Layout.fillWidth: true
                            placeholderText: qsTr("例如：data")
                        }
                    }
                    FieldRow {
                        label: qsTr("存储目录")
                        TextField {
                            id: newPoolPath
                            objectName: "newPoolPath"
                            Layout.fillWidth: true
                            placeholderText: "/var/lib/libvirt/images"
                        }
                    }
                }
                Text {
                    id: newPoolError
                    objectName: "newPoolError"
                    Layout.fillWidth: true
                    visible: text !== ""
                    color: Tokens.danger
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
                RowLayout {
                    Layout.fillWidth: true
                    Item { Layout.fillWidth: true }
                    D.Button {
                        objectName: "newPoolCancel"
                        text: qsTr("取消")
                        onClicked: root.closeCreate()
                    }
                    D.Button {
                        objectName: "newPoolOk"
                        text: qsTr("创建")
                        highlighted: true
                        onClicked: {
                            if (typeof StorageCtl === "undefined" || !StorageCtl)
                                return
                            var problem = StorageCtl.createPool(newPoolName.text, newPoolPath.text)
                            if (problem === "") {
                                root.closeCreate()
                            } else {
                                newPoolError.text = problem
                            }
                        }
                    }
                }
            }
        }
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

    function openCreate() {
        newPoolName.text = ""
        newPoolPath.text = ""
        newPoolError.text = ""
        newPoolOverlay.visible = true
        newPoolName.forceActiveFocus()
    }
    function closeCreate() {
        newPoolOverlay.visible = false
        newPoolError.text = ""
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
