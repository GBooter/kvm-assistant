#ifndef STATEBADGEDELEGATE_H
#define STATEBADGEDELEGATE_H

// 状态列委托：把纯文字换成“色点 + 药丸底色”的徽章。
// 颜色随 DTK 亮/暗主题自适应，选中行仍保持可读。

#include <QStyledItemDelegate>

namespace vmstate {
enum class PowerState;
}

class StateBadgeDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    explicit StateBadgeDelegate(QObject *parent = nullptr);

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

    // 状态 → 主色。detail 面板复用同一套颜色，保证列表与详情一致。
    static QColor colorFor(vmstate::PowerState state);
    // 生成与主题匹配的“浅底深字”徽章样式，供 QLabel 复用（详情面板）。
    static QString badgeStyleSheet(vmstate::PowerState state, bool dark);
};

#endif // STATEBADGEDELEGATE_H
