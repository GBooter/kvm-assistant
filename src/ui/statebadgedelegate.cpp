#include "statebadgedelegate.h"

#include "base/vmstate.h"
#include "vmlistmodel.h"

#include <QApplication>
#include <QPainter>
#include <QPalette>

namespace {

bool isDarkPalette(const QPalette &palette)
{
    return palette.color(QPalette::Window).lightness() < 128;
}

// 药丸底色：直接用状态主色加透明度铺在白/黑底上，得到可辨认的淡色块；
// 单纯提亮后再叠透明度会让灰色（已关机）几乎看不见。
QColor badgeFill(const QColor &base, bool dark)
{
    QColor fill = base;
    fill.setAlpha(dark ? 72 : 42);
    return fill;
}

QColor badgeText(const QColor &base, bool dark)
{
    return dark ? base.lighter(170) : base.darker(150);
}

} // namespace

StateBadgeDelegate::StateBadgeDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

QColor StateBadgeDelegate::colorFor(vmstate::PowerState state)
{
    switch (state) {
    case vmstate::PowerState::Running:
        return QColor(0x2e, 0x9e, 0x4f); // 运行中：绿
    case vmstate::PowerState::Paused:
        return QColor(0xd0, 0x8a, 0x12); // 已暂停：琥珀
    case vmstate::PowerState::Pmsuspended:
        return QColor(0x6f, 0x63, 0xc9); // 休眠：紫
    case vmstate::PowerState::Crashed:
        return QColor(0xd0, 0x45, 0x45); // 崩溃：红
    case vmstate::PowerState::Shutoff:
    case vmstate::PowerState::Unknown:
    default:
        return QColor(0x8a, 0x90, 0x99); // 已关机/未知：灰
    }
}

QString StateBadgeDelegate::badgeStyleSheet(vmstate::PowerState state, bool dark)
{
    const QColor base = colorFor(state);
    const QColor fill = badgeFill(base, dark);
    const QColor text = badgeText(base, dark);
    return QStringLiteral("background-color: rgba(%1,%2,%3,%4); color: %5;"
                          " border-radius: 9px; padding: 2px 9px;")
        .arg(fill.red())
        .arg(fill.green())
        .arg(fill.blue())
        .arg(fill.alpha())
        .arg(text.name());
}

void StateBadgeDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                               const QModelIndex &index) const
{
    const QVariant stateValue = index.data(VmListModel::StateRole);
    if (!stateValue.isValid()) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }
    const QString text = index.data(Qt::DisplayRole).toString();
    if (text.isEmpty()) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    const auto state = static_cast<vmstate::PowerState>(stateValue.toInt());
    const QColor base = colorFor(state);
    const bool dark = isDarkPalette(option.palette);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    QFont font = option.font;
    font.setPointSizeF(font.pointSizeF() - 0.5);
    painter->setFont(font);
    const QFontMetrics metrics(font);

    const int dot = 6;
    const int gap = 6;
    const int padding = 8;
    const int pillHeight = qMin(22, option.rect.height() - 4);
    // +2 是刻意留的余量：QFontMetrics::horizontalAdvance 与 elidedText 的取整方向不同，
    // 宽度恰好相等时仍会被判为「放不下」，于是三字被压成「已…」。
    const int wanted = padding * 2 + dot + gap + metrics.horizontalAdvance(text) + 2;
    // 只防溢出（留 2px 让圆角不贴边），不再额外扣掉 8px 后再画。
    const int pillWidth = qMin(wanted, qMax(20, option.rect.width() - 2));
    QRect pill(0, 0, pillWidth, pillHeight);
    pill.moveCenter(option.rect.center());
    if (pill.left() < option.rect.left())
        pill.moveLeft(option.rect.left() + 2);

    const bool selected = option.state & QStyle::State_Selected;
    QColor fill = badgeFill(base, dark);
    QColor textColor = badgeText(base, dark);
    if (selected) {
        // 选中行有高亮底色，徽章改用半透明白/黑叠加，文字跟随高亮前景色。
        fill = dark ? QColor(255, 255, 255, 36) : QColor(255, 255, 255, 120);
        textColor = option.palette.color(QPalette::HighlightedText);
    }

    painter->setPen(Qt::NoPen);
    painter->setBrush(fill);
    painter->drawRoundedRect(pill, pillHeight / 2.0, pillHeight / 2.0);

    // 色点：状态的主色，选中时也跟着换成高亮前景色，保证对比度。
    const QRect dotRect(pill.left() + padding, pill.center().y() - dot / 2, dot, dot);
    painter->setBrush(selected ? textColor : base);
    painter->drawEllipse(dotRect);

    // 文字区从色点右边界算到胶囊右内边距，宽度按胶囊内框精确给足。
    const int textLeft = dotRect.right() + 1 + gap;
    const QRect textRect(textLeft, pill.top(), qMax(0, pill.right() - padding - textLeft),
                         pill.height());
    painter->setPen(textColor);
    const QString shown = metrics.elidedText(text, Qt::ElideRight, textRect.width());
    painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, shown);

    painter->restore();
}

QSize StateBadgeDelegate::sizeHint(const QStyleOptionViewItem &option,
                                   const QModelIndex &index) const
{
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(qMax(size.height(), 26));
    return size;
}
