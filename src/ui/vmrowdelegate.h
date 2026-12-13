#pragma once

#include <QStyledItemDelegate>

#include "statebadgedelegate.h"

class QAbstractItemModel;

// 列表页的“卡片式行”绘制（B3 行内交互分区版）：
//   名称列画两行（名称 + 规格摘要），最左 20px 为拖拽手柄；
//   状态列加宽到 120px，容纳「状态徽章 + 主操作按钮 + 更多按钮」；
//   备注列单行且与第一行对齐。
// 背景/选中/焦点框仍交给基类画，这里只接管前景与行内命中区。
//
// 命中区判定抽成静态 hitTest()，可脱离 Qt 事件单测；editorEvent 只做分发：
//   A 手柄 -> 手动 QDrag（仅此区可拖，避免吞掉按钮点击）
//   D 主操作 -> primaryActionRequested(index)
//   E 更多 -> moreRequested(index, 全局坐标)
//   其它区 -> 返回 false，交给 QTableView 默认选择逻辑（Ctrl/Shift 多选不变）
class VmRowDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    explicit VmRowDelegate(QAbstractItemModel *model, QObject *parent = nullptr);

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override;
    bool editorEvent(QEvent *event, QAbstractItemModel *model,
                     const QStyleOptionViewItem &option,
                     const QModelIndex &index) override;

    // 行内命中区（A~F）。命中判定顺序：手柄>主操作>配置>更多>其它。
    enum class Zone { None, Handle, Name, Badge, Primary, Config, More, Note };

    // 纯函数：给定单元格矩形、列号、鼠标局部坐标，返回命中区。
    // 列几何与 paint 共用同一套常量，保证绘制与命中不漂移。
    static Zone hitTest(const QRect &cellRect, int column,
                        const QPoint &pos);

    // 行高：两行文字（22 + 18）+ 上下留白。
    static constexpr int kRowHeight = 56;
    // 第一行占用的高度。状态胶囊与备注列都对齐这一块，形成一条视觉基线。
    static constexpr int kFirstLineHeight = 38;

    // 几何常量（供 hitTest / paint / 测试共用）。
    static constexpr int kHandleWidth = 20;   // A 区：Name 列左侧
    // C 区：状态胶囊。胶囊把「状态」和「电源动作」合在一起（已关机·启动 /
    // 运行中·打开显示），宽度定尺，各行胶囊右缘对齐，动作区位置不动。
    static constexpr int kChipWidth = 150;
    static constexpr int kButtonSize = 24;    // 配置 / 更多按钮的边长
    static constexpr int kButtonGap = 4;      // 胶囊与按钮、按钮之间的间距
    static constexpr int kBadgePad = 4;       // State 列左内边距
    static constexpr int kConfigWidth = 44;   // 「配置」文字按钮宽度
    static constexpr int kStateColumnWidth = 236; // 4+150+6+44+4+24+4(右余量)

signals:
    void primaryActionRequested(const QModelIndex &index);
    void configRequested(const QModelIndex &index);
    void moreRequested(const QModelIndex &index, const QPoint &globalPos);

private:
    // 状态列内各分区的局部矩形（相对单元格）。
    static QRect primaryRect(const QRect &cellRect);
    static QRect configRect(const QRect &cellRect);
    static QRect moreRect(const QRect &cellRect);
    // 手柄区矩形（相对单元格）。
    static QRect handleRect(const QRect &cellRect);

    // 命中区是否落在按钮上（用于 hover 视觉反馈）。
    void updateHover(const QModelIndex &index, Zone zone);

    QAbstractItemModel *m_model = nullptr;   // 手柄拖拽生成 MIME 用
    StateBadgeDelegate m_badge;
    Zone m_pressedZone = Zone::None;         // 记录 press 落在哪个区，move 时判定拖拽
    QPoint m_pressPos;                       // 手柄 press 起点
    QPersistentModelIndex m_pressedIndex;
    Zone m_hoverZone = Zone::None;
};
