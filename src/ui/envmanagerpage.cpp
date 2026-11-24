#include "envmanagerpage.h"

#include "base/envmanagerlogic.h"

#include <QDateTime>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStringList>
#include <QVBoxLayout>
#include <QtConcurrentRun>

#include <iterator>

namespace {

// 与 §2.1.1 及 EnvDetector::detectAll() 的顺序严格一致。
constexpr env::Card kCardOrder[] = {
    env::Card::CpuVirt,
    env::Card::KvmModule,
    env::Card::DevKvm,
    env::Card::Packages,
    env::Card::Libvirtd,
    env::Card::Groups,
    env::Card::DefaultNet,
    env::Card::DefaultPool,
    env::Card::Win11Ready,
};

constexpr int kStaleMs = 30 * 1000;   // 页面重新可见且距上次检测超过 30s 时自动重测

} // namespace

EnvManagerPage::EnvManagerPage(QWidget *parent)
    : QWidget(parent)
    , m_watcher(new QFutureWatcher<DetectResult>(this))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 12, 16, 16);
    layout->setSpacing(8);

    // ---- 头部：标题 + 汇总 + 刷新 ----
    auto *header = new QHBoxLayout;
    auto *title = new QLabel(tr("环境检测"), this);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() + 2);
    title->setFont(titleFont);
    m_summary = new QLabel(tr("正在检测…"), this);
    m_summary->setWordWrap(true);
    m_refresh = new QPushButton(tr("重新检测"), this);
    header->addWidget(title);
    header->addSpacing(8);
    header->addWidget(m_summary, 1);
    header->addWidget(m_refresh);
    layout->addLayout(header);

    // ---- 宿主资源 ----
    m_host = new QLabel(tr("宿主资源读取中…"), this);
    m_host->setWordWrap(true);
    layout->addWidget(m_host);

    // ---- 九卡 3×3 ----
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(8);
    for (int i = 0; i < int(std::size(kCardOrder)); ++i) {
        auto *frame = new QFrame(this);
        frame->setFrameShape(QFrame::StyledPanel);
        frame->setMinimumHeight(112);

        auto *cardLayout = new QVBoxLayout(frame);
        cardLayout->setContentsMargins(10, 8, 10, 8);
        cardLayout->setSpacing(4);

        CardUi ui;
        ui.frame = frame;
        ui.title = new QLabel(envmgr::cardTitle(kCardOrder[i]), frame);
        QFont cardTitleFont = ui.title->font();
        cardTitleFont.setBold(true);
        ui.title->setFont(cardTitleFont);
        ui.state = new QLabel(tr("检测中…"), frame);
        ui.detail = new QLabel(frame);
        ui.detail->setWordWrap(true);
        ui.guidance = new QLabel(frame);
        ui.guidance->setWordWrap(true);
        QFont smallFont = ui.guidance->font();
        smallFont.setPointSizeF(smallFont.pointSizeF() - 0.5);
        ui.detail->setFont(smallFont);
        ui.guidance->setFont(smallFont);

        cardLayout->addWidget(ui.title);
        cardLayout->addWidget(ui.state);
        cardLayout->addWidget(ui.detail);
        cardLayout->addWidget(ui.guidance);
        cardLayout->addStretch(1);

        grid->addWidget(frame, i / 3, i % 3);
        m_cards << ui;
    }
    layout->addLayout(grid, 1);

    // ---- 入口（⑦a 只展示不可用）----
    auto *actions = new QHBoxLayout;
    m_install = new QPushButton(tr("一键安装"), this);
    m_repair = new QPushButton(tr("一键修复"), this);
    m_uninstall = new QPushButton(tr("卸载环境"), this);
    for (QPushButton *button : {m_install, m_repair, m_uninstall})
        button->setEnabled(false);
    const QString pending = tr("环境安装/修复/卸载将在后续批次提供，本页目前只读。");
    m_install->setToolTip(pending);
    m_repair->setToolTip(pending);
    m_uninstall->setToolTip(pending);

    m_updated = new QLabel(this);
    QFont smallFont = m_updated->font();
    smallFont.setPointSizeF(smallFont.pointSizeF() - 0.5);
    m_updated->setFont(smallFont);

    actions->addWidget(m_install);
    actions->addWidget(m_repair);
    actions->addWidget(m_uninstall);
    actions->addStretch(1);
    actions->addWidget(m_updated);
    layout->addLayout(actions);

    connect(m_refresh, &QPushButton::clicked, this, &EnvManagerPage::refresh);
    connect(m_watcher, &QFutureWatcher<DetectResult>::finished, this, [this] {
        applyResult(m_watcher->result());
        setBusy(false);
        m_lastDetectMs = QDateTime::currentMSecsSinceEpoch();
        m_updated->setText(tr("检测于 %1")
                               .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"))));
    });
}

EnvManagerPage::~EnvManagerPage() = default;

void EnvManagerPage::refresh()
{
    if (m_watcher->isRunning())
        return;
    setBusy(true);
    m_summary->setText(tr("正在检测…"));
    // 捕获列表为空：页面先销毁时结果被丢弃即可，不触碰悬空 this。
    m_watcher->setFuture(QtConcurrent::run([] {
        env::EnvDetector detector;
        DetectResult result;
        result.cards = detector.detectAll();
        result.host = detector.hostInfo();
        return result;
    }));
}

void EnvManagerPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_lastDetectMs == 0 || now - m_lastDetectMs > kStaleMs)
        refresh();
}

void EnvManagerPage::setBusy(bool busy)
{
    m_refresh->setEnabled(!busy);
    m_refresh->setText(busy ? tr("检测中…") : tr("重新检测"));
}

void EnvManagerPage::applyResult(const DetectResult &result)
{
    const QVector<envmgr::CardView> views = envmgr::buildViews(result.cards, false);
    m_summary->setText(envmgr::summaryText(result.cards));

    const int count = qMin(views.size(), m_cards.size());
    for (int i = 0; i < count; ++i) {
        const envmgr::CardView &view = views.at(i);
        CardUi &ui = m_cards[i];
        ui.state->setText(view.stateText);
        ui.state->setStyleSheet(QStringLiteral("color: %1; font-weight: bold;")
                                    .arg(envmgr::stateColor(view.state)));
        ui.detail->setText(view.detail);
        ui.detail->setVisible(!view.detail.isEmpty());
        ui.guidance->setText(view.guidance);
        ui.guidance->setVisible(!view.guidance.isEmpty());
    }

    QString host = envmgr::hostText(result.host);
    QStringList pools;
    for (const env::PoolSpace &pool : result.host.pools)
        pools << envmgr::poolText(pool);
    if (!pools.isEmpty())
        host += QStringLiteral(" · ") + pools.join(QStringLiteral("；"));
    m_host->setText(host);
}
