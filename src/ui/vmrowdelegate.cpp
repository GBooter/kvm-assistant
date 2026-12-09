#include "vmrowdelegate.h"

#include "vmlistmodel.h"

#include <QApplication>
#include <QFontMetrics>
#include <QPainter>
#include <QPalette>
#include <QStyle>

namespace {

constexpr int kPadLeft = 12;
constexpr int kPadRight = 10;

QColor withAlpha(QColor color, int alpha)
{
    color.setAlpha(alpha);
    return color;
}

} // namespace

VmRowDelegate::VmRowDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
    // 值成员不能挂在 parent 下：QObject 析构时会 delete children，
    // 之后再析构成员就是二次释放。这里必须传 nullptr。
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

void VmRowDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                          const QModelIndex &index) const
{
    // 行高不够时（例如被外部强制压缩）退回默认绘制，宁可朴素也不要画重叠。
    if (option.rect.height() < kFirstLineHeight + 8) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    // 1) 背景 / 选中 / 交替行 / 焦点框：交给样式画，但屏蔽文字。
    //    注意不能用 QStyledItemDelegate::paint —— 它内部会再次 initStyleOption，
    //    把清掉的文字重新填回来，导致名称被画两遍。drawControl 直接用这份 option。
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    const QString rawText = opt.text;
    opt.text.clear();
    opt.icon = QIcon();
    // 只清 text 还不够：样式仍会把该单元格当作“有内容”来布局，
    // 在高 DPI 下会多画一遍默认文字。连 HasDisplay 一起摘掉。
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
        // 徽章只占第一行的高度，保证与名称同一基线，而不是浮在两行之间。
        QStyleOptionViewItem badgeOpt = option;
        QRect badgeRect = rect;
        badgeRect.setHeight(kFirstLineHeight);
        badgeOpt.rect = badgeRect;
        m_badge.paint(painter, badgeOpt, index);
    } else if (index.column() == VmListModel::Name) {
        QFont nameFont = option.font;
        nameFont.setBold(true);
        nameFont.setPointSizeF(nameFont.pointSizeF() + 0.5);
        painter->setFont(nameFont);
        painter->setPen(primary);
        painter->drawText(firstLine, Qt::AlignLeft | Qt::AlignVCenter,
                          QFontMetrics(nameFont).elidedText(rawText, Qt::ElideRight,
                                                            firstLine.width()));

        const QString summary = index.data(VmListModel::SummaryRole).toString();
        if (!summary.isEmpty()) {
            QFont summaryFont = option.font;
            summaryFont.setPointSizeF(qMax(6.0, summaryFont.pointSizeF() - 1.0));
            painter->setFont(summaryFont);
            painter->setPen(secondary);
            painter->drawText(secondLine, Qt::AlignLeft | Qt::AlignVCenter,
                              QFontMetrics(summaryFont).elidedText(summary, Qt::ElideRight,
                                                                   secondLine.width()));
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
