#include "envmanagerpage.h"

#include "ui/elidelabel.h"

#include "base/appconfig.h"
#include "base/uitokens.h"
#include "base/envmanagerlogic.h"
#include "base/helperclient.h"
#include "base/libvirtservice.h"
#include "base/mirrorlogic.h"
#include "base/mirrorprobe.h"
#include "base/packagekitservice.h"
#include "base/repairplan.h"
#include "base/setuporchestrator.h"

#include <DGuiApplicationHelper>

#include <QDateTime>
#include <QDebug>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QCheckBox>
#include <QColor>
#include <QLabel>
#include <QMessageBox>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QSizePolicy>
#include <QStringList>
#include <QStyle>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QtConcurrentRun>

#include <algorithm>
#include <iterator>

DGUI_USE_NAMESPACE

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

// 九块按语义分三组（与 kCardOrder / EnvDetector::detectAll() 的九项顺序严格一致）。
QString groupTitle(int group)
{
    switch (group) {
    case 0:  return EnvManagerPage::tr("硬件与内核");
    case 1:  return EnvManagerPage::tr("服务与权限");
    default: return EnvManagerPage::tr("资源与就绪");
    }
}

// 块高定尺：内容两层（名称 + 一句结论）在 960~1440 宽度下都不换行，
// 因此块高固定，三行九块的几何在任意文案下不变——不会出现"某块变高把整页顶下去"。
constexpr int kBlockHeight = 124;

// 状态 → 动态属性值（QSS 用 [state="..."] 选择器上色）。
QString stateKey(env::State state)
{
    switch (state) {
    case env::State::Green:  return QStringLiteral("ok");
    case env::State::Yellow: return QStringLiteral("warn");
    case env::State::Red:    return QStringLiteral("bad");
    }
    return QStringLiteral("bad");
}

// 版本脚注里的版本号只留人能读的部分：去 epoch、去"+really"别名、去 Debian 修订号。
// 例：1:8.2.0+ds-1deepin26 → 8.2.0；1:10.7.0+really9.10.0-1deepin21 → 9.10.0。
// 完整包名与 epoch 仍在 tooltip（versioninfo::installedDetail）里可查。
QString friendlyVersion(const QString &raw)
{
    QString version = raw.trimmed();
    const int colon = version.indexOf(QLatin1Char(':'));
    if (colon > 0 && colon <= 3)
        version = version.mid(colon + 1);
    if (version.contains(QStringLiteral("+really")))
        version = version.section(QStringLiteral("+really"), 1, 1);
    version = version.section(QLatin1Char('+'), 0, 0);
    version = version.section(QLatin1Char('-'), 0, 0);
    return version.isEmpty() ? raw.trimmed() : version;
}

// "QEMU 1:8.2.0+ds-1deepin26 · libvirt …（以 deepin 官方仓库为准）" → 可读版。
QString compactVersionLine(const QString &line)
{
    const QString suffix = QStringLiteral("（以 deepin 官方仓库为准）");
    const bool hasSuffix = line.endsWith(suffix);
    QString body = hasSuffix ? line.left(line.size() - suffix.size()) : line;

    QStringList parts;
    const QStringList pieces = body.split(QStringLiteral(" · "), Qt::SkipEmptyParts);
    for (const QString &piece : pieces) {
        const QString item = piece.trimmed();
        const int space = item.indexOf(QLatin1Char(' '));
        if (space <= 0) {
            parts << item;
            continue;
        }
        parts << item.left(space) + QLatin1Char(' ') + friendlyVersion(item.mid(space + 1));
    }
    QString out = parts.join(QStringLiteral(" · "));
    if (hasSuffix && !out.isEmpty())
        out += suffix;
    return out;
}

// 同一时刻只允许一个主按钮：用动态属性驱动 QSS，切换角色不必重设整张样式表。
void setPrimaryRole(QPushButton *button, bool primary)
{
    if (!button || button->property("primary").toBool() == primary)
        return;
    button->setProperty("primary", primary);
    if (button->style()) {
        button->style()->unpolish(button);
        button->style()->polish(button);
    }
}

// "#rrggbb" → "rgba(r, g, b, a)"。块描边 / 图标底 / 徽章描边都由语义色按透明度派生，
// 这样九块的三套状态不引入新的写死色值，亮暗两套自动成立。
QString rgbaTint(const QString &hex, double alpha)
{
    const QColor color(hex);
    if (!color.isValid())
        return hex;
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(alpha, 0, 'f', 2);
}

} // namespace

