#include "vmrowdelegate.h"

#include "base/vmstate.h"
#include "vmlistmodel.h"

#include <QAbstractItemModel>
#include <QApplication>
#include <QDrag>
#include <QEvent>
#include <QFontMetrics>
#include <QIcon>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QPolygonF>
#include <QStyle>
#include <QWidget>

namespace {

constexpr int kPadLeft = 12;
constexpr int kPadRight = 10;

QColor withAlpha(QColor color, int alpha)
{
    color.setAlpha(alpha);
    return color;
}

// 行内两个动作按钮的图标一律手绘。
// 原因：QStyle::standardIcon(SP_ComputerIcon) 是位图资源，在 1.75 缩放下被缩小成
// 一块蓝色显示器「方块」，与左侧矢量的 ▶ 风格不一，也不随主题换色；「···」走文字
// 绘制时还会被字体度量吃掉后两个点，只剩一个点。手绘后两者都是矢量、都吃传入色。
void drawPlayGlyph(QPainter *painter, const QRect &area, const QColor &color)
{
    const qreal h = area.height() * 0.62;
    const qreal w = h * 0.88;
    const QPointF center = area.center() + QPointF(0.6, 0.0); // 视觉重心略右偏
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
    const qreal w = area.width() * 0.78;
    const qreal h = w * 0.66;
    const QRectF screen(area.center().x() - w / 2.0,
                        area.center().y() - h / 2.0 - 1.0, w, h);
    QPen pen(color);
    pen.setWidthF(1.5);
    pen.setJoinStyle(Qt::RoundJoin);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(screen, 2.0, 2.0);
    // 底座：一根立柱 + 一条横线，让「显示器」在小尺寸下仍可辨识。
    const qreal stemTop = screen.bottom();
    painter->drawLine(QPointF(screen.center().x(), stemTop),
                      QPointF(screen.center().x(), stemTop + 2.5));
    painter->drawLine(QPointF(screen.center().x() - w * 0.26, stemTop + 2.5),
                      QPointF(screen.center().x() + w * 0.26, stemTop + 2.5));
}

void drawMoreDots(QPainter *painter, const QRect &area, const QColor &color)
{
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    const qreal radius = 1.5;
    const qreal step = 4.5;
    const QPointF center = area.center();
    for (int i = -1; i <= 1; ++i)
        painter->drawEllipse(QPointF(center.x() + i * step, center.y()), radius, radius);
}

} // namespace

VmRowDelegate::VmRowDelegate(QAbstractItemModel *model, QObject *parent)
    : QStyledItemDelegate(parent)
    // 值成员不能挂在 parent 下：QObject 析构时会 delete children，
    // 之后再析构成员就是二次释放。这里必须传 nullptr。
    , m_model(model)
    , m_badge(nullptr)
{
}

QSize VmRowDelegate::sizeHint(const QStyleOptionViewItem &option,
                              const QModelIndex &index) const
{
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(kRowHeight);
    return size;
}

QRect VmRowDelegate::handleRect(const QRect &cellRect)
{
    return QRect(cellRect.left(), cellRect.top(), kHandleWidth, cellRect.height());
}

QRect VmRowDelegate::primaryRect(const QRect &cellRect)
{
    const int x = cellRect.left() + kBadgePad + kBadgeWidth + kButtonGap;
    // 与徽章、名称、备注同处第一行基线：三者中心都落在 kFirstLineHeight/2 上。
    // 原先按整行 56px 居中，徽章却按 38px 居中，两者差 9px，行内元素看着是斜的。
    const int y = cellRect.top() + (kFirstLineHeight - kButtonSize) / 2;
    return QRect(x, y, kButtonSize, kButtonSize);
}

QRect VmRowDelegate::moreRect(const QRect &cellRect)
{
    const int x = primaryRect(cellRect).right() + 1 + kButtonGap;
    const int y = primaryRect(cellRect).top();
    return QRect(x, y, kButtonSize, kButtonSize);
}

VmRowDelegate::Zone VmRowDelegate::hitTest(const QRect &cellRect, int column,
                                            const QPoint &pos)
{
    if (!cellRect.contains(pos))
        return Zone::None;

    if (column == VmListModel::Name) {
        if (pos.x() < cellRect.left() + kHandleWidth)
            return Zone::Handle;
        return Zone::Name;
    }
    if (column == VmListModel::State) {
        if (primaryRect(cellRect).contains(pos))
            return Zone::Primary;
        if (moreRect(cellRect).contains(pos))
            return Zone::More;
        return Zone::Badge;
    }
    if (column == VmListModel::Note)
        return Zone::Note;
    // 隐藏列（Vcpu/Memory/Ip）不参与命中，落到名称默认行为。
    return Zone::Name;
}

void VmRowDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                          const QModelIndex &index) const
{
    // 行高不够时（例如被外部强制压缩）退回默认绘制，宁可朴素也不要画重叠。
    if (option.rect.height() < kFirstLineHeight) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    // 1) 背景 / 选中 / 焦点框：交给样式画，但屏蔽文字（避免名称被画两遍）。
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    const QString rawText = opt.text;
    opt.text.clear();
    opt.icon = QIcon();
    opt.features.setFlag(QStyleOptionViewItem::HasDisplay, false);
    const QWidget *widget = option.widget;
    QStyle *style = widget ? widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);

    const bool selected = option.state & QStyle::State_Selected;
    const QColor primary = selected ? option.palette.color(QPalette::HighlightedText)
                                    : option.palette.color(QPalette::Text);
    const QColor secondary = selected
        ? withAlpha(option.palette.color(QPalette::HighlightedText), 180)
        : withAlpha(option.palette.color(QPalette::Text), 145);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QRect rect = option.rect;
    const QRect content(rect.left() + kPadLeft, rect.top(),
                        qMax(0, rect.width() - kPadLeft - kPadRight), rect.height());
    // 两行文字块在行内垂直居中：24 + 18 = 42，上下各留约 7。
    const QRect firstLine(content.left(), rect.top() + 7, content.width(), 24);
    const QRect secondLine(content.left(), rect.top() + 31, content.width(), 18);

    if (index.column() == VmListModel::State) {
        // 状态徽章限制在左 kBadgeWidth 内，右侧留给主操作与更多按钮。
        QStyleOptionViewItem badgeOpt = option;
        QRect badgeRect = rect;
        badgeRect.setLeft(rect.left() + kBadgePad);
        badgeRect.setWidth(kBadgeWidth);
        badgeRect.setHeight(kFirstLineHeight);
        badgeOpt.rect = badgeRect;
        m_badge.paint(painter, badgeOpt, index);

        // 主操作与更多按钮：关机态=启动三角，运行/暂停态=显示器图标（打开显示）。
        const auto stateValue = index.data(VmListModel::StateRole);
        const int state = stateValue.isValid() ? stateValue.toInt() : -1;
        const bool canStart = (state == static_cast<int>(vmstate::PowerState::Shutoff)
                               || state == static_cast<int>(vmstate::PowerState::Unknown));

        const QColor highlight = option.palette.color(QPalette::Highlight);
        const auto paintHover = [&](const QRect &zoneRect, Zone zone) {
            if (m_hoverZone != zone)
                return;
            painter->setPen(Qt::NoPen);
            painter->setBrush(withAlpha(highlight, 90));
            painter->drawRoundedRect(zoneRect.adjusted(0, 0, -1, -1), 5, 5);
        };

        const QRect primaryZone = primaryRect(rect);
        paintHover(primaryZone, Zone::Primary);
        const QRect primaryIcon = primaryZone.adjusted(3, 3, -3, -3);
        if (canStart)
            drawPlayGlyph(painter, primaryIcon, primary);
        else
            drawDisplayGlyph(painter, primaryIcon, primary);

        const QRect moreZone = moreRect(rect);
        paintHover(moreZone, Zone::More);
        drawMoreDots(painter, moreZone.adjusted(4, 4, -4, -4), primary);
    } else if (index.column() == VmListModel::Name) {
        // A 区拖拽手柄：6 点 grip，常态淡、悬停加深。
        const QRect handle = handleRect(rect);
        const bool handleHot = (m_hoverZone == Zone::Handle);
        const QColor gripColor = handleHot
            ? option.palette.color(QPalette::Text)
            : option.palette.color(QPalette::Mid);
        painter->setPen(Qt::NoPen);
        painter->setBrush(gripColor);
        const int cx = handle.center().x() - 3;
        const int cy = rect.top() + 16;
        for (int col = 0; col < 2; ++col) {
            for (int row = 0; row < 3; ++row)
                painter->drawEllipse(QRect(cx + col * 6, cy + row * 5, 3, 3));
        }

        // B 区名称与摘要：整体右移 kHandleWidth，给手柄让位。
        QRect nameLine = firstLine;
        nameLine.setLeft(firstLine.left() + kHandleWidth);
        nameLine.setWidth(qMax(0, firstLine.width() - kHandleWidth));
        QFont nameFont = option.font;
        nameFont.setBold(true);
        nameFont.setPointSizeF(nameFont.pointSizeF() + 0.5);
        painter->setFont(nameFont);
        painter->setPen(primary);
        painter->drawText(nameLine, Qt::AlignLeft | Qt::AlignVCenter,
                          QFontMetrics(nameFont).elidedText(rawText, Qt::ElideRight,
                                                            nameLine.width()));

        const QString summary = index.data(VmListModel::SummaryRole).toString();
        if (!summary.isEmpty()) {
            QRect summaryLine = secondLine;
            summaryLine.setLeft(secondLine.left() + kHandleWidth);
            summaryLine.setWidth(qMax(0, secondLine.width() - kHandleWidth));
            QFont summaryFont = option.font;
            summaryFont.setPointSizeF(qMax(6.0, summaryFont.pointSizeF() - 1.0));
            painter->setFont(summaryFont);
            painter->setPen(secondary);
            painter->drawText(summaryLine, Qt::AlignLeft | Qt::AlignVCenter,
                              QFontMetrics(summaryFont).elidedText(summary, Qt::ElideRight,
                                                                   summaryLine.width()));
        }
    } else {
        // 备注等单行文本：与第一行对齐，避免挂在两行中间。
        painter->setFont(option.font);
        painter->setPen(secondary);
        const QRect textRect(firstLine.left(), firstLine.top(),
                             qMax(0, firstLine.width() - 2), firstLine.height());
        painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
                          QFontMetrics(option.font).elidedText(rawText, Qt::ElideRight,
                                                               textRect.width()));
    }

    // 2) 行底一条极淡的分隔线，替代斑马纹；选中行不画，免得在高亮底色上留脏边。
    if (!selected && index.row() >= 0) {
        painter->setPen(withAlpha(option.palette.color(QPalette::Text), 20));
        const int y = rect.bottom();
        painter->drawLine(rect.left(), y, rect.right(), y);
    }

    painter->restore();
}

