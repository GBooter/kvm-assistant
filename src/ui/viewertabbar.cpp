#include "viewertabbar.h"

#include <QApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QSet>
#include <QSignalBlocker>
#include <QStyle>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

// 标签圆点：未选中用绿色，选中（蓝底）用高亮前景色。
// QTabBar 不会按 QIcon::Selected 自动换图标，必须由调用方按当前项显式切换。
QPixmap stateDot(const QColor &color)
{
    const int size = 12;
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setBrush(color);
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(QRectF(2.5, 2.5, 7.0, 7.0));
    return pix;
}

QString elided(const QString &text, int maxChars)
{
    return text.size() > maxChars ? text.left(maxChars - 1) + QStringLiteral("…") : text;
}

} // namespace

ViewerTabBar::ViewerTabBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("viewerTabBar"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 2, 6, 2);
    layout->setSpacing(0);

    m_tabs = new QTabBar(this);
    m_tabs->setObjectName(QStringLiteral("viewerTabList"));
    m_tabs->setShape(QTabBar::RoundedNorth);
    m_tabs->setExpanding(false);
    m_tabs->setTabsClosable(false); // 自己放关闭按钮，便于把信号带上域名。
    m_tabs->setUsesScrollButtons(true);
    m_tabs->setToolTip(tr("点击标签切换虚拟机显示；关闭标签只关闭显示，不影响虚拟机本身"));
    layout->addWidget(m_tabs);

    m_count = new QLabel(this);
    m_count->setObjectName(QStringLiteral("viewerTabCount"));
    m_count->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_count->setContentsMargins(0, 0, 6, 0);
    QFont countFont = m_count->font();
    countFont.setPointSizeF(countFont.pointSizeF() - 1);
    m_count->setFont(countFont);
    QColor muted = palette().color(QPalette::Text);
    muted.setAlpha(190);
    m_count->setStyleSheet(QStringLiteral("color: rgba(%1,%2,%3,%4);")
                               .arg(muted.red()).arg(muted.green())
                               .arg(muted.blue()).arg(muted.alpha()));
    layout->addWidget(m_count);

    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    m_dotNormal = QIcon(stateDot(dark ? QColor(0x7f, 0xc8, 0x9b) : QColor(0x2e, 0x9e, 0x4f)));
    m_dotSelected = QIcon(stateDot(palette().color(QPalette::HighlightedText)));

    connect(m_tabs, &QTabBar::currentChanged, this, [this](int index) {
        updateTabIcons();
        if (index >= 0 && index < m_names.size())
            emit activateRequested(m_names.at(index));
    });
}

void ViewerTabBar::setSessions(const QVector<viewer::SessionInfo> &sessions)
{
    const QString previous = m_tabs->currentIndex() >= 0 && m_tabs->currentIndex() < m_names.size()
        ? m_names.at(m_tabs->currentIndex())
        : QString();

    // 重建前的会话名集合：用来识别“这一次新打开的显示”。
    QSet<QString> known;
    for (const QString &name : m_names)
        known.insert(name);

    const QSignalBlocker blocker(m_tabs);
    while (m_tabs->count() > 0)
        m_tabs->removeTab(0);
    m_names.clear();

    for (const viewer::SessionInfo &session : sessions) {
        m_names << session.name;
        const int index = m_tabs->addTab(m_dotNormal, elided(session.name, 22));
        m_tabs->setTabData(index, session.name);
        m_tabs->setTabToolTip(index, session.name);

        auto *closeButton = new QToolButton(m_tabs);
        closeButton->setObjectName(QStringLiteral("viewerTabClose_%1").arg(index));
        closeButton->setText(QStringLiteral("×"));
        closeButton->setAutoRaise(true);
        closeButton->setFocusPolicy(Qt::StrongFocus);
        closeButton->setAccessibleName(tr("关闭 %1 的显示").arg(session.name));
        closeButton->setToolTip(tr("关闭 %1 的显示").arg(session.name));
        const QString name = session.name;
        connect(closeButton, &QToolButton::clicked, this, [this, name] {
            emit closeRequested(name);
        });
        m_tabs->setTabButton(index, QTabBar::RightSide, closeButton);
    }

    m_count->setText(tr("%1 台已打开").arg(sessions.size()));

    // 选中规则（真机验收 G6 修正）：
    // 1) 本轮新出现的会话优先成为当前标签——用户刚点开一台虚拟机，标签必须跟着走；
    // 2) 没有新会话时保留原来的选中项（关闭其它标签不跳走）；
    // 3) 原选中项也消失了，退到第一个。
    int select = -1;
    for (int i = m_names.size() - 1; i >= 0; --i) {
        if (!known.contains(m_names.at(i))) {
            select = i;
            break;
        }
    }
    if (select < 0) {
        select = m_names.indexOf(previous);
        if (select < 0)
            select = 0;
    }
    if (!m_names.isEmpty() && select < m_tabs->count())
        m_tabs->setCurrentIndex(select);
    updateTabIcons();
}

void ViewerTabBar::updateTabIcons()
{
    for (int i = 0; i < m_tabs->count(); ++i)
        m_tabs->setTabIcon(i, i == m_tabs->currentIndex() ? m_dotSelected : m_dotNormal);
}