EnvManagerPage::EnvManagerPage(LibvirtService *libvirt, QWidget *parent)
    : QWidget(parent)
    , m_libvirt(libvirt)
    , m_watcher(new QFutureWatcher<DetectResult>(this))
    , m_aptWatcher(new QFutureWatcher<QVector<versioninfo::UpdateItem>>(this))
{
    updateLibvirtCards();
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);

    // ---- 结论条：先给"能不能用"，右侧常驻重新检测 ----
    auto *hero = new QFrame(this);
    hero->setObjectName(QStringLiteral("envHero"));
    hero->setFrameShape(QFrame::NoFrame);
    hero->setAttribute(Qt::WA_StyledBackground, true);
    hero->setFixedHeight(52);
    auto *heroRow = new QHBoxLayout(hero);
    heroRow->setContentsMargins(16, 0, 12, 0);
    heroRow->setSpacing(12);

    m_verdictIcon = new QLabel(hero);
    m_verdictIcon->setObjectName(QStringLiteral("envVerdictIcon"));
    m_verdictIcon->setFixedSize(26, 26);
    m_verdictIcon->setAlignment(Qt::AlignCenter);
    QFont glyphFont = font();
    glyphFont.setBold(true);
    glyphFont.setPointSizeF(glyphFont.pointSizeF() - 1.0);
    m_verdictIcon->setFont(glyphFont);

    m_summary = new QLabel(tr("正在检测…"), hero);
    m_summary->setObjectName(QStringLiteral("envVerdict"));
    QFont summaryFont = m_summary->font();
    summaryFont.setBold(true);
    summaryFont.setPointSizeF(summaryFont.pointSizeF() + 3);
    m_summary->setFont(summaryFont);
    m_summary->setWordWrap(false);

    // 宿主资源降级为结论条里的次要信息（原来是一整行、宽一点就折行）。
    QFont metaFont = summaryFont;
    metaFont.setBold(false);
    metaFont.setPointSizeF(summaryFont.pointSizeF() - 3.5);

    m_tally = new QLabel(hero);
    m_tally->setObjectName(QStringLiteral("envMeta"));
    m_tally->setFont(metaFont);

    m_host = new ElideLabel(hero);
    m_host->setObjectName(QStringLiteral("envMeta"));
    m_host->setFont(metaFont);
    m_host->setFullText(tr("宿主资源读取中…"));

    m_updated = new QLabel(hero);
    m_updated->setObjectName(QStringLiteral("envMeta"));
    m_updated->setFont(metaFont);

    m_refresh = new QPushButton(tr("重新检测"), hero);
    m_refresh->setObjectName(QStringLiteral("envGhost"));

    heroRow->addWidget(m_verdictIcon);
    heroRow->addWidget(m_summary);
    heroRow->addSpacing(6);
    heroRow->addWidget(m_tally);
    heroRow->addWidget(m_host, 1);
    heroRow->addWidget(m_updated);
    heroRow->addWidget(m_refresh);
    layout->addWidget(hero);

    // ---- 行动横幅：续装入口 / 重登指引（两种模式互斥，见 applyBanner）----
    m_banner = new QFrame(this);
    m_banner->setObjectName(QStringLiteral("envActionBanner"));
    m_banner->setFrameShape(QFrame::StyledPanel);
    auto *bannerLayout = new QHBoxLayout(m_banner);
    bannerLayout->setContentsMargins(10, 8, 10, 8);
    bannerLayout->setSpacing(10);
    m_bannerText = new QLabel(m_banner);
    m_bannerText->setObjectName(QStringLiteral("envBannerText"));
    m_bannerText->setWordWrap(true);
    m_resumeButton = new QPushButton(tr("继续安装"), m_banner);
    m_resumeButton->setObjectName(QStringLiteral("envBannerResume"));
    // 重启模式的两个行动入口：自证重检（打破"重启了还提示"的死循环）+ 组快照诊断。
    m_recheckReloginButton = new QPushButton(tr("我已重启，重新检测"), m_banner);
    m_recheckReloginButton->setObjectName(QStringLiteral("envBannerRecheck"));
    m_showSessionGroupsButton = new QPushButton(tr("查看当前会话组"), m_banner);
    m_showSessionGroupsButton->setObjectName(QStringLiteral("envBannerGroups"));
    m_recheckReloginButton->hide();
    m_showSessionGroupsButton->hide();
    bannerLayout->addWidget(m_bannerText, 1);
    bannerLayout->addWidget(m_resumeButton);
    bannerLayout->addWidget(m_recheckReloginButton);
    bannerLayout->addWidget(m_showSessionGroupsButton);
    m_banner->hide();
    layout->addWidget(m_banner);

    // ---- 九项检测：三组 × 三块，整块按状态染色 ----
    // 分组标签把九项收成"硬件 / 服务 / 资源"三段；块高定尺，保证任意文案下几何不变。
    QFont groupFont = font();
    groupFont.setBold(true);
    groupFont.setPointSizeF(groupFont.pointSizeF() - 1.5);
    groupFont.setLetterSpacing(QFont::AbsoluteSpacing, 1.0);

    for (int group = 0; group < 3; ++group) {
        auto *groupBox = new QWidget(this);
        auto *groupLayout = new QVBoxLayout(groupBox);
        groupLayout->setContentsMargins(0, 0, 0, 0);
        groupLayout->setSpacing(8);

        auto *labelRow = new QHBoxLayout;
        labelRow->setContentsMargins(2, 0, 2, 0);
        labelRow->setSpacing(9);

        auto *groupLabel = new QLabel(groupTitle(group), groupBox);
        groupLabel->setObjectName(QStringLiteral("envGroupLabel"));
        groupLabel->setFont(groupFont);

        auto *line = new QFrame(groupBox);
        line->setObjectName(QStringLiteral("envGroupLine"));
        line->setFrameShape(QFrame::NoFrame);
        line->setFixedHeight(1);

        auto *count = new QLabel(QStringLiteral("3 / 3"), groupBox);
        count->setObjectName(QStringLiteral("envGroupCount"));
        count->setFont(groupFont);
        m_groupCount << count;

        labelRow->addWidget(groupLabel);
        labelRow->addWidget(line, 1);
        labelRow->addWidget(count);
        groupLayout->addLayout(labelRow);

        auto *grid = new QGridLayout;
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setHorizontalSpacing(12);
        grid->setVerticalSpacing(12);
        for (int col = 0; col < 3; ++col) {
            const int index = group * 3 + col;

            auto *block = new QFrame(groupBox);
            block->setObjectName(QStringLiteral("envBlock"));
            block->setFrameShape(QFrame::NoFrame);
            block->setAttribute(Qt::WA_StyledBackground, true);
            block->setProperty("state", QStringLiteral("ok"));
            // 定尺：下限 124 保证读得下四层内容，上限 170 防止大窗口被拉成空盒子；
            // 文案一律单行省略，所以块高只随窗口变化、不随检测结果跳动。
            block->setMinimumHeight(kBlockHeight);
            block->setMaximumHeight(kBlockHeight + 46);
            block->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);

            auto *blockLayout = new QVBoxLayout(block);
            blockLayout->setContentsMargins(15, 13, 15, 13);
            blockLayout->setSpacing(0);

            CardUi ui;
            ui.frame = block;

            // 第一行：圆底状态图标 + 右对齐徽章（形状 + 颜色 + 文字三通道）。
            auto *topRow = new QHBoxLayout;
            topRow->setSpacing(8);
            ui.icon = new QLabel(block);
            ui.icon->setObjectName(QStringLiteral("envBlockIcon"));
            ui.icon->setProperty("state", QStringLiteral("ok"));
            ui.icon->setFixedSize(26, 26);
            ui.icon->setAlignment(Qt::AlignCenter);
            ui.icon->setFont(glyphFont);
            ui.icon->setText(QStringLiteral("✓"));

            ui.state = new QLabel(tr("检测中…"), block);
            ui.state->setObjectName(QStringLiteral("envBlockBadge"));
            ui.state->setProperty("state", QStringLiteral("ok"));
            QFont badgeFont = glyphFont;
            badgeFont.setPointSizeF(glyphFont.pointSizeF() - 0.5);
            ui.state->setFont(badgeFont);

            topRow->addWidget(ui.icon);
            topRow->addStretch(1);
            topRow->addWidget(ui.state);
            blockLayout->addLayout(topRow);

            ui.title = new QLabel(envmgr::cardTitle(kCardOrder[index]), block);
            ui.title->setObjectName(QStringLiteral("envBlockName"));
            QFont nameFont = ui.title->font();
            nameFont.setBold(true);
            nameFont.setPointSizeF(nameFont.pointSizeF() + 0.5);
            ui.title->setFont(nameFont);

            // 一句结论与处理指引都用单行省略：块高才不会随文案长短跳动。
            QFont detailFont = ui.title->font();
            detailFont.setBold(false);
            detailFont.setPointSizeF(nameFont.pointSizeF() - 1.5);

            ui.detail = new ElideLabel(block);
            ui.detail->setObjectName(QStringLiteral("envBlockDetail"));
            ui.detail->setFont(detailFont);

            ui.guidance = new ElideLabel(block);
            ui.guidance->setObjectName(QStringLiteral("envBlockGuide"));
            ui.guidance->setFont(detailFont);
            ui.guidance->hide();

            blockLayout->addSpacing(10);
            blockLayout->addWidget(ui.title);
            blockLayout->addSpacing(4);
            blockLayout->addWidget(ui.detail);
            blockLayout->addStretch(1);
            blockLayout->addWidget(ui.guidance);

            grid->addWidget(block, 0, col);
            m_cards << ui;
        }
        groupLayout->addLayout(grid);
        // 三组共享纵向富余空间：窗口高时块变高、不留大片空白，块高上限在块上收口。
        layout->addWidget(groupBox, 1);
    }

    // ---- 组件版本脚注：单行，完整包名与 epoch 走 tooltip ----
    auto *versionRow = new QWidget(this);
    auto *versionLayout = new QHBoxLayout(versionRow);
    versionLayout->setContentsMargins(2, 0, 2, 0);
    versionLayout->setSpacing(8);
    auto *versionTag = new QLabel(tr("组件版本"), versionRow);
    versionTag->setObjectName(QStringLiteral("envVersionTag"));
    versionTag->setFont(groupFont);
    m_versions = new ElideLabel(versionRow);
    m_versions->setObjectName(QStringLiteral("envVersions"));
    m_versions->setFont(metaFont);
    m_versions->setFullText(tr("组件版本读取中…"));
    versionLayout->addWidget(versionTag);
    versionLayout->addWidget(m_versions, 1);
    layout->addWidget(versionRow);

    // ---- 安装进度 / 阶段提示 ----
    auto *progressRow = new QHBoxLayout;
    m_stage = new QLabel(this);
    m_stage->setWordWrap(true);
    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    m_progress->setFixedWidth(220);
    m_cancel = new QPushButton(tr("取消"), this);
    progressRow->addWidget(m_stage, 1);
    progressRow->addWidget(m_progress);
    progressRow->addWidget(m_cancel);
    m_stage->hide();
    m_progress->hide();
    m_cancel->hide();
    layout->addLayout(progressRow);

    // ---- 入口：按主要 / 次要 / 危险三级分组，降低误触卸载的风险 ----
    auto *actions = new QHBoxLayout;
    m_install = new QPushButton(tr("一键安装"), this);
    m_repair = new QPushButton(tr("一键修复"), this);
    m_repairPackages = new QPushButton(tr("修复包系统状态"), this);
    m_uninstall = new QPushButton(tr("卸载环境"), this);
    m_upgradeCheck = new QPushButton(tr("检查升级"), this);
    m_mirror = new QPushButton(tr("镜像源"), this);
    for (QPushButton *button : {m_install, m_repair, m_repairPackages, m_uninstall})
        button->setEnabled(false);
    m_repairPackages->hide();

    // 主要/次要/危险三级分组：用 objectName 标记分组供 UI 断言；危险操作用
    // 危险色文字+描边。主要与次要保持 DTK 默认按钮外观（禁用态会自动灰化、
    // 主题切换自动跟随），避免写死背景色导致禁用态误显示为可点。
    m_install->setObjectName(QStringLiteral("actionPrimary"));
    m_repair->setObjectName(QStringLiteral("actionPrimary"));
    m_upgradeCheck->setObjectName(QStringLiteral("actionSecondary"));
    m_mirror->setObjectName(QStringLiteral("actionSecondary"));
    m_repairPackages->setObjectName(QStringLiteral("actionSecondary"));
    m_uninstall->setObjectName(QStringLiteral("actionDanger"));
    applyDangerStyle();
    applyPageStyle();
    if (auto *helper = DGuiApplicationHelper::instance()) {
        connect(helper, &DGuiApplicationHelper::themeTypeChanged,
                this, &EnvManagerPage::applyDangerStyle);
        // 页面级语义色（整块染色 / 徽章 / 结论条）同样随亮暗主题重建。
        connect(helper, &DGuiApplicationHelper::themeTypeChanged,
                this, &EnvManagerPage::applyPageStyle);
    }

    m_install->setToolTip(tr("安装 KVM 组件并完成后续配置（最多两次授权）。"));
    m_repair->setToolTip(tr("检测缺失项并自动补齐；不会自动重启系统。"));
    m_repairPackages->setToolTip(tr("调用 PackageKit 修复 dpkg 半配置状态（V1 实测通过）。"));
    m_uninstall->setToolTip(tr("卸载 KVM 组件与服务；可选择保留或彻底删除 default 池内磁盘。"));
    m_upgradeCheck->setToolTip(tr("检查 6 个 KVM 组件包的仓库候选版本（只读），"
                                  "可选择仅升级这些组件；不做全系统升级、不自动升级。"));
    m_mirror->setToolTip(tr("探测四个软件源镜像的可用性与延迟，可一键切换（需要授权）。"));

    // 主要组
    actions->addWidget(m_install);
    actions->addWidget(m_repair);
    actions->addSpacing(12);
    // 次要组
    actions->addWidget(m_upgradeCheck);
    actions->addWidget(m_mirror);
    actions->addWidget(m_repairPackages);
    actions->addStretch(1);
    // 危险组（最右，1px 竖线 + 间距把不可逆操作与高频操作隔开）
    auto *dangerDivider = new QFrame(this);
    dangerDivider->setObjectName(QStringLiteral("envDivider"));
    dangerDivider->setFrameShape(QFrame::NoFrame);
    dangerDivider->setFixedSize(1, 20);
    actions->addWidget(dangerDivider);
    actions->addSpacing(16);
    actions->addWidget(m_uninstall);
    layout->addLayout(actions);

    connect(m_refresh, &QPushButton::clicked, this, &EnvManagerPage::refresh);
    connect(m_upgradeCheck, &QPushButton::clicked, this, &EnvManagerPage::checkUpgrades);
    connect(m_mirror, &QPushButton::clicked, this, &EnvManagerPage::showMirrorDialog);
    connect(m_repairPackages, &QPushButton::clicked, this, [this] {
        if (!m_orchestrator)
            return;
        const auto answer = QMessageBox::question(
            this, tr("修复包系统状态"),
            tr("将调用 PackageKit 修复 dpkg 半配置状态。是否继续？"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        if (answer == QMessageBox::Yes)
            m_orchestrator->beginRepairPackages();
    });
    connect(m_install, &QPushButton::clicked, this, [this] {
        if (!m_orchestrator)
            return;
        const auto answer = QMessageBox::question(
            this, tr("一键安装"),
            setup::installPromptText(env::EnvDetector::installSet()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        if (answer == QMessageBox::Yes)
            m_orchestrator->beginInstall();
    });
    connect(m_cancel, &QPushButton::clicked, this, [this] {
        if (m_orchestrator)
            m_orchestrator->cancel();
    });
    connect(m_resumeButton, &QPushButton::clicked, this, [this] {
        if (!m_orchestrator)
            return;
        m_resumePending = true;
        m_banner->hide();
        m_orchestrator->resume();
    });
    // 重启模式的"重新检测"：重新跑一次 detectAll + resumeDecide。
    // 用户组真正生效依赖系统重启（注销重登在部分环境不刷新进程组快照），
    // 这个按钮给已重启的用户一个自证入口；若仍未生效，诊断按钮可看快照。
    connect(m_recheckReloginButton, &QPushButton::clicked, this, [this] {
        if (!m_orchestrator)
            return;
        m_resumePending = true;
        applyBanner(BannerMode::None);
        refresh();                       // 重读九卡（含用户组卡）
        m_orchestrator->resume();        // 重走状态机判定
    });
    connect(m_showSessionGroupsButton, &QPushButton::clicked, this, [this] {
        const env::SessionGroupInfo info = env::EnvDetector::inspectSessionGroups();
        QMessageBox::information(this, tr("当前会话的用户组"),
                                 env::EnvDetector::describeSessionGroups(info));
    });
    connect(m_uninstall, &QPushButton::clicked, this, [this] {
        if (!m_orchestrator)
            return;
        m_stage->setVisible(true);
        m_progress->hide();
        m_cancel->hide();
        updateStageText(tr("正在检查可卸载项…"));
        m_orchestrator->requestUninstallPrecheck();
    });
    connect(m_repair, &QPushButton::clicked, this, [this] {
        if (!m_orchestrator)
            return;
        QVector<env::CardResult> cards = m_localCards + m_libvirtCards;
        const QVector<repair::RepairStep> plan =
            repair::orderPlan(repair::buildPlan(cards));
        if (plan.isEmpty()) {
            QMessageBox::information(this, tr("一键修复"),
                                     tr("当前未检测到需要修复的问题。"));
            return;
        }

        QStringList automatic;
        QStringList manual;
        for (const repair::RepairStep &step : plan) {
            const QString line = QStringLiteral("· %1").arg(repair::actionTitle(step.action));
            if (step.automatable)
                automatic << line;
            else
                manual << line;
        }
        QString prompt;
        if (!automatic.isEmpty()) {
            prompt += tr("将自动执行：\n%1\n").arg(automatic.join(QLatin1Char('\n')));
        }
        if (!manual.isEmpty()) {
            prompt += tr("\n需手动处理（仅提示）：\n%1\n").arg(manual.join(QLatin1Char('\n')));
        }
        prompt += tr("\n修复过程不会自动重启系统。是否继续？");

        if (QMessageBox::question(this, tr("一键修复"), prompt,
                                  QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::Yes) == QMessageBox::Yes) {
            m_orchestrator->beginRepair();
        }
    });
    connect(m_watcher, &QFutureWatcher<DetectResult>::finished, this, [this] {
        const DetectResult result = m_watcher->result();
        m_localCards = result.cards;
        m_hostLocal = result.host;
        m_installed = result.installed;
        m_haveLocal = true;
        // 脚注只放一行；带 epoch 的完整包名进 tooltip，避免"1:8.2.0+ds-1deepin26"糊满一行。
        m_versions->setFullText(result.installed.isEmpty()
                                    ? tr("未检测到已安装的 KVM 组件")
                                    : compactVersionLine(
                                          versioninfo::versionLine(result.installed)),
                                versioninfo::installedDetail(result.installed));
        applyMerged();
        setBusy(false);
        m_lastDetectMs = QDateTime::currentMSecsSinceEpoch();
        m_updated->setText(tr("检测于 %1")
                               .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"))));
    });
    connect(m_aptWatcher, &QFutureWatcher<QVector<versioninfo::UpdateItem>>::finished, this, [this] {
        m_aptRunning = false;
        m_updates = m_aptWatcher->result();
        resetUpgradeUi();
        if (m_updates.isEmpty()) {
            const auto outcome = versioninfo::repositoryUsable()
                                     ? versioninfo::CheckOutcome::NoUpdates
                                     : versioninfo::CheckOutcome::NoRepository;
            QMessageBox::information(this, tr("检查升级"), versioninfo::checkMessage(outcome));
            return;
        }
        showUpgradeDialog();
    });

    if (m_libvirt) {
        connect(m_libvirt, &LibvirtService::snapshotReady, this,
                [this](const libvirtdata::Snapshot &snapshot) {
            m_snapshot = snapshot;
            m_haveSnapshot = true;
            m_connected = true;
            updateLibvirtCards();
            if (m_haveLocal && !m_watcher->isRunning())
                applyMerged();
        });
        connect(m_libvirt, &LibvirtService::connectionChanged, this,
                [this](bool connected, const QString &message) {
            m_connected = connected;
            m_connMessage = message;
            if (!connected)
                m_haveSnapshot = false;
            updateLibvirtCards();
            if (m_haveLocal && !m_watcher->isRunning())
                applyMerged();
        });
    }
}

EnvManagerPage::~EnvManagerPage() = default;

void EnvManagerPage::refresh()
{
    if (m_watcher->isRunning())
        return;
    setBusy(true);
    m_summary->setText(tr("正在检测…"));
    // libvirt 三项不能在线程池里探测（默认事件实现在非主线程会卡死），
    // 这里只让服务在工作线程刷新只读快照，三卡由 snapshotReady/connectionChanged 更新。
    if (m_libvirt)
        m_libvirt->refresh();
    // 捕获列表为空：页面先销毁时结果被丢弃即可，不触碰悬空 this。
    m_watcher->setFuture(QtConcurrent::run([] {
        env::EnvDetector detector;
        DetectResult result;
        result.cards = detector.detectLocal();
        result.host = detector.hostInfoLocal();
        result.installed = versioninfo::readInstalled();
        return result;
    }));
}

void EnvManagerPage::setOrchestrator(SetupOrchestrator *orchestrator)
{
    m_orchestrator = orchestrator;
    if (!orchestrator)
        return;

    m_install->setEnabled(true);
    m_repair->setEnabled(true);
    m_repairPackages->setEnabled(true);
    m_uninstall->setEnabled(true);

    connect(orchestrator, &SetupOrchestrator::stageChanged, this,
            [this](setup::Stage stage, const QString &text) {
        if (stage == setup::Stage::S0_NotInstalled) {
            m_stage->hide();
            m_progress->hide();
            m_cancel->hide();
            m_install->setEnabled(true);
            return;
        }
        m_stage->setVisible(true);
        updateStageText(text);
        const bool working = setup::stageActive(stage);
        m_progress->setVisible(working);
        if (working) {
            // 安装阶段是确定性进度（0~100），进阶段即归零，避免沿用上一轮残留值
            // 造成"进度条没反应"的错觉；其余活动阶段用 0~0 忙碌摆动条。
            if (stage == setup::Stage::S1_Installing) {
                m_progress->setRange(0, 100);
                m_progress->setValue(0);
            } else {
                m_progress->setRange(0, 0);
            }
        }
        m_cancel->setVisible(stage == setup::Stage::S1_Installing);
        m_install->setEnabled(!working
                              && stage != setup::Stage::S2r_PendingReboot
                              && stage != setup::Stage::S4_PendingRelogin);
    });
    connect(orchestrator, &SetupOrchestrator::progressChanged, this,
            [this](int percentage, const QString &packageName) {
        m_progress->setVisible(true);
        if (percentage < 0) {
            // 无百分比阶段（准备/解析依赖/加组/预取）用忙碌摆动条 + 明确阶段文字，
            // 避免用户把静止的进度条误判为"卡住"。packageName 此时承载阶段说明。
            m_progress->setRange(0, 0);
            if (!packageName.isEmpty())
                updateStageText(packageName);
        } else {
            m_progress->setRange(0, 100);
            m_progress->setValue(percentage);
            const QString suffix = packageName.isEmpty()
                ? QString()
                : QStringLiteral("（%1）").arg(packageName);
            updateStageText(tr("正在安装 KVM 组件…%1").arg(suffix));
        }
    });
    connect(orchestrator, &SetupOrchestrator::rebootRequired, this, [this] {
        m_stage->setVisible(true);
        m_progress->hide();
        m_cancel->hide();
        m_install->setEnabled(false);
        updateStageText(tr("需要重启后继续：请手动重启系统，重启后重新打开本应用即可继续"
                           "（本应用不会自动重启）。"));
    });
    connect(orchestrator, &SetupOrchestrator::reloginRequired, this, [this] {
        m_stage->setVisible(true);
        m_progress->hide();
        m_cancel->hide();
        m_install->setEnabled(false);
        updateStageText(tr("权限已写入，请重启系统使权限生效。"));
        // 醒目行动横幅：三步指引 + 自证重检 + 会话组诊断，取代原来的一行小字。
        // 实测注销重登在部分环境不刷新进程组快照，故以重启系统为可靠首选路径。
        applyBanner(BannerMode::Relogin,
                    tr("权限已写入，但当前会话尚未生效。请依次操作：\n"
                       "1) 保存当前工作，重启系统（已验证有效）；\n"
                       "2) 重启后重新打开本应用；\n"
                       "3) 点右侧「我已重启，重新检测」继续。"));
    });
    connect(orchestrator, &SetupOrchestrator::errorOccurred, this,
            [this](const QString &message) {
        m_stage->setVisible(true);
        m_progress->hide();
        m_cancel->hide();
        m_install->setEnabled(true);
        updateStageText(tr("安装失败：%1").arg(message), true);
    });
    connect(orchestrator, &SetupOrchestrator::completed, this, [this] {
        m_progress->hide();
        m_cancel->hide();
        m_install->setEnabled(false);
        updateStageText(tr("环境已就绪"));
        refresh();
    });
    connect(orchestrator, &SetupOrchestrator::setupNotice, this,
            [this](const QString &text) {
                if (!text.isEmpty())
                    updateStageText(tr("环境已就绪。%1").arg(text));
            });

    connect(orchestrator, &SetupOrchestrator::repairStarted, this, [this](int total) {
        m_stage->setVisible(true);
        m_progress->setVisible(total > 0);
        m_progress->setRange(0, qMax(1, total));
        m_progress->setValue(0);
        m_cancel->hide();
        m_install->setEnabled(false);
        m_repair->setEnabled(false);
        m_repairPackages->setEnabled(false);
        updateStageText(tr("正在修复环境…"));
    });
    connect(orchestrator, &SetupOrchestrator::repairProgress, this,
            [this](int index, int total, const QString &text) {
        m_progress->setVisible(true);
        m_progress->setRange(0, qMax(1, total));
        m_progress->setValue(qMax(0, index - 1));
        updateStageText(tr("正在修复（%1/%2）：%3")
                            .arg(index)
                            .arg(total)
                            .arg(text));
    });
    connect(orchestrator, &SetupOrchestrator::repairFinished, this,
            [this](bool ok, const QString &summary, const QStringList &notes) {
        m_progress->hide();
        m_install->setEnabled(true);
        m_repair->setEnabled(true);
        m_repairPackages->setEnabled(true);
        QString text = summary;
        if (!notes.isEmpty())
            text += QStringLiteral("\n\n") + notes.join(QLatin1Char('\n'));
        if (ok) {
            updateStageText(notes.isEmpty() ? tr("修复完成")
                                            : tr("修复完成，仍有需手动处理的项"));
            QMessageBox::information(this, tr("一键修复"), text);
        } else {
            updateStageText(tr("修复失败：%1").arg(summary), true);
            QMessageBox::warning(this, tr("一键修复"), text);
        }
        refresh();
    });

    // ---- 一键卸载（⑦d）----
    connect(orchestrator, &SetupOrchestrator::uninstallPrecheckReady, this,
            [this](const repair::UninstallPrecheck &pre) {
        if (!pre.libvirtAvailable) {
            updateStageText(QString());
            QMessageBox::warning(this, tr("卸载环境"),
                                 tr("libvirt 连接不可用，无法预检虚拟机与存储池。\n"
                                    "请确认环境状态后重试。"));
            return;
        }
        if (!pre.runningDomains.isEmpty()) {
            updateStageText(QString());
            QMessageBox::warning(this, tr("卸载环境"),
                                 tr("以下虚拟机正在运行，请先关机后再卸载：\n%1")
                                     .arg(pre.runningDomains.join(QLatin1Char('\n'))));
            return;
        }

        QDialog dialog(this);
        dialog.setWindowTitle(tr("卸载环境"));
        auto *layout = new QVBoxLayout(&dialog);
        auto *head = new QLabel(tr("将卸载 KVM 组件并停止 libvirtd。"), &dialog);
        head->setWordWrap(true);
        layout->addWidget(head);
        auto *explain = new QLabel(pre.decision.explain, &dialog);
        explain->setWordWrap(true);
        layout->addWidget(explain);

        auto *deleteData = new QCheckBox(
            tr("彻底删除 default 池内全部卷（%1 个，共 %2 GiB；池目录保留）")
                .arg(pre.volumeCount)
                .arg(pre.volumeGiB),
            &dialog);
        auto *purge = new QCheckBox(tr("同时清除 libvirt 配置（/etc/libvirt）"), &dialog);
        // 有消费者时保留组件与服务，删除数据与清配置都不应发生。
        const bool full = pre.decision.removePackages;
        deleteData->setEnabled(full);
        purge->setEnabled(full);
        layout->addWidget(deleteData);
        layout->addWidget(purge);

        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                             &dialog);
        buttons->button(QDialogButtonBox::Ok)->setText(tr("卸载"));
        buttons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        layout->addWidget(buttons);
        if (dialog.exec() != QDialog::Accepted)
            return;

        repair::UninstallOptions options;
        options.deleteData = deleteData->isChecked();
        options.purgeConfig = purge->isChecked();
        if (options.deleteData) {
            const auto answer = QMessageBox::warning(
                this, tr("彻底删除确认"),
                tr("将删除 default 池内 %1 个卷（共 %2 GiB），其中可能包含虚拟机磁盘。\n"
                   "该操作不可恢复；池目录与其它存储池不受影响。是否继续？")
                    .arg(pre.volumeCount)
                    .arg(pre.volumeGiB),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
            if (answer != QMessageBox::Yes)
                return;
        }
        m_orchestrator->beginUninstall(options);
    });
    connect(orchestrator, &SetupOrchestrator::uninstallStarted, this, [this](int total) {
        m_stage->setVisible(true);
        m_progress->setVisible(total > 0);
        m_progress->setRange(0, qMax(1, total));
        m_progress->setValue(0);
        m_cancel->hide();
        m_install->setEnabled(false);
        m_repair->setEnabled(false);
        m_uninstall->setEnabled(false);
        updateStageText(tr("正在卸载环境…"));
    });
    connect(orchestrator, &SetupOrchestrator::uninstallProgress, this,
            [this](int index, int total, const QString &text) {
        m_progress->setVisible(true);
        m_progress->setRange(0, qMax(1, total));
        m_progress->setValue(qMax(0, index - 1));
        updateStageText(tr("正在卸载（%1/%2）：%3")
                            .arg(index)
                            .arg(total)
                            .arg(text));
    });
    connect(orchestrator, &SetupOrchestrator::uninstallFinished, this,
            [this](bool ok, const QString &summary, const QStringList &notes) {
        m_progress->hide();
        m_install->setEnabled(true);
        m_repair->setEnabled(true);
        m_uninstall->setEnabled(true);
        QString text = summary;
        if (!notes.isEmpty())
            text += QStringLiteral("\n\n") + notes.join(QLatin1Char('\n'));
        if (ok) {
            updateStageText(tr("环境已卸载"));
            QMessageBox::information(this, tr("卸载环境"), text);
        } else {
            updateStageText(tr("卸载失败：%1").arg(summary), true);
            QMessageBox::warning(this, tr("卸载环境"), text);
        }
        refresh();
    });

    connect(orchestrator, &SetupOrchestrator::stateChanged,
            this, &EnvManagerPage::updateResumeBanner);
    connect(orchestrator, &SetupOrchestrator::stageChanged,
            this, &EnvManagerPage::updateResumeBanner);
    connect(orchestrator, &SetupOrchestrator::progressChanged,
            this, &EnvManagerPage::updateResumeBanner);
    connect(orchestrator, &SetupOrchestrator::errorOccurred, this,
            [this](const QString &) {
                m_resumePending = false;
                // 失败是终态：撤下重登横幅，让续装/普通逻辑重新判定。
                if (m_bannerMode == BannerMode::Relogin)
                    m_bannerMode = BannerMode::None;
                updateResumeBanner();
            });
    connect(orchestrator, &SetupOrchestrator::completed, this, [this] {
        m_resumePending = false;
        if (m_bannerMode == BannerMode::Relogin)
            m_bannerMode = BannerMode::None;
        updateResumeBanner();
    });

    if (!m_appConfig || m_appConfig->autoResumeSetup()) {
        m_resumePending = true;
        orchestrator->resume();
    }
    updateResumeBanner();
}

void EnvManagerPage::setPackageKit(PackageKitService *packageKit)
{
    m_packageKit = packageKit;
    if (!packageKit)
        return;

    // 收集 GetUpdates 的候选包；白名单过滤在 buildUpdates 内完成。
    connect(packageKit, &PackageKitService::package, this,
            [this](const QString &id, uint) {
        if (m_upgradePhase == UpgradePhase::Checking && !m_checkViaApt)
            m_updateIds << id;
    });
    connect(packageKit, &PackageKitService::details, this,
            [this](const QString &id, uint size) {
        if (m_upgradePhase != UpgradePhase::Checking || m_checkViaApt)
            return;
        const QString name = PackageKitService::packageNameFromId(id);
        if (!name.isEmpty())
            m_updateSizes.insert(name, size);
    });
    connect(packageKit, &PackageKitService::progressChanged, this,
            [this](const PackageKitService::Progress &progress) {
        if (m_upgradePhase != UpgradePhase::Upgrading || m_upgradeViaHelper)
            return;
        m_stage->setVisible(true);
        m_progress->setVisible(true);
        if (progress.percentage < 0) {
            m_progress->setRange(0, 0);
        } else {
            m_progress->setRange(0, 100);
            m_progress->setValue(progress.percentage);
        }
        const QString suffix = progress.packageName.isEmpty()
                                   ? QString()
                                   : QStringLiteral("（%1）").arg(progress.packageName);
        updateStageText(tr("正在升级 KVM 组件…%1").arg(suffix));
    });
    connect(packageKit, &PackageKitService::finished, this,
            [this](PackageKitService::Exit exit, const QString &detail) {
        if (m_upgradePhase == UpgradePhase::Checking) {
            if (m_checkViaApt || m_aptRunning)
                return;
            if (exit == PackageKitService::Exit::Success
                || exit == PackageKitService::Exit::NeedRestart) {
                m_updates = versioninfo::buildUpdates(m_updateIds, m_installed,
                                                      PackageKitService::whitelist(),
                                                      m_updateSizes);
                if (m_updates.isEmpty()) {
                    const auto outcome = versioninfo::repositoryUsable()
                                             ? versioninfo::CheckOutcome::NoUpdates
                                             : versioninfo::CheckOutcome::NoRepository;
                    finishCheckWithMessage(versioninfo::checkMessage(outcome));
                } else {
                    showUpgradeDialog();
                }
            } else {
                // 事务失败不能当成「已是最新」：转 apt 只读模拟再判定。
                m_checkViaApt = true;
                runAptCheck();
            }
            return;
        }
        if (m_upgradePhase != UpgradePhase::Upgrading || m_upgradeViaHelper)
            return;
        if (exit == PackageKitService::Exit::Success)
            finishUpgrade(true, QString());
        else if (exit == PackageKitService::Exit::NeedRestart)
            finishUpgrade(true, tr("建议重启系统以加载新版本组件。"));
        else if (exit == PackageKitService::Exit::Cancelled)
            finishUpgradeCancelled();
        else if (PackageKitService::isAuthorizationDenied(detail))
            finishUpgradeCancelled();
        else
            finishUpgrade(false, detail.isEmpty() ? tr("升级失败。") : detail);
    });
    connect(packageKit, &PackageKitService::errorOccurred, this,
            [this](uint code, const QString &message) {
        if (m_upgradePhase == UpgradePhase::Checking) {
            // code==0 = D-Bus/事务层失败（服务不可用）；单包提示不中断检查。
            if (code == 0 && !m_checkViaApt && !m_aptRunning) {
                m_checkViaApt = true;
                runAptCheck();
            }
            return;
        }
        if (m_upgradePhase == UpgradePhase::Upgrading && !m_upgradeViaHelper) {
            // M1-⑬：授权被取消/拒绝（如关闭 polkit 密码框）不是失败，也不再回退 apt 二次授权。
            if (PackageKitService::isAuthorizationDenied(message)) {
                finishUpgradeCancelled();
                return;
            }
            if (code == 0 && fallbackAptUpgrade(message))
                return;
            finishUpgrade(false, message);
        }
    });
}

void EnvManagerPage::setHelper(HelperClient *helper)
{
    m_helper = helper;
    if (!helper)
        return;
    connect(helper, &HelperClient::finished, this,
            [this](HelperClient::Result result, const QString &output, const QString &error) {
        // M1-⑯：预取结束——失败只告警，照旧发起升级事务。
        if (m_upgradePrefetching) {
            m_upgradePrefetching = false;
            if (result != HelperClient::Result::Success)
                qWarning("apt prefetch skipped/failed during upgrade: %s",
                         qPrintable(error.trimmed()));
            beginUpgradeTransaction();
            return;
        }
        if (!m_upgradeViaHelper)
            return;
        m_upgradeViaHelper = false;
        if (result == HelperClient::Result::Success)
            finishUpgrade(true, output.trimmed());
        else if (result == HelperClient::Result::Cancelled)
            finishUpgradeCancelled();
        else
            finishUpgrade(false, error.trimmed().isEmpty() ? tr("apt 升级失败。")
                                                           : error.trimmed());
    });
}

void EnvManagerPage::checkUpgrades()
{
    if (m_upgradePhase != UpgradePhase::Idle)
        return;
    m_upgradePhase = UpgradePhase::Checking;
    m_checkViaApt = false;
    m_aptRunning = false;
    m_updateIds.clear();
    m_updateSizes.clear();
    m_updates.clear();
    m_upgradeCheck->setEnabled(false);
    m_upgradeCheck->setText(tr("检查中…"));

    if (m_packageKit && !m_packageKit->isBusy()) {
        if (m_packageKit->beginTransaction(PackageKitService::Method::GetUpdates))
            return;
    }
    // PackageKit 缺失/忙/启动失败：走 apt 只读模拟。
    m_checkViaApt = true;
    runAptCheck();
}

void EnvManagerPage::runAptCheck()
{
    if (m_aptRunning)
        return;
    m_aptRunning = true;
    m_upgradeCheck->setEnabled(false);
    m_upgradeCheck->setText(tr("检查中…"));
    // apt-get -s 只读模拟，不授权、不改系统、不占 dpkg 写锁。
    m_aptWatcher->setFuture(QtConcurrent::run([] {
        return versioninfo::simulateAptUpgrade();
    }));
}

void EnvManagerPage::showUpgradeDialog()
{
    if (m_updates.isEmpty()) {
        resetUpgradeUi();
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("检查升级"));
    auto *layout = new QVBoxLayout(&dialog);

    auto *head = new QLabel(tr("发现 %1 个 KVM 组件可升级（仅升级以下组件，不做全系统升级）：")
                                .arg(m_updates.size()),
                            &dialog);
    head->setWordWrap(true);
    layout->addWidget(head);

    auto *list = new QLabel(versioninfo::updatesText(m_updates), &dialog);
    list->setTextInteractionFlags(Qt::TextSelectableByMouse);
    list->setWordWrap(true);
    QFont mono = list->font();
    mono.setFamily(QStringLiteral("monospace"));
    list->setFont(mono);
    layout->addWidget(list);

    auto *note = new QLabel(tr("升级期间 libvirt 可能重启，正在运行的虚拟机会短暂受影响。"
                               "本应用不自动创建快照；如需回滚请先自行确认可恢复。"),
                            &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("升级组件"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);

    if (dialog.exec() == QDialog::Accepted)
        startUpgrade();
    else
        resetUpgradeUi();
}

void EnvManagerPage::startUpgrade()
{
    m_upgradePhase = UpgradePhase::Upgrading;
    m_upgradeViaHelper = false;
    m_upgradeCheck->setEnabled(false);
    m_stage->setVisible(true);
    m_progress->setVisible(true);
    m_progress->setRange(0, 0);
    m_cancel->hide();
    updateStageText(tr("正在升级 KVM 组件…"));

    // M1-⑯：先 best-effort 预取待升级 deb（helper apt-prefetch），完成后再发起 PackageKit 事务。
    QStringList names;
    for (const QString &id : m_updateIds) {
        const QString name = PackageKitService::packageNameFromId(id);
        if (!name.isEmpty() && !names.contains(name))
            names << name;
    }
    if (AppConfig::downloadAccelerateEnabled() && !names.isEmpty()
        && names != m_prefetchedUpgradePackages
        && m_helper && !m_helper->isRunning()) {
        m_prefetchedUpgradePackages = names;
        m_upgradePrefetching = true;
        updateStageText(tr("正在预取安装包…"));
        if (m_helper->aptPrefetch(names))
            return;   // 结果由 HelperClient::finished 续跑
        m_upgradePrefetching = false;
    }
    beginUpgradeTransaction();
}

void EnvManagerPage::beginUpgradeTransaction()
{
    if (m_upgradePhase != UpgradePhase::Upgrading)
        return;
    if (m_packageKit && !m_updateIds.isEmpty()) {
        if (m_packageKit->isBusy()) {
            finishUpgrade(false, tr("系统正在安装更新，稍后重试。"));
            return;
        }
        if (m_packageKit->beginTransaction(PackageKitService::Method::UpdatePackages,
                                           m_updateIds))
            return;
    }
    if (!fallbackAptUpgrade(QString()))
        finishUpgrade(false, tr("PackageKit 与 apt 兜底均不可用，无法升级。"));
}

bool EnvManagerPage::fallbackAptUpgrade(const QString &reason)
{
    if (!m_helper || m_helper->isRunning())
        return false;
    m_upgradeViaHelper = true;
    m_progress->setVisible(true);
    m_progress->setRange(0, 0);
    updateStageText(reason.isEmpty()
                        ? tr("正在通过 apt 升级 KVM 组件（需要授权）…")
                        : tr("%1，改用 apt 升级 KVM 组件（需要授权）…").arg(reason));
    if (!m_helper->aptUpgrade()) {
        m_upgradeViaHelper = false;
        return false;
    }
    return true;
}

void EnvManagerPage::finishCheckWithMessage(const QString &text)
{
    resetUpgradeUi();
    QMessageBox::information(this, tr("检查升级"), text);
}

void EnvManagerPage::finishUpgrade(bool ok, const QString &detail)
{
    if (m_upgradePhase != UpgradePhase::Upgrading)
        return;
    resetUpgradeUi();
    m_progress->hide();
    if (ok) {
        updateStageText(detail.isEmpty() ? tr("KVM 组件已升级")
                                         : tr("KVM 组件已升级。%1").arg(detail));
        QMessageBox::information(this, tr("升级 KVM 组件"),
                                 tr("KVM 组件升级完成。建议重启正在运行的虚拟机以使用新版本。"));
        refresh();
        return;
    }
    updateStageText(tr("升级失败：%1").arg(detail), true);
    QMessageBox::warning(this, tr("升级 KVM 组件"), detail);
}

void EnvManagerPage::finishUpgradeCancelled()
{
    // M1-⑬：取消/未授权是中性终态——不弹错误框、不写红色失败文案，也不提示升级成功。
    if (m_upgradePhase != UpgradePhase::Upgrading)
        return;
    resetUpgradeUi();
    m_progress->hide();
    updateStageText(tr("升级已取消。"), false);
}

void EnvManagerPage::resetUpgradeUi()
{
    m_upgradePhase = UpgradePhase::Idle;
    m_checkViaApt = false;
    m_upgradeViaHelper = false;
    m_upgradePrefetching = false;
    m_upgradeCheck->setEnabled(true);
    m_upgradeCheck->setText(tr("检查升级"));
}

void EnvManagerPage::updateStageText(const QString &text, bool error)
{
    m_stage->setText(text);
    m_stage->setStyleSheet(error ? uitokens::errorTextStyle() : QString());
}

void EnvManagerPage::applyDangerStyle()
{
    if (!m_uninstall)
        return;
    const auto helper = DGuiApplicationHelper::instance();
    const bool dark = helper && helper->themeType() == DGuiApplicationHelper::DarkType;
    const uitokens::Theme theme = dark ? uitokens::Theme::Dark : uitokens::Theme::Light;
    const QString danger = uitokens::roleColor(theme, uitokens::Role::Danger);
    m_uninstall->setStyleSheet(QStringLiteral(
                                   "QPushButton#actionDanger { color: %1; "
                                   "border: 1px solid %1; border-radius: 6px; padding: 4px 10px; }")
                                   .arg(danger));
}

void EnvManagerPage::applyPageStyle()
{
    // 九块整块染色：底色取语义浅底（SuccessBg/WarningBg/DangerBg），描边与图标底
    // 由语义色按低透明度派生，不引入新的写死色值，亮暗两套自动成立。
    const auto helper = DGuiApplicationHelper::instance();
    const bool dark = helper && helper->themeType() == DGuiApplicationHelper::DarkType;
    const uitokens::Theme theme = dark ? uitokens::Theme::Dark : uitokens::Theme::Light;
    const auto role = [theme](uitokens::Role r) { return uitokens::roleColor(theme, r); };

    const QString success = role(uitokens::Role::Success);
    const QString warning = role(uitokens::Role::Warning);
    const QString danger = role(uitokens::Role::Danger);

    QString qss = QStringLiteral(
        // ---- 结论条 ----
        "QFrame#envHero { background:${SURFACE}; border: 1px solid palette(mid);"
        " border-radius: 12px; }"
        "QLabel#envVerdict { color:${TEXT1}; }"
        "QLabel#envMeta { color:${TEXT3}; }"
        "QPushButton#envGhost { border: none; background: transparent; color:${TEXT2};"
        " padding: 4px 10px; border-radius: 6px; }"
        "QPushButton#envGhost:hover { background:${SURFACE3}; color:${TEXT1}; }"
        "QPushButton#envGhost:disabled { color:${TEXT4}; }"
        // 主操作：整条底栏只有一个是填充主色，用动态属性 primary 驱动。
        "QPushButton#actionPrimary[primary=\"true\"],"
        " QPushButton#actionSecondary[primary=\"true\"] {"
        " background:${BRAND}; border: 1px solid ${BRAND}; color:${PRIMARY_TEXT};"
        " border-radius: 8px; padding: 4px 14px; }"
        "QLabel#envVerdictIcon { border-radius: 13px; font-weight: 700; }"
        "QLabel#envVerdictIcon[state=\"ok\"] { color:${SUCCESS}; background:${OK_IBG}; }"
        "QLabel#envVerdictIcon[state=\"warn\"] { color:${WARNING}; background:${WARN_IBG}; }"
        "QLabel#envVerdictIcon[state=\"bad\"] { color:${DANGER}; background:${BAD_IBG}; }"
        // ---- 分组标签 ----
        "QLabel#envGroupLabel { color:${TEXT3}; }"
        "QFrame#envGroupLine { background: palette(mid); border: none; }"
        "QLabel#envGroupCount { color:${TEXT3}; }"
        "QLabel#envGroupCount[state=\"ok\"] { color:${SUCCESS}; }"
        "QLabel#envGroupCount[state=\"bad\"] { color:${DANGER}; }"
        // ---- 九块：整块染色 ----
        "QFrame#envBlock[state=\"ok\"] { background:${SUCCESS_BG};"
        " border: 1px solid ${OK_BD}; border-radius: 12px; }"
        "QFrame#envBlock[state=\"warn\"] { background:${WARNING_BG};"
        " border: 1px solid ${WARN_BD}; border-radius: 12px; }"
        "QFrame#envBlock[state=\"bad\"] { background:${DANGER_BG};"
        " border: 1px solid ${BAD_BD}; border-radius: 12px; }"
        "QLabel#envBlockIcon { border-radius: 13px; font-weight: 700; }"
        "QLabel#envBlockIcon[state=\"ok\"] { color:${SUCCESS}; background:${OK_IBG}; }"
        "QLabel#envBlockIcon[state=\"warn\"] { color:${WARNING}; background:${WARN_IBG}; }"
        "QLabel#envBlockIcon[state=\"bad\"] { color:${DANGER}; background:${BAD_IBG}; }"
        "QLabel#envBlockBadge { border-radius: 5px; padding: 2px 7px;"
        " background:${SURFACE}; }"
        "QLabel#envBlockBadge[state=\"ok\"] { color:${SUCCESS};"
        " border: 1px solid ${OK_BADGE_BD}; }"
        "QLabel#envBlockBadge[state=\"warn\"] { color:${WARNING};"
        " border: 1px solid ${WARN_BADGE_BD}; }"
        "QLabel#envBlockBadge[state=\"bad\"] { color:${DANGER};"
        " border: 1px solid ${BAD_BADGE_BD}; }"
        "QLabel#envBlockName { color:${TEXT1}; }"
        "QLabel#envBlockDetail { color:${TEXT2}; }"
        "QLabel#envBlockGuide { color:${TEXT3}; }"
        "QLabel#envBlockGuide[state=\"warn\"] { color:${WARNING}; }"
        "QLabel#envBlockGuide[state=\"bad\"] { color:${DANGER}; }"
        // ---- 版本脚注与分隔线 ----
        "QLabel#envVersionTag { color:${TEXT3}; }"
        "QLabel#envVersions { color:${TEXT3}; }"
        "QFrame#envDivider { background: palette(mid); border: none; }"
        // ---- 行动横幅：续装为中性，重登为警示色底 + 左侧强调边框，显著区别于普通提示 ----
        "QFrame#envActionBanner { border-radius: 8px; }"
        "QFrame#envActionBanner[mode=\"resume\"] { background:${SURFACE};"
        " border: 1px solid palette(mid); }"
        "QFrame#envActionBanner[mode=\"relogin\"] { background:${WARNING_BG};"
        " border: 1px solid ${WARN_BD}; border-left: 4px solid ${WARNING}; }"
        "QLabel#envBannerText { color:${TEXT1}; }");

    const struct { const char *token; QString value; } replacements[] = {
        {"${SURFACE}", role(uitokens::Role::Surface)},
        {"${SURFACE3}", role(uitokens::Role::Surface3)},
        {"${TEXT1}", role(uitokens::Role::TextPrimary)},
        {"${TEXT2}", role(uitokens::Role::TextSecondary)},
        {"${TEXT3}", role(uitokens::Role::TextTertiary)},
        {"${TEXT4}", rgbaTint(role(uitokens::Role::TextTertiary), 0.72)},
        {"${SUCCESS}", success},
        {"${WARNING}", warning},
        {"${DANGER}", danger},
        {"${BRAND}", role(uitokens::Role::Brand)},
        // 主按钮文字：亮色主题用表面白，暗色主题用页面底色（暗色 Brand 是浅薄荷绿）。
        {"${PRIMARY_TEXT}", dark ? role(uitokens::Role::Bg) : role(uitokens::Role::Surface)},
        {"${SUCCESS_BG}", role(uitokens::Role::SuccessBg)},
        {"${WARNING_BG}", role(uitokens::Role::WarningBg)},
        {"${DANGER_BG}", role(uitokens::Role::DangerBg)},
        {"${OK_IBG}", rgbaTint(success, 0.11)},
        {"${WARN_IBG}", rgbaTint(warning, 0.11)},
        {"${BAD_IBG}", rgbaTint(danger, 0.10)},
        {"${OK_BD}", rgbaTint(success, 0.26)},
        {"${WARN_BD}", rgbaTint(warning, 0.28)},
        {"${BAD_BD}", rgbaTint(danger, 0.26)},
        {"${OK_BADGE_BD}", rgbaTint(success, 0.30)},
        {"${WARN_BADGE_BD}", rgbaTint(warning, 0.32)},
        {"${BAD_BADGE_BD}", rgbaTint(danger, 0.30)},
    };
    for (const auto &item : replacements)
        qss.replace(QString::fromLatin1(item.token), item.value);

    setStyleSheet(qss);
}

void EnvManagerPage::applyBanner(BannerMode mode, const QString &text)
{
    if (!m_banner)
        return;
    m_bannerMode = mode;
    const bool resume = mode == BannerMode::Resume;
    const bool relogin = mode == BannerMode::Relogin;
    m_resumeButton->setVisible(resume);
    m_recheckReloginButton->setVisible(relogin);
    m_showSessionGroupsButton->setVisible(relogin);
    m_banner->setProperty("mode", relogin ? QStringLiteral("relogin")
                                          : QStringLiteral("resume"));
    if (mode == BannerMode::None) {
        m_banner->hide();
        return;
    }
    m_bannerText->setText(text);
    if (m_banner->style()) {
        m_banner->style()->unpolish(m_banner);
        m_banner->style()->polish(m_banner);
    }
    m_banner->show();
}

void EnvManagerPage::updateResumeBanner()
{
    // 重登指引优先级最高：续装信号（stageChanged/progressChanged 等）随后到达时
    // 不能把三步指引覆盖回普通续装提示。
    if (m_bannerMode == BannerMode::Relogin)
        return;
    if (!m_orchestrator) {
        applyBanner(BannerMode::None);
        return;
    }

    const setup::SetupState state = m_orchestrator->state();
    // 执行阶段（S1/S3/S5）不弹续装横幅：此时进度条/阶段文字才是主角，
    // 横幅会误导为"上次未完成"，且被 progressChanged 反复触发闪烁。
    const bool show = setup::isIncomplete(state) && !m_orchestrator->inProgress()
                      && !m_resumePending && !setup::stageActive(state.stage);
    if (!show) {
        applyBanner(BannerMode::None);
        return;
    }
    applyBanner(BannerMode::Resume,
                tr("上次环境配置未完成（%1）。").arg(setup::stageTitle(state.stage)));
}

void EnvManagerPage::showMirrorDialog()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("镜像源"));
    dialog.setMinimumWidth(560);
    auto *layout = new QVBoxLayout(&dialog);

    auto *hint = new QLabel(
        tr("仅支持下列四个镜像。切换会改写 /etc/apt/sources.list 中的 crimson 源并执行 "
           "apt-get update，需要管理员授权。"),
        &dialog);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    auto *table = new QTableWidget(0, 4, &dialog);
    table->setHorizontalHeaderLabels({tr("镜像"), tr("元数据"), tr("包索引"), tr("延迟")});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setMinimumHeight(160);
    layout->addWidget(table, 1);

    auto *status = new QLabel(tr("正在探测…"), &dialog);
    status->setWordWrap(true);
    layout->addWidget(status);

    auto *buttonRow = new QHBoxLayout;
    auto *probeButton = new QPushButton(tr("重新探测"), &dialog);
    auto *switchButton = new QPushButton(tr("切换到此源"), &dialog);
    auto *closeButton = new QPushButton(tr("关闭"), &dialog);
    buttonRow->addWidget(probeButton);
    buttonRow->addWidget(switchButton);
    buttonRow->addStretch(1);
    buttonRow->addWidget(closeButton);
    layout->addLayout(buttonRow);

    auto *probe = new MirrorProbe(&dialog);

    const auto fillTable = [table](const QVector<MirrorProbeResult> &results) {
        const QVector<mirrorlogic::MirrorInfo> mirrors = mirrorlogic::candidateMirrors();
        table->setRowCount(mirrors.size());
        for (int i = 0; i < mirrors.size(); ++i) {
            const mirrorlogic::MirrorInfo &mirror = mirrors.at(i);
            MirrorProbeResult result;
            for (const MirrorProbeResult &candidate : results) {
                if (candidate.id == mirror.id) {
                    result = candidate;
                    break;
                }
            }
            const bool probed = result.latencyMs >= 0;
            auto *nameItem = new QTableWidgetItem(mirror.label);
            nameItem->setData(Qt::UserRole, mirror.baseUrl);
            nameItem->setToolTip(mirror.baseUrl);
            table->setItem(i, 0, nameItem);
            table->setItem(i, 1, new QTableWidgetItem(
                                      !probed ? tr("未探测")
                                              : (result.metadataOk ? tr("可用") : tr("不可用"))));
            table->setItem(i, 2, new QTableWidgetItem(
                                      !probed ? tr("未探测")
                                              : (result.packageIndexOk ? tr("可用")
                                                                       : tr("不可用"))));
            table->setItem(i, 3, new QTableWidgetItem(
                                      probed ? tr("%1 ms").arg(result.latencyMs)
                                             : QStringLiteral("—")));
        }
    };

    connect(probe, &MirrorProbe::finished, &dialog,
            [fillTable, status, probeButton](const QVector<MirrorProbeResult> &results) {
        fillTable(results);
        int usable = 0;
        for (const MirrorProbeResult &result : results) {
            if (result.metadataOk && result.packageIndexOk)
                ++usable;
        }
        status->setText(tr("探测完成：%1/%2 个镜像元数据与包索引均可用。")
                            .arg(usable)
                            .arg(results.size()));
        probeButton->setEnabled(true);
    });

    connect(probeButton, &QPushButton::clicked, &dialog, [probe, status, probeButton] {
        status->setText(tr("正在探测…"));
        probeButton->setEnabled(false);
        probe->probe();
        if (!probe->isRunning())
            probeButton->setEnabled(true);
    });

    // 切换流程：pkexec 调 setup-helper，成功/取消/失败都在对话框关闭后提示，
    // 不在对话框内部再开模态框，避免嵌套模态。
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    bool switchRequested = false;
    int switchExit = -1;
    QString switchBase;

    connect(&process, &QProcess::finished, &dialog,
            [&dialog, &switchRequested, &switchExit](int exitCode,
                                                     QProcess::ExitStatus exitStatus) {
        if (!switchRequested)
            return;
        switchExit = (exitStatus == QProcess::NormalExit) ? exitCode : -1;
        dialog.accept();
    });
    connect(&process, &QProcess::errorOccurred, &dialog,
            [&dialog, &switchRequested, &switchExit](QProcess::ProcessError error) {
        if (!switchRequested || error != QProcess::FailedToStart)
            return;
        switchExit = 127;   // 与 HelperClient 约定一致：pkexec 未安装/未找到
        dialog.accept();
    });
    connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::reject);

    connect(switchButton, &QPushButton::clicked, &dialog, [&] {
        const int row = table->currentRow();
        if (row < 0 || !table->item(row, 0)) {
            status->setText(tr("请先选择一个镜像。"));
            return;
        }
        const QString base = table->item(row, 0)->data(Qt::UserRole).toString();
        if (!mirrorlogic::isAllowedMirrorBase(base)) {
            status->setText(tr("镜像不在白名单内，已拒绝。"));
            return;
        }
        switchRequested = true;
        switchBase = base;
        switchButton->setEnabled(false);
        probeButton->setEnabled(false);
        closeButton->setEnabled(false);
        status->setText(tr("正在切换并执行 apt-get update（需要授权）…"));
        const QString helperPath =
            m_helper ? m_helper->helperPath() : HelperClient::defaultHelperPath();
        const QStringList argv = HelperClient::buildPkexecArgv(
            helperPath, QStringLiteral("set-apt-mirror"), {base});
        process.start(argv.at(0), argv.mid(1));
    });

    fillTable({});
    status->setText(tr("正在探测…"));
    probeButton->setEnabled(false);
    probe->probe();

    dialog.exec();

    if (!switchRequested)
        return;

    QString label = switchBase;
    for (const mirrorlogic::MirrorInfo &mirror : mirrorlogic::candidateMirrors()) {
        if (mirror.baseUrl == switchBase) {
            label = mirror.label;
            break;
        }
    }

    if (switchExit == 0) {
        QMessageBox::information(this, tr("镜像源"),
                                 tr("已切换到 %1，软件包索引已更新。").arg(label));
        refresh();
    } else if (switchExit == 126 || switchExit == 127) {
        QMessageBox::information(this, tr("镜像源"),
                                 tr("操作已取消或未获得授权，未修改软件源。"));
    } else {
        const QString code = switchExit >= 0 ? QString::number(switchExit) : tr("异常");
        QMessageBox::warning(
            this, tr("镜像源"),
            tr("切换镜像源失败（退出码 %1）。可改用其它镜像后重试。").arg(code));
    }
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

void EnvManagerPage::updateLibvirtCards()
{
    m_libvirtCards.clear();
    const QString message = m_connMessage.isEmpty() ? tr("尚未连接 libvirt") : m_connMessage;
    if (!m_connected) {
        m_libvirtCards << env::EnvDetector::libvirtd(false, message);
        m_libvirtCards << env::CardResult{env::Card::DefaultNet, env::State::Red,
                                          env::Guidance::StartService, message};
        m_libvirtCards << env::CardResult{env::Card::DefaultPool, env::State::Red,
                                          env::Guidance::StartService, message};
        return;
    }

    m_libvirtCards << env::EnvDetector::libvirtd(true, QString());
    if (!m_haveSnapshot) {
        const QString waiting = tr("等待 libvirt 快照");
        m_libvirtCards << env::CardResult{env::Card::DefaultNet, env::State::Yellow,
                                          env::Guidance::None, waiting};
        m_libvirtCards << env::CardResult{env::Card::DefaultPool, env::State::Yellow,
                                          env::Guidance::None, waiting};
        return;
    }

    bool netFound = false;
    bool netActive = false;
    bool netAutostart = false;
    for (const libvirtdata::NetworkInfo &net : m_snapshot.networks) {
        if (net.name == QStringLiteral("default")) {
            netFound = true;
            netActive = net.active;
            netAutostart = net.autostart;
            break;
        }
    }
    m_libvirtCards << env::EnvDetector::libvirtObject(netFound, netActive, netAutostart,
                                                      env::Card::DefaultNet);

    bool poolFound = false;
    bool poolActive = false;
    bool poolAutostart = false;
    for (const libvirtdata::PoolInfo &pool : m_snapshot.pools) {
        if (pool.name == QStringLiteral("default")) {
            poolFound = true;
            poolActive = pool.active;
            poolAutostart = pool.autostart;
            break;
        }
    }
    m_libvirtCards << env::EnvDetector::libvirtObject(poolFound, poolActive, poolAutostart,
                                                      env::Card::DefaultPool);
}

void EnvManagerPage::applyMerged()
{
    QVector<env::CardResult> cards = m_localCards + m_libvirtCards;
    std::sort(cards.begin(), cards.end(), [](const env::CardResult &a, const env::CardResult &b) {
        return int(a.card) < int(b.card);
    });

    const QVector<envmgr::CardView> views = envmgr::buildViews(cards, false);

    // 结论条只回答"要不要动手"：全绿说就绪，否则说几项要处理；明细计数退到 meta。
    int greenCount = 0;
    int yellowCount = 0;
    int redCount = 0;
    for (const env::CardResult &card : cards) {
        switch (card.state) {
        case env::State::Green:  ++greenCount;  break;
        case env::State::Yellow: ++yellowCount; break;
        case env::State::Red:    ++redCount;    break;
        }
    }
    const int todoCount = yellowCount + redCount;
    m_summary->setText(todoCount == 0 ? tr("环境已就绪")
                                      : tr("%1 项需要处理").arg(todoCount));
    m_tally->setText(QStringLiteral("正常 %1 · 注意 %2 · 需处理 %3")
                         .arg(greenCount)
                         .arg(yellowCount)
                         .arg(redCount));

    // 三组计数：每组"通过数 / 3"，用于确认该组是否已经整组就绪。
    int passedPerGroup[3] = {0, 0, 0};
    int totalPerGroup[3] = {0, 0, 0};

    const int count = qMin(views.size(), m_cards.size());
    for (int i = 0; i < count; ++i) {
        const envmgr::CardView &view = views.at(i);
        CardUi &ui = m_cards[i];

        // 整块染色：块、圆底图标、徽章、指引四处共用同一个 state 属性，
        // QSS 的 [state="ok|warn|bad"] 选择器统一切色，切态只需改属性 + polish。
        const QString key = stateKey(view.state);
        for (QWidget *target : {static_cast<QWidget *>(ui.frame),
                                static_cast<QWidget *>(ui.icon),
                                static_cast<QWidget *>(ui.state),
                                static_cast<QWidget *>(ui.guidance)}) {
            target->setProperty("state", key);
            if (target->style()) {
                target->style()->unpolish(target);
                target->style()->polish(target);
            }
        }

        // 图标形状与徽章文字同时承担语义，色弱/灰度下不丢信息。
        ui.icon->setText(view.state == env::State::Green ? QStringLiteral("✓")
                                                        : QStringLiteral("!"));
        ui.state->setText(view.stateText);

        // 检测器通过时不给 detail，这里补一句中性复述，避免整块看起来"没加载完"。
        const QString detail = (!view.detail.isEmpty() || view.state != env::State::Green)
                                   ? view.detail
                                   : envmgr::passDetail(view.card);
        ui.detail->setFullText(detail);
        ui.detail->setVisible(!detail.isEmpty());
        ui.guidance->setFullText(view.guidance);
        ui.guidance->setVisible(!view.guidance.isEmpty());

        const int group = qBound(0, i / 3, 2);
        ++totalPerGroup[group];
        if (view.state == env::State::Green)
            ++passedPerGroup[group];
    }

    for (int group = 0; group < m_groupCount.size() && group < 3; ++group) {
        if (totalPerGroup[group] == 0) {
            m_groupCount[group]->setText(QStringLiteral("—"));
            continue;
        }
        const int passed = passedPerGroup[group];
        const int total = totalPerGroup[group];
        const bool allPassed = passed == total;
        m_groupCount[group]->setText(QStringLiteral("%1 / %2").arg(passed).arg(total));
        m_groupCount[group]->setProperty("state", allPassed ? QStringLiteral("ok")
                                                           : QStringLiteral("bad"));
        if (m_groupCount[group]->style()) {
            m_groupCount[group]->style()->unpolish(m_groupCount[group]);
            m_groupCount[group]->style()->polish(m_groupCount[group]);
        }
    }

    // 宿主资源：线程/内存在本地采集；池空间取 libvirt 快照中的活动池。
    env::HostInfo host = m_hostLocal;
    host.pools.clear();
    for (const libvirtdata::PoolInfo &pool : m_snapshot.pools) {
        if (!pool.active)
            continue;
        env::PoolSpace space;
        space.name = pool.name;
        space.path = pool.path;
        space.availableBytes = quint64(pool.availableGiB) * 1024ULL * 1024ULL * 1024ULL;
        host.pools << space;
    }
    QString hostText = envmgr::hostText(host);
    QStringList pools;
    for (const env::PoolSpace &pool : host.pools)
        pools << envmgr::poolText(pool);
    if (!pools.isEmpty())
        hostText += QStringLiteral(" · ") + pools.join(QStringLiteral("；"));
    m_host->setFullText(hostText);

    // 结论条图标跟随最坏状态：有需处理项就是"!"，否则是"✓"。
    const QString verdictKey = redCount > 0 ? QStringLiteral("bad")
                                            : (yellowCount > 0 ? QStringLiteral("warn")
                                                               : QStringLiteral("ok"));
    m_verdictIcon->setText(verdictKey == QStringLiteral("ok") ? QStringLiteral("✓")
                                                             : QStringLiteral("!"));
    m_verdictIcon->setProperty("state", verdictKey);
    if (m_verdictIcon->style()) {
        m_verdictIcon->style()->unpolish(m_verdictIcon);
        m_verdictIcon->style()->polish(m_verdictIcon);
    }

    // 同一时刻只有一个主按钮：有问题时是「一键修复」，全绿时是「检查升级」。
    // 按钮未启用（未注入编排器）时保持 DTK 禁用外观，不给主操作抢注意力。
    const bool needRepair = todoCount > 0;
    setPrimaryRole(m_repair, needRepair && m_repair->isEnabled());
    setPrimaryRole(m_upgradeCheck, !needRepair && m_upgradeCheck->isEnabled());

    // M1-⑩：仅当组件包卡为半配置（非绿且 guidance=RepairPackages）时展示专用入口。
    bool showRepairPackages = false;
    for (const env::CardResult &card : cards) {
        if (card.card == env::Card::Packages
            && card.state != env::State::Green
            && card.guidance == env::Guidance::RepairPackages) {
            showRepairPackages = true;
            break;
        }
    }
    m_repairPackages->setVisible(showRepairPackages);
    m_repairPackages->setEnabled(showRepairPackages && m_orchestrator != nullptr);
}
