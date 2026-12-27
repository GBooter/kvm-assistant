// 设计稿线性图标（24×24 viewBox，SVG PathSvg 自绘；颜色由 Tokens 驱动）
import QtQuick 2.15
import QtQuick.Shapes 1.15

Item {
    id: root
    property string name: ""
    property color color: Tokens.textSecondary
    property real size: Tokens.iconLg
    property real strokeWidth: 1.8
    width: size
    height: size
    visible: name !== ""

    // 图标注册表：name → 24×24 PathSvg 路径。集中声明便于：
    // 1) 运行时回退到语义占位图标（避免 name 拼错/遗漏时整块空白）；
    // 2) 校验未知图标名（tests/test_qml_matrix 可调 knownNames() 断言）；
    // 3) 文档化所有可用图标，杜绝「有按钮无图标」。
    readonly property var paths: ({
        "power":      "M12 3v8 M6.3 6.8a8 8 0 1 0 11.4 0",
        "play":       "M7 4l12 8-12 8z",
        "pause":      "M8 5v14 M16 5v14",
        "restart":    "M4 12a8 8 0 1 0 2.4-5.7 M4 4v4.5h4.5",
        "camera":     "M3 8a2 2 0 0 1 2-2h2l1.5-2h7L17 6h2a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z M15.4 13a3.4 3.4 0 1 1-6.8 0a3.4 3.4 0 1 1 6.8 0",
        "disc":       "M21 12a9 9 0 1 1-18 0a9 9 0 1 1 18 0 M14.4 12a2.4 2.4 0 1 1-4.8 0a2.4 2.4 0 1 1 4.8 0",
        "monitor":    "M3 6a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z M8 20h8 M12 16v4",
        "fullscreen": "M4 9V4h5 M20 9V4h-5 M4 15v5h5 M20 15v5h-5",
        "gear":       "M15 12a3 3 0 1 1-6 0a3 3 0 1 1 6 0 M19.4 15a1.7 1.7 0 0 0 .34 1.87l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.7 1.7 0 0 0-1.87-.34 1.7 1.7 0 0 0-1 1.55V21a2 2 0 1 1-4 0v-.09a1.7 1.7 0 0 0-1-1.55 1.7 1.7 0 0 0-1.87.34l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06a1.7 1.7 0 0 0 .34-1.87 1.7 1.7 0 0 0-1.55-1H3a2 2 0 1 1 0-4h.09a1.7 1.7 0 0 0 1.55-1 1.7 1.7 0 0 0-.34-1.87l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.7 1.7 0 0 0 1.87.34h.09a1.7 1.7 0 0 0 1-1.55V3a2 2 0 1 1 4 0v.09a1.7 1.7 0 0 0 1 1.55 1.7 1.7 0 0 0 1.87-.34l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06a1.7 1.7 0 0 0-.34 1.87v.09a1.7 1.7 0 0 0 1.55 1H21a2 2 0 1 1 0 4h-.09a1.7 1.7 0 0 0-1.55 1z",
        "search":     "M17.5 11a6.5 6.5 0 1 1-13 0a6.5 6.5 0 1 1 13 0 M20 20l-4.2-4.2",
        "folder":     "M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z",
        "folder-open":"M3 8a2 2 0 0 1 2-2h3.6l2 2H19a2 2 0 0 1 2 2v1H6.2a2 2 0 0 0-1.9 1.4L3 19z M5.8 12h17l-2.1 6.1a2 2 0 0 1-1.9 1.4H4.2a1.5 1.5 0 0 1-1.4-1.9z",
        "folder-plus":"M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z M12 10v6 M9 13h6",
        "alert":      "M12 3l10 18H2z M12 9v5 M12 17.2v.3",
        "chev":       "M9 6l6 6-6 6",
        "chev-down":  "M6 9l6 6 6-6",
        "plus":       "M12 5v14 M5 12h14",
        "minus":      "M5 12h14",
        "x":          "M6 6l12 12 M18 6L6 18",
        "check":      "M5 13l4 4L19 7",
        "warn":       "M12 3l10 18H2z M12 9v5 M12 17.2v.3",
        "disk":       "M3 7.5a2.5 2.5 0 0 1 2.5-2.5h13a2.5 2.5 0 0 1 2.5 2.5v9a2.5 2.5 0 0 1-2.5 2.5h-13A2.5 2.5 0 0 1 3 16.5z M3 11h18 M7 15h.01 M11 15h.01",
        "net":        "M14.2 5a2.2 2.2 0 1 1-4.4 0a2.2 2.2 0 1 1 4.4 0 M7.2 18a2.2 2.2 0 1 1-4.4 0a2.2 2.2 0 1 1 4.4 0 M21.2 18a2.2 2.2 0 1 1-4.4 0a2.2 2.2 0 1 1 4.4 0 M12 7.2V12 M12 12L6.5 16 M12 12l5.5 4",
        "usb":        "M9 7V4h6v3 M7 7h10v6a5 5 0 0 1-10 0z",
        "home":       "M3 11l9-8 9 8 M5 10v10h14V10",
        "library":    "M4 5h4v14H4z M10 5h4v14h-4z M15.5 6l3.5 1-3 13-3.5-1",
        "clock":      "M20.5 12a8.5 8.5 0 1 1-17 0a8.5 8.5 0 1 1 17 0 M12 7v5l3.2 2",
        "trash":      "M4 7h16 M9 7V5h6v2 M6.5 7l1 13h9l1-13",
        "star":       "M12 3.5l2.7 5.6 6.1.8-4.5 4.3 1.1 6-5.4-2.9-5.4 2.9 1.1-6L3.2 9.9l6.1-.8z",
        "clone":      "M8 10a2 2 0 0 1 2-2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2h-8a2 2 0 0 1-2-2z M16 8V6a2 2 0 0 0-2-2H6a2 2 0 0 0-2 2v8a2 2 0 0 0 2 2h2",
        "copy":       "M9 8h10a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2H9a2 2 0 0 1-2-2V10a2 2 0 0 1 2-2z M16 8V6a2 2 0 0 0-2-2H6a2 2 0 0 0-2 2v8a2 2 0 0 0 2 2h2",
        "eject":      "M5 13l7-7 7 7z M5 18h14",
        "bolt":       "M13 2.5 4.5 13.2h6l-1 8.3 8.5-11.2h-6z",
        "arrow-down": "M12 4.5v14.5 M6 13.5l6 6 6-6",
        "edit":       "M4 20l4.2-1 10.6-10.6a2 2 0 0 0 0-2.8l-.4-.4a2 2 0 0 0-2.8 0L5 15.8z",
        "info":       "M21 12a9 9 0 1 1-18 0a9 9 0 1 1 18 0 M12 11v6 M12 7.5v.3",
        "user":       "M12 4a4 4 0 1 1 0 8a4 4 0 1 1 0-8z M4.5 20a7.5 7.5 0 0 1 15 0",
        "license":    "M12 3l7 3v5c0 4.5-3 8-7 10-4-2-7-5.5-7-10V6z M9 12l2 2 4-4",
        "link":       "M10 14a4 4 0 0 0 5.7 0l3-3a4 4 0 0 0-5.7-5.7l-1.5 1.5 M14 10a4 4 0 0 0-5.7 0l-3 3a4 4 0 0 0 5.7 5.7l1.5-1.5",
        "external":   "M7 17 17 7 M9 7h8v8",
        "import":     "M12 3v12 M7 10l5 5 5-5 M4 21h16",
        "download":   "M12 3v11 M7.5 10l4.5 4.5L16.5 10 M4 20h16",
        "refresh":    "M20 11a8 8 0 0 0-14.8-3 M4 4v4h4 M4 13a8 8 0 0 0 14.8 3 M20 20v-4h-4",
        "cad":        "M3 8a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z M7 10h.01 M11 10h.01 M15 10h.01 M7 14h10",
        "list":       "M8 6h13 M8 12h13 M8 18h13 M3.5 6h.01 M3.5 12h.01 M3.5 18h.01",
        "panel":      "M3 6a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z M9 4.8v14.4",
        // 侧栏显示/隐藏：圆角面板 + 左侧分隔线 + 方向箭头（隐藏=向左折叠，显示=向右展开）。
        // 面板与分隔线坐标对齐半像素中心，16px 渲染时上下左右描边粗细一致。
        "sidebar-hide": "M5.75 3.75h12.5a2 2 0 0 1 2 2v12.5a2 2 0 0 1-2 2H5.75a2 2 0 0 1-2-2V5.75a2 2 0 0 1 2-2z M9.75 4.65v14.7 M17 8l-4.5 4 4.5 4",
        "sidebar-show": "M5.75 3.75h12.5a2 2 0 0 1 2 2v12.5a2 2 0 0 1-2 2H5.75a2 2 0 0 1-2-2V5.75a2 2 0 0 1 2-2z M9.75 4.65v14.7 M12.5 8l4.5 4-4.5 4",
        "save":       "M5 4h11l3 3v13H5z M8 4v5h7V4 M8 20v-6h8v6",
        "open":       "M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v1H3z M3 10h18l-2 8a2 2 0 0 1-2 1.5H5A2 2 0 0 1 3 18z",
        "exit":       "M10 4H5v16h5 M14 8l4 4-4 4 M18 12H9",
        "window":     "M3 7a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z M3 9h18",
        // 还原（最大化态窗口按钮）：后窗 + 前窗错位叠放
        "restore":    "M8 8V6a2 2 0 0 1 2-2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2h-2 M5 8h10a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-8a2 2 0 0 1 2-2z",
        "menu":       "M4 6h16 M4 12h16 M4 18h16"
    })

    function hasIcon(n) {
        return Object.prototype.hasOwnProperty.call(root.paths, n);
    }
    function knownNames() {
        return Object.keys(root.paths);
    }
    function pathFor(n) {
        // 兼容旧调用：未知名称回退到语义占位图标（info），避免整块空白且不抛错。
        return root.hasIcon(n) ? root.paths[n] : root.paths["info"];
    }

    Shape {
        width: 24
        height: 24
        scale: root.size / 24
        transformOrigin: Item.TopLeft
        ShapePath {
            strokeColor: root.color
            strokeWidth: root.strokeWidth
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: root.pathFor(root.name) }
        }
    }
}
