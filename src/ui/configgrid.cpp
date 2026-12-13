#include "ui/configgrid.h"

#include <QCoreApplication>
#include <QObject>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>

namespace {
constexpr int kSpacing = 16;
constexpr int kRowSpacing = 9;
} // namespace

ConfigGrid::ConfigGrid(QWidget *page)
    : m_page(page)
    , m_layout(new QGridLayout)
{
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setHorizontalSpacing(kSpacing);
    m_layout->setVerticalSpacing(kRowSpacing);
    // 左列不吃富余宽度：默认的 Preferred 策略会让它撑开，
    // 值列被推到卡片最右边，中间留下一大片空白。
    m_layout->setColumnStretch(0, 0);
    m_layout->setColumnStretch(1, 1);
}

void ConfigGrid::addField(const QString &label, QWidget *field)
{
    auto *caption = new QLabel(label, m_page);
    caption->setObjectName(QStringLiteral("configFieldLabel"));
    caption->setFixedWidth(kLabelWidth);
    caption->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_layout->addWidget(caption, m_row, 0, Qt::AlignLeft | Qt::AlignVCenter);

    // 控件不能直接放进栅格单元，有两个坑：
    //
    // 1) 固定宽度的控件（setFixedWidth）会把整列的上限卡死——栅格不会裁列宽，
    //    多余空间于是全流到标签列，值列被压成控件那么宽。
    //    实测：「CPU 核心数」那行的输入框跑到了卡片右缘，中间空一大片。
    // 2) 直接放单元的按钮/下拉框会被拉满整列（「一键接入 NAT…」变成一条长灰条）。
    //
    // 套一层可增长的容器、控件在容器内靠左，两个坑一起解决：
    // 容器的最大宽度不受限，列宽恢复正常；容器内的横向布局让控件保持自身宽度。
    auto *box = new QWidget(m_page);
    auto *row = new QHBoxLayout(box);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    row->addWidget(field);
    row->addStretch();
    m_layout->addWidget(box, m_row, 1);
    ++m_row;
}

void ConfigGrid::addFieldFilled(const QString &label, QWidget *field)
{
    auto *caption = new QLabel(label, m_page);
    caption->setObjectName(QStringLiteral("configFieldLabel"));
    caption->setFixedWidth(kLabelWidth);
    caption->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_layout->addWidget(caption, m_row, 0, Qt::AlignLeft | Qt::AlignVCenter);
    // 不加对齐约束：带对齐的控件不会撑满格子，wordWrap 的值标签就按不到列宽，
    // 结果是长文本被截成「尚未下载 Windows 客机工具盘…」→「尚未下载 Windows 客」。
    m_layout->addWidget(field, m_row, 1);
    ++m_row;
}

void ConfigGrid::addValue(QWidget *widget, Span span)
{
    if (span == Span::Full)
        m_layout->addWidget(widget, m_row, 0, 1, 2);
    else
        m_layout->addWidget(widget, m_row, 1);
    ++m_row;
}

void ConfigGrid::addFull(QWidget *widget)
{
    addValue(widget, Span::Full);
}

void ConfigGrid::addBlockTitle(const QString &title)
{
    if (!m_firstBlock) {
        auto *separator = new QFrame(m_page);
        separator->setObjectName(QStringLiteral("configSeparator"));
        separator->setFrameShape(QFrame::HLine);
        separator->setFixedHeight(1);
        m_layout->addWidget(separator, m_row, 0, 1, 2);
        ++m_row;
    }
    m_firstBlock = false;

    auto *titleLabel = new QLabel(title, m_page);
    titleLabel->setObjectName(QStringLiteral("configSubTitle"));
    m_layout->addWidget(titleLabel, m_row, 0, 1, 2, Qt::AlignLeft);
    ++m_row;
}

QWidget *ConfigGrid::makeNoteBlock(const QString &text)
{
    auto *wrap = new QWidget(m_page);
    auto *layout = new QVBoxLayout(wrap);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto *toggle = new QToolButton(wrap);
    toggle->setText(QCoreApplication::translate("ConfigGrid", "说明"));
    toggle->setCheckable(true);
    toggle->setChecked(false);
    toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggle->setArrowType(Qt::RightArrow);
    toggle->setCursor(Qt::PointingHandCursor);
    QFont toggleFont = toggle->font();
    toggleFont.setPointSizeF(toggleFont.pointSizeF() - 0.5);
    toggle->setFont(toggleFont);
    toggle->setObjectName(QStringLiteral("configNoteToggle"));

    auto *body = new QLabel(text, wrap);
    body->setObjectName(QStringLiteral("configNoteBody"));
    body->setWordWrap(true);
    body->setVisible(false);

    QObject::connect(toggle, &QToolButton::toggled, body, &QWidget::setVisible);
    QObject::connect(toggle, &QToolButton::toggled, toggle, [toggle](bool on) {
        toggle->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
    });

    layout->addWidget(toggle);
    layout->addWidget(body);
    return wrap;
}

void ConfigGrid::addNote(const QString &text, Span span)
{
    addValue(makeNoteBlock(text), span);
}

void ConfigGrid::addStatus(QLabel *label, Span span)
{
    // 动态状态与静态说明分开：说明可以折叠，状态必须一直看得见。
    // 用属性而不是 objectName 标记：这几个标签本来就有自己的 objectName
    //（natStatus / hostOnlyStatus…），改掉会丢原有的样式选择器。
    // 颜色由 VmDetailPage::refreshSectionTheme 统一上色，动态错误态自带样式时跳过。
    label->setProperty("configStatusHint", true);
    label->setWordWrap(true);
    label->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    addValue(label, span);
}

QWidget *ConfigGrid::addActionRow(const QList<QWidget *> &buttons, Span span)
{
    auto *box = new QWidget(m_page);
    auto *row = new QHBoxLayout(box);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    for (QWidget *button : buttons)
        row->addWidget(button);
    row->addStretch();
    addValue(box, span);
    return box;
}

void ConfigGrid::setRowStretch(int row, int stretch)
{
    m_layout->setRowStretch(row, stretch);
}
