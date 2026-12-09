#pragma once

#include <QStyledItemDelegate>

#include "statebadgedelegate.h"

// 列表页的“卡片式行”绘制：
//   名称列画两行（名称 + 规格摘要），状态列是第一行的徽章，备注列单行且与第一行对齐。
// 背景/选中/交替行/焦点框仍交给基类画，这里只接管前景，避免与样式系统打架。
class VmRowDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    explicit VmRowDelegate(QObject *parent = nullptr);

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override;

    // 行高：两行文字（22 + 18）+ 上下留白。
    static constexpr int kRowHeight = 56;
    // 第一行占用的高度。状态徽章与备注列都对齐这一块，形成一条视觉基线。
    static constexpr int kFirstLineHeight = 38;

private:
    // 状态列复用现有徽章绘制，避免两处颜色/圆角各写一遍。
    StateBadgeDelegate m_badge;
};
