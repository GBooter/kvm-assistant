#include "statebadgedelegate.h"

#include "base/vmstate.h"
#include "vmlistmodel.h"

#include <QApplication>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QPolygonF>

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

// 动作图标手绘：位图标准图标在 1.75 缩放下会糊成色块，且不随主题换色。
void drawPlayGlyph(QPainter *painter, const QRect &area, const QColor &color)
{
    const qreal h = area.height() * 0.72;
    const qreal w = h * 0.86;
    const QPointF center = area.center() + QPointF(0.5, 0.0);
    QPolygonF triangle;
    triangle << QPointF(center.x() - w / 2.0, center.y() - h / 2.0)
             << QPointF(center.x() - w / 2.0, center.y() + h / 2.0)
             << QPointF(center.x() + w / 2.0, center.y());
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawPolygon(triangle);
}

void drawDisplayGlyph(QPainter *painter, const QRect &area, const QColor &color)
{
    const qreal w = area.width() * 0.92;
    const qreal h = w * 0.7;
    const QRectF screen(area.center().x() - w / 2.0, area.center().y() - h / 2.0 - 0.5, w, h);
    QPen pen(color);
    pen.setWidthF(1.3);
    pen.setJoinStyle(Qt::RoundJoin);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(screen, 1.5, 1.5);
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
    const QString stateText = index.data(Qt::DisplayRole).toString();
    if (stateText.isEmpty()) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    const auto state = static_cast<vmstate::PowerState>(stateValue.toInt());
    const QColor base = colorFor(state);
    const bool dark = isDarkPalette(option.palette);
    const bool selected = option.state & QStyle::State_Selected;

    // 状态与电源动作合成一个胶囊：左边是状态（色点+文字），右边是动作（文字+图标）。
    // 原来只有一个 ▶ / 显示器图标，用户看不出那是「启动」，也不知道点它会干什么。
    const QString action = vmstate::canStart(state) ? tr("启动") : tr("打开显示");
    const bool startAction = vmstate::canStart(state);

    QFont font = option.font;
    font.setPointSizeF(font.pointSizeF() - 0.5);
    painter->setFont(font);
    const QFontMetrics metrics(font);

    const int dot = 6;
    const int gap = 6;
    const int padding = 9;
    const int iconSize = 11;
    const int pillHeight = qMin(24, option.rect.height() - 4);
    const int pillWidth = qMax(60, option.rect.width());

    QRect pill(option.rect.left(), 0, pillWidth, pillHeight);
    pill.moveTop(option.rect.top() + (option.rect.height() - pillHeight) / 2);

    QColor fill = badgeFill(base, dark);
    QColor textColor = badgeText(base, dark);
    if (selected) {
        // 选中行整行是高亮底，胶囊改用半透明白/黑叠加，文字跟随高亮前景色。
        fill = dark ? QColor(255, 255, 255, 36) : QColor(255, 255, 255, 120);
        textColor = option.palette.color(QPalette::HighlightedText);
    }
    const QColor actionColor = selected ? option.palette.color(QPalette::HighlightedText)
                                        : option.palette.color(QPalette::Text);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(fill);
    painter->drawRoundedRect(pill, pillHeight / 2.0, pillHeight / 2.0);

    // 左：色点 + 状态文字
    const QRect dotRect(pill.left() + padding, pill.center().y() - dot / 2, dot, dot);
    painter->setBrush(selected ? textColor : base);
    painter->drawEllipse(dotRect);

    const int stateLeft = dotRect.right() + 1 + gap;
    painter->setPen(textColor);
    painter->drawText(QRect(stateLeft, pill.top(), pill.right() - padding - stateLeft,
                            pill.height()),
                      Qt::AlignLeft | Qt::AlignVCenter,
                      metrics.elidedText(stateText, Qt::ElideRight,
                                         qMax(0, pill.right() - padding - stateLeft)));

    // 右：动作文字 + 图标（整体右对齐，形成稳定的“按钮区”）
    const int actionTextWidth = metrics.horizontalAdvance(action);
    const int iconLeft = pill.right() - padding - iconSize;
    painter->setPen(actionColor);
    painter->drawText(QRect(iconLeft - gap - actionTextWidth, pill.top(), actionTextWidth,
                            pill.height()),
                      Qt::AlignRight | Qt::AlignVCenter, action);

    const QRect iconRect(iconLeft, pill.center().y() - iconSize / 2, iconSize, iconSize);
    if (startAction)
        drawPlayGlyph(painter, iconRect, actionColor);
    else
        drawDisplayGlyph(painter, iconRect, actionColor);

    painter->restore();
}

QSize StateBadgeDelegate::sizeHint(const QStyleOptionViewItem &option,
                                   const QModelIndex &index) const
{
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(qMax(size.height(), 26));
    return size;
}