void VmRowDelegate::updateHover(const QModelIndex &index, Zone zone)
{
    if (zone == m_hoverZone)
        return;
    const QModelIndex previous(m_pressedIndex);
    m_hoverZone = zone;
    // 通知视图重绘该行，让手柄/按钮 hover 态生效；不改任何数据。
    Q_EMIT sizeHintChanged(index);
    if (previous.isValid() && previous != index)
        Q_EMIT sizeHintChanged(previous);
    m_pressedIndex = index;
}

bool VmRowDelegate::editorEvent(QEvent *event, QAbstractItemModel *model,
                                const QStyleOptionViewItem &option,
                                const QModelIndex &index)
{
    Q_UNUSED(model)
    if (!index.isValid() || (event->type() != QEvent::MouseButtonPress
                             && event->type() != QEvent::MouseButtonRelease
                             && event->type() != QEvent::MouseMove
                             && event->type() != QEvent::Leave))
        return false;
    const auto *mouse = static_cast<QMouseEvent *>(event);
    const QPoint pos = mouse->position().toPoint();
    const Zone zone = hitTest(option.rect, index.column(), pos);

    switch (event->type()) {
    case QEvent::MouseMove:
        updateHover(index, zone);
        // 手柄区按下后移动超过阈值 -> 显式拖拽（仅手柄可拖）。
        if (m_pressedZone == Zone::Handle && m_pressedIndex == index
            && (pos - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
            m_pressedZone = Zone::None;
            if (m_model && option.widget) {
                const QModelIndexList indexes{index};
                if (QMimeData *mime = m_model->mimeData(indexes)) {
                    // 拖拽"源"必须是 view 自己（option.widget）：配合 vmlistpage 里的
                    // InternalMove 模式，Qt 才接受"自己拖自己"的 drop。
                    // 反过来把源换成顶层窗口不会更好——那会走外部 Xdnd 路径，
                    // 事件反而到不了 view（V1 实测过，勿再尝试）。
                    auto *drag = new QDrag(const_cast<QWidget *>(option.widget));
                    drag->setMimeData(mime);
                    drag->exec(Qt::MoveAction);
                }
            }
            return true;
        }
        break;
    case QEvent::MouseButtonPress:
        if (mouse->button() != Qt::LeftButton)
            return false;
        m_pressedZone = zone;
        m_pressPos = pos;
        m_pressedIndex = index;
        // 手柄/按钮区消费 press，避免视图据此开始整行选择或整行拖拽。
        return zone == Zone::Handle || zone == Zone::Primary || zone == Zone::More;
    case QEvent::MouseButtonRelease: {
        if (mouse->button() != Qt::LeftButton)
            return false;
        const bool sameZone = (zone == m_pressedZone);
        const Zone pressed = m_pressedZone;
        m_pressedZone = Zone::None;
        if (!sameZone)
            return false;
        if (pressed == Zone::Primary) {
            Q_EMIT primaryActionRequested(index);
            return true;
        }
        if (pressed == Zone::More) {
            Q_EMIT moreRequested(index, mouse->globalPosition().toPoint());
            return true;
        }
        if (pressed == Zone::Handle)
            return true;  // 单击手柄：不触发选择，仅作视觉反馈
        break;
    }
    case QEvent::Leave:
        updateHover(index, Zone::None);
        break;
    default:
        break;
    }
    return false;
}
