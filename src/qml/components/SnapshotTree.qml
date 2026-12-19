// 快照树（【方案】§7.3-7、【分配】§3.6）：根「你在这里（当前状态）」+ 缩进/展开的快照节点。
// Q3 自建：扁平化展开后的行交给 Column/Repeater，不引 TreeView。
import QtQuick 2.15
import "."

Item {
    id: root
    objectName: "snapshotTree"
    property var nodes: []
    property string selectedName: ""
    property var expanded: ({})          // name -> false 表示折叠；缺省展开
    property var rows: []
    signal selected(string name)
    implicitHeight: column.implicitHeight

    onNodesChanged: rebuild()
    Component.onCompleted: rebuild()

    function rebuild() {
        var out = []
        function walk(list, depth) {
            if (!list) return
            for (var i = 0; i < list.length; ++i) {
                var n = list[i]
                var kids = n.children || []
                var open = root.expanded[n.name] !== false
                out.push({
                    name: n.name,
                    description: n.description || "",
                    createdAt: n.createdAt || "",
                    current: n.current === true,
                    includesMemory: n.includesMemory === true,
                    depth: depth,
                    hasChildren: kids.length > 0,
                    expanded: open,
                    childCount: kids.length
                })
                if (kids.length > 0 && open)
                    walk(kids, depth + 1)
            }
        }
        walk(root.nodes, 0)
        root.rows = out
    }

    function toggle(name) {
        var copy = {}
        for (var key in root.expanded)
            copy[key] = root.expanded[key]
        copy[name] = (root.expanded[name] === false) ? true : false
        root.expanded = copy
        rebuild()
    }

    Column {
        id: column
        width: root.width
        spacing: 2

        // 根：你在这里（当前状态）
        Rectangle {
            objectName: "snapshotRootHere"
            width: column.width
            height: 34
            radius: Tokens.radius(6)
            color: Tokens.surface2
            Row {
                anchors.verticalCenter: parent.verticalCenter
                leftPadding: Tokens.spacing(2)
                spacing: Tokens.spacing(2)
                Rectangle {
                    width: 10; height: 10; radius: 5
                    color: Tokens.success
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    text: qsTr("你在这里（当前状态）")
                    color: Tokens.textPrimary
                    font.pixelSize: 13
                    font.bold: true
                }
            }
        }

        Repeater {
            model: root.rows
            delegate: Rectangle {
                objectName: "snapshotNode_" + (modelData.name || "")
                width: column.width
                height: 34
                radius: Tokens.radius(6)
                color: root.selectedName === modelData.name ? Tokens.surface3 : "transparent"

                MouseArea {
                    anchors.fill: parent
                    onClicked: root.selected(modelData.name)
                }

                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    leftPadding: Tokens.spacing(2) + (modelData.depth || 0) * 18
                    spacing: Tokens.spacing(1)

                    Item {
                        width: 18; height: 24
                        Text {
                            anchors.centerIn: parent
                            visible: modelData.hasChildren
                            text: modelData.expanded ? "▾" : "▸"
                            color: Tokens.textSecondary
                            font.pixelSize: 12
                        }
                        MouseArea {
                            objectName: "snapshotToggle_" + (modelData.name || "")
                            anchors.fill: parent
                            enabled: modelData.hasChildren
                            onClicked: root.toggle(modelData.name)
                        }
                    }
                    Text {
                        objectName: "snapshotNameText"
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.current ? qsTr("%1（当前）").arg(modelData.name) : modelData.name
                        color: Tokens.textPrimary
                        font.pixelSize: 13
                        font.bold: modelData.current
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.createdAt || ""
                        color: Tokens.textTertiary
                        font.pixelSize: 11
                    }
                }
            }
        }
    }
}
