#include "envcontroller.h"

#include "base/errorl10n.h"
#include "base/libvirtservice.h"
#include "base/setuporchestrator.h"
#include "view/shellstate.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QtConcurrent>

namespace {

QString readyReasonFor(const repair::UninstallPrecheck &pre)
{
    QStringList reasons;
    if (!pre.libvirtAvailable)
        reasons << QStringLiteral("libvirt 连接不可用，无法预检虚拟机与存储池。");
    if (!pre.runningDomains.isEmpty()) {
        reasons << QStringLiteral("以下虚拟机正在运行，请先关机后再卸载：%1")
                       .arg(pre.runningDomains.join(QStringLiteral("、")));
    }
    return reasons.join(QLatin1Char('\n'));
}

} // namespace

EnvController::EnvController(LibvirtService *libvirt, SetupOrchestrator *orchestrator,
                             PackageKitService *packageKit, HelperClient *helper,
                             ShellState *shell, QObject *parent)
    : QObject(parent)
    , m_libvirt(libvirt)
    , m_orchestrator(orchestrator)
    , m_packageKit(packageKit)
    , m_helper(helper)
    , m_shell(shell)
    , m_watcher(new QFutureWatcher<DetectOut>(this))
{
    m_stageKey = setup::stageName(m_stage);
    m_stageText = setup::stageTitle(m_stage);

    if (m_libvirt) {
        m_connected = m_libvirt->isConnected();
        if (m_libvirt->hasSnapshot()) {
            m_snapshot = m_libvirt->snapshot();
            m_hasSnapshot = true;
        }
        connect(m_libvirt, &LibvirtService::snapshotReady,
                this, &EnvController::onLibvirtSnapshot);
        connect(m_libvirt, &LibvirtService::connectionChanged,
                this, &EnvController::onLibvirtConnection);
    }
    refreshLibvirtCards();

    connect(m_watcher, &QFutureWatcher<DetectOut>::finished,
            this, &EnvController::onDetectFinished);

    if (m_orchestrator) {
        connect(m_orchestrator, &SetupOrchestrator::stageChanged,
                this, &EnvController::onStageChanged);
        connect(m_orchestrator, &SetupOrchestrator::progressChanged,
                this, &EnvController::onProgressChanged);
        connect(m_orchestrator, &SetupOrchestrator::errorOccurred,
                this, &EnvController::onErrorOccurred);
        connect(m_orchestrator, &SetupOrchestrator::rebootRequired,
                this, &EnvController::onRebootRequired);
        connect(m_orchestrator, &SetupOrchestrator::reloginRequired,
                this, &EnvController::onReloginRequired);
        connect(m_orchestrator, &SetupOrchestrator::completed,
                this, &EnvController::onCompleted);
        connect(m_orchestrator, &SetupOrchestrator::setupNotice,
                this, &EnvController::onSetupNotice);
        connect(m_orchestrator, &SetupOrchestrator::stateChanged,
                this, &EnvController::onStateChanged);
        connect(m_orchestrator, &SetupOrchestrator::repairStarted,
                this, &EnvController::onRepairStarted);
        connect(m_orchestrator, &SetupOrchestrator::repairProgress,
                this, &EnvController::onRepairProgress);
        connect(m_orchestrator, &SetupOrchestrator::repairFinished,
                this, &EnvController::onRepairFinished);
        connect(m_orchestrator, &SetupOrchestrator::uninstallPrecheckReady,
                this, &EnvController::onUninstallPrecheckReady);
        connect(m_orchestrator, &SetupOrchestrator::uninstallStarted,
                this, &EnvController::onUninstallStarted);
        connect(m_orchestrator, &SetupOrchestrator::uninstallProgress,
                this, &EnvController::onUninstallProgress);
        connect(m_orchestrator, &SetupOrchestrator::uninstallFinished,
                this, &EnvController::onUninstallFinished);
    }

    if (m_packageKit) {
        connect(m_packageKit, &PackageKitService::progressChanged,
                this, &EnvController::onPkProgress);
        connect(m_packageKit, &PackageKitService::package,
                this, &EnvController::onPkPackage);
        connect(m_packageKit, &PackageKitService::details,
                this, &EnvController::onPkDetails);
        connect(m_packageKit, &PackageKitService::finished,
                this, &EnvController::onPkFinished);
        connect(m_packageKit, &PackageKitService::errorOccurred,
                this, &EnvController::onPkError);
    }

    if (m_helper) {
        connect(m_helper, &HelperClient::finished,
                this, &EnvController::onHelperFinished);
    }
}

EnvController::~EnvController() = default;

QString EnvController::summaryText() const
{
    if (!m_loaded)
        return QStringLiteral("尚未检测");
    return envmgr::summaryText(m_cards);
}

QString EnvController::badgeText() const
{
    if (!m_loaded)
        return QStringLiteral("尚未检测");
    return QStringLiteral("%1 / %2 项就绪").arg(m_greenCount).arg(m_cards.size());
}

QString EnvController::hostText() const
{
    return envmgr::hostText(m_host);
}

QStringList EnvController::missingTitles() const
{
    QStringList titles;
    for (const env::CardResult &card : m_cards) {
        if (card.state != env::State::Green)
            titles << envmgr::cardTitle(card.card);
    }
    return titles;
}

QString EnvController::installListText() const
{
    return env::EnvDetector::installSet().join(QStringLiteral(" · "));
}

bool EnvController::busy() const
{
    if (m_detecting || m_op != Op::Idle)
        return true;
    return m_orchestrator && m_orchestrator->inProgress();
}

bool EnvController::canInstall() const
{
    return m_orchestrator && !busy();
}

bool EnvController::canRepair() const
{
    return m_orchestrator && !busy();
}

bool EnvController::canCancel() const
{
    if (!m_orchestrator)
        return false;
    return m_op == Op::Install && m_stage == setup::Stage::S1_Installing;
}

QString EnvController::cardKey(env::Card card)
{
    switch (card) {
    case env::Card::CpuVirt:     return QStringLiteral("cpuVirt");
    case env::Card::KvmModule:   return QStringLiteral("kvmModule");
    case env::Card::DevKvm:      return QStringLiteral("devKvm");
    case env::Card::Packages:    return QStringLiteral("packages");
    case env::Card::Libvirtd:    return QStringLiteral("libvirtd");
    case env::Card::Groups:      return QStringLiteral("groups");
    case env::Card::DefaultNet:  return QStringLiteral("defaultNet");
    case env::Card::DefaultPool: return QStringLiteral("defaultPool");
    case env::Card::Win11Ready:  return QStringLiteral("win11Ready");
    }
    return QString();
}

QString EnvController::stateKey(env::State state)
{
    switch (state) {
    case env::State::Green:  return QStringLiteral("green");
    case env::State::Yellow: return QStringLiteral("yellow");
    case env::State::Red:    return QStringLiteral("red");
    }
    return QStringLiteral("red");
}

QString EnvController::guidanceKey(env::Guidance guidance)
{
    switch (guidance) {
    case env::Guidance::None:              return QStringLiteral("none");
    case env::Guidance::BiosEnable:        return QStringLiteral("biosEnable");
    case env::Guidance::TcgOnly:           return QStringLiteral("tcgOnly");
    case env::Guidance::ReloadModule:      return QStringLiteral("reloadModule");
    case env::Guidance::PassthroughOrNested:
        return QStringLiteral("passthroughOrNested");
    case env::Guidance::AddGroups:         return QStringLiteral("addGroups");
    case env::Guidance::Relogin:           return QStringLiteral("relogin");
    case env::Guidance::InstallPackages:   return QStringLiteral("installPackages");
    case env::Guidance::RepairPackages:    return QStringLiteral("repairPackages");
    case env::Guidance::StartService:      return QStringLiteral("startService");
    case env::Guidance::DefineNet:         return QStringLiteral("defineNet");
    case env::Guidance::DefinePool:        return QStringLiteral("definePool");
    case env::Guidance::InstallOvmfSwtpm:  return QStringLiteral("installOvmfSwtpm");
    }
    return QString();
}

QVector<env::CardResult> EnvController::deriveLibvirtCards(bool connected, bool hasSnapshot,
                                                           const libvirtdata::Snapshot &snapshot,
                                                           const QString &connectionMessage)
{
    QVector<env::CardResult> cards;
    if (!connected) {
        const QString detail = connectionMessage.isEmpty()
                                   ? QStringLiteral("libvirt 尚未连接")
                                   : connectionMessage;
        cards << env::EnvDetector::libvirtd(false, detail);
        cards << env::CardResult{env::Card::DefaultNet, env::State::Red,
                                 env::Guidance::StartService, detail};
        cards << env::CardResult{env::Card::DefaultPool, env::State::Red,
                                 env::Guidance::StartService, detail};
        return cards;
    }

    cards << env::EnvDetector::libvirtd(true, QString());
    if (!hasSnapshot) {
        const QString waiting = QStringLiteral("等待 libvirt 快照");
        cards << env::CardResult{env::Card::DefaultNet, env::State::Yellow,
                                 env::Guidance::None, waiting};
        cards << env::CardResult{env::Card::DefaultPool, env::State::Yellow,
                                 env::Guidance::None, waiting};
        return cards;
    }

    bool netFound = false;
    bool netActive = false;
    bool netAutostart = false;
    for (const libvirtdata::NetworkInfo &net : snapshot.networks) {
        if (net.name == QStringLiteral("default")) {
            netFound = true;
            netActive = net.active;
            netAutostart = net.autostart;
            break;
        }
    }
    cards << env::EnvDetector::libvirtObject(netFound, netActive, netAutostart,
                                             env::Card::DefaultNet);

    bool poolFound = false;
    bool poolActive = false;
    bool poolAutostart = false;
    for (const libvirtdata::PoolInfo &pool : snapshot.pools) {
        if (pool.name == QStringLiteral("default")) {
            poolFound = true;
            poolActive = pool.active;
            poolAutostart = pool.autostart;
            break;
        }
    }
    cards << env::EnvDetector::libvirtObject(poolFound, poolActive, poolAutostart,
                                             env::Card::DefaultPool);
    return cards;
}

void EnvController::refreshLibvirtCards()
{
    m_libvirtCards = deriveLibvirtCards(m_connected, m_hasSnapshot, m_snapshot,
                                        m_connectionMessage);
    if (m_loaded) {
        rebuildMerged();
        updateShell();
        emit cardsChanged();
    }
}

void EnvController::onLibvirtSnapshot(const libvirtdata::Snapshot &snapshot)
{
    m_snapshot = snapshot;
    m_hasSnapshot = true;
    refreshLibvirtCards();
}

void EnvController::onLibvirtConnection(bool connected, const QString &message)
{
    m_connected = connected;
    m_connectionMessage = connected ? QString() : message;
    refreshLibvirtCards();
}

void EnvController::rebuildMerged()
{
    QMap<int, env::CardResult> byCard;
    for (const env::CardResult &card : m_localCards)
        byCard.insert(int(card.card), card);
    for (const env::CardResult &card : m_libvirtCards)
        byCard.insert(int(card.card), card);

    m_cards.clear();
    m_greenCount = 0;
    m_yellowCount = 0;
    m_redCount = 0;
    m_cardViews.clear();

    QVector<env::CardResult> ordered;
    for (int i = 0; i <= int(env::Card::Win11Ready); ++i) {
        const auto it = byCard.constFind(i);
        if (it != byCard.constEnd())
            ordered << it.value();
    }
    for (const env::CardResult &card : ordered) {
        switch (card.state) {
        case env::State::Green:  ++m_greenCount;  break;
        case env::State::Yellow: ++m_yellowCount; break;
        case env::State::Red:    ++m_redCount;    break;
        }
    }
    m_cards = ordered;

    const QVector<envmgr::CardView> views = envmgr::buildViews(ordered, m_orchestrator != nullptr);
    for (const envmgr::CardView &view : views) {
        QString detail = view.detail;
        if (detail.isEmpty() && view.state == env::State::Green)
            detail = envmgr::passDetail(view.card);
        env::Guidance guidance = env::Guidance::None;
        for (const env::CardResult &raw : ordered) {
            if (raw.card == view.card) {
                guidance = raw.guidance;
                break;
            }
        }
        QVariantMap map;
        map.insert(QStringLiteral("card"), int(view.card));
        map.insert(QStringLiteral("key"), cardKey(view.card));
        map.insert(QStringLiteral("title"), view.title);
        map.insert(QStringLiteral("state"), int(view.state));
        map.insert(QStringLiteral("stateKey"), stateKey(view.state));
        map.insert(QStringLiteral("stateText"), view.stateText);
        map.insert(QStringLiteral("detail"), detail);
        // 稳定文案 key：QML 侧据此用 qsTr 重求值（英文切换后可刷新），中文源仍保留在 detail 供测试/回退。
        QString detailKey;
        if (detail == QStringLiteral("libvirt 尚未连接"))
            detailKey = QStringLiteral("libvirtDisconnected");
        else if (detail == QStringLiteral("等待 libvirt 快照"))
            detailKey = QStringLiteral("waitingSnapshot");
        map.insert(QStringLiteral("detailKey"), detailKey);
        map.insert(QStringLiteral("guidance"), view.guidance);
        map.insert(QStringLiteral("guidanceKey"), guidanceKey(guidance));
        map.insert(QStringLiteral("actionLabel"), view.actionLabel);
        map.insert(QStringLiteral("actionEnabled"), view.actionEnabled);
        m_cardViews << map;
    }

    m_missingCount = m_cards.size() - m_greenCount;
    m_envReady = !m_cards.isEmpty() && m_greenCount == m_cards.size();
}

void EnvController::updateShell()
{
    if (!m_loaded || !m_shell)
        return;
    const bool ready = !m_cards.isEmpty() && m_greenCount == m_cards.size();
    const int missing = m_cards.size() - m_greenCount;
    m_envReady = ready;
    m_missingCount = missing;
    m_shell->setEnvReady(ready);
    m_shell->setEnvMissingCount(missing);
}

void EnvController::applyLocalResult(const QVector<env::CardResult> &local,
                                     const env::HostInfo &host)
{
    m_localCards = local;
    m_host = host;
    m_loaded = true;
    rebuildMerged();
    updateShell();
    if (!m_statusMessage.startsWith(QStringLiteral("检测完成"))) {
        m_statusMessage = QStringLiteral("检测完成：%1").arg(summaryText());
        emit statusChanged();
    }
    emit cardsChanged();
    emit busyChanged();
}

void EnvController::setLocalOverride(const QVector<env::CardResult> &cards,
                                     const env::HostInfo &host)
{
    m_hasLocalOverride = true;
    m_overrideCards = cards;
    m_overrideHost = host;
}

void EnvController::clearLocalOverride()
{
    m_hasLocalOverride = false;
    m_overrideCards.clear();
}

void EnvController::applyLibvirtCards(const QVector<env::CardResult> &cards)
{
    m_libvirtCards = cards;
    if (m_loaded) {
        rebuildMerged();
        updateShell();
        emit cardsChanged();
    }
}

void EnvController::refresh()
{
    if (m_detecting)
        return;
    if (m_hasLocalOverride) {
        applyLocalResult(m_overrideCards, m_overrideHost);
        return;
    }
    m_detecting = true;
    m_statusMessage = QStringLiteral("正在检测环境…");
    emit statusChanged();
    emit busyChanged();
    if (m_libvirt)
        m_libvirt->refresh();
    m_watcher->setFuture(QtConcurrent::run([] {
        DetectOut out;
        env::EnvDetector detector;
        out.cards = detector.detectLocal();
        out.host = detector.hostInfoLocal();
        return out;
    }));
}

void EnvController::onDetectFinished()
{
    m_detecting = false;
    const DetectOut out = m_watcher->result();
    applyLocalResult(out.cards, out.host);
    appendLog(QStringLiteral("环境检测完成：%1").arg(summaryText()));
}

void EnvController::setBanner(const QString &kind, const QString &text)
{
    if (m_bannerKind == kind && m_bannerText == text)
        return;
    m_bannerKind = kind;
    m_bannerText = text;
    emit bannerChanged();
}

void EnvController::clearBanner()
{
    if (m_bannerKind.isEmpty() && m_bannerText.isEmpty())
        return;
    m_bannerKind.clear();
    m_bannerText.clear();
    emit bannerChanged();
}

void EnvController::appendLog(const QString &line)
{
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty())
        return;
    m_logs << trimmed;
    while (m_logs.size() > 200)
        m_logs.removeFirst();
    emit logsChanged();
}

QString EnvController::reject(const QString &message)
{
    m_statusMessage = message;
    m_errorText = message;
    emit statusChanged();
    emit actionRejected(message);
    return message;
}

bool EnvController::startOperation(const QString &action, const QVariantList &args)
{
    if (!m_orchestrator) {
        reject(QStringLiteral("环境管家服务不可用"));
        return false;
    }
    if (busy()) {
        reject(QStringLiteral("当前有操作正在进行，请稍候"));
        return false;
    }
    Q_UNUSED(action);
    Q_UNUSED(args);
    return true;
}

void EnvController::install()
{
    if (!startOperation(QStringLiteral("install"), {}))
        return;
    m_op = Op::Install;
    m_errorText.clear();
    m_noticeText.clear();
    clearBanner();
    m_progressVisible = true;
    m_progressPercent = -1;
    m_progressText = QStringLiteral("正在检查环境并准备安装组件…");
    m_statusMessage = m_progressText;
    appendLog(QStringLiteral("开始一键安装缺失项"));
    emit actionDispatched(QStringLiteral("install"), {});
    emit statusChanged();
    emit busyChanged();
    emit progressChanged();
    m_orchestrator->beginInstall();
}

void EnvController::repair()
{
    if (!startOperation(QStringLiteral("repair"), {}))
        return;
    m_op = Op::Repair;
    m_errorText.clear();
    m_noticeText.clear();
    clearBanner();
    m_progressVisible = true;
    m_progressPercent = -1;
    m_progressText = QStringLiteral("正在检测环境并生成修复计划…");
    m_statusMessage = m_progressText;
    appendLog(QStringLiteral("开始一键修复"));
    emit actionDispatched(QStringLiteral("repair"), {});
    emit statusChanged();
    emit busyChanged();
    emit progressChanged();
    m_orchestrator->beginRepair();
}

void EnvController::repairPackages()
{
    if (!startOperation(QStringLiteral("repairPackages"), {}))
        return;
    m_op = Op::RepairPackages;
    m_errorText.clear();
    m_noticeText.clear();
    clearBanner();
    m_progressVisible = true;
    m_progressPercent = -1;
    m_progressText = QStringLiteral("正在修复包系统状态…");
    m_statusMessage = m_progressText;
    appendLog(QStringLiteral("开始修复软件包"));
    emit actionDispatched(QStringLiteral("repairPackages"), {});
    emit statusChanged();
    emit busyChanged();
    emit progressChanged();
    m_orchestrator->beginRepairPackages();
}

void EnvController::cancel()
{
    if (!m_orchestrator) {
        reject(QStringLiteral("环境管家服务不可用"));
        return;
    }
    appendLog(QStringLiteral("请求取消正在进行的操作"));
    emit actionDispatched(QStringLiteral("cancel"), {});
    m_orchestrator->cancel();
}

void EnvController::resume()
{
    if (!m_orchestrator) {
        reject(QStringLiteral("环境管家服务不可用"));
        return;
    }
    m_errorText.clear();
    m_noticeText.clear();
    m_statusMessage = QStringLiteral("正在继续未完成的环境配置…");
    appendLog(QStringLiteral("继续未完成的环境配置"));
    emit actionDispatched(QStringLiteral("resume"), {});
    emit statusChanged();
    m_orchestrator->resume();
}

void EnvController::runCardAction(int index)
{
    if (index < 0 || index >= m_cards.size())
        return;
    const env::CardResult &card = m_cards.at(index);
    if (card.state == env::State::Green)
        return;
    switch (card.guidance) {
    case env::Guidance::InstallPackages:
    case env::Guidance::InstallOvmfSwtpm:
        install();
        break;
    case env::Guidance::RepairPackages:
        repairPackages();
        break;
    case env::Guidance::AddGroups:
    case env::Guidance::Relogin:
    case env::Guidance::StartService:
    case env::Guidance::DefineNet:
    case env::Guidance::DefinePool:
        repair();
        break;
    default:
        emit actionRejected(QStringLiteral("该项需要按卡片提示手动处理"));
        break;
    }
}

void EnvController::requestUninstall()
{
    if (!startOperation(QStringLiteral("uninstallPrecheck"), {}))
        return;
    m_precheckVisible = false;
    m_precheckBlocked = false;
    m_precheckBlockReason.clear();
    m_precheckExplain.clear();
    m_precheckSummary.clear();
    m_errorText.clear();
    m_noticeText.clear();
    m_statusMessage = QStringLiteral("正在检查卸载条件…");
    appendLog(QStringLiteral("开始卸载预检"));
    emit actionDispatched(QStringLiteral("uninstallPrecheck"), {});
    emit statusChanged();
    emit precheckChanged();
    m_orchestrator->requestUninstallPrecheck();
}

void EnvController::dismissUninstall()
{
    m_precheckVisible = false;
    m_statusMessage = QStringLiteral("已取消卸载");
    emit precheckChanged();
    emit statusChanged();
}

void EnvController::dismissBanner()
{
    clearBanner();
}

QString EnvController::confirmUninstall(bool deleteData, bool purgeConfig)
{
    if (!m_orchestrator)
        return reject(QStringLiteral("环境管家服务不可用"));
    if (!m_precheckVisible)
        return reject(QStringLiteral("请先执行卸载预检"));
    if (m_precheckBlocked)
        return reject(m_precheckBlockReason);
    if (busy())
        return reject(QStringLiteral("当前有操作正在进行，请稍候"));

    repair::UninstallOptions options;
    options.deleteData = deleteData && m_precheckCanDeleteData;
    options.purgeConfig = purgeConfig && m_precheckCanPurgeConfig;

    m_precheckVisible = false;
    emit precheckChanged();
    m_op = Op::Uninstall;
    m_errorText.clear();
    m_noticeText.clear();
    clearBanner();
    m_progressVisible = true;
    m_progressPercent = -1;
    m_progressText = QStringLiteral("正在卸载环境…");
    m_statusMessage = m_progressText;
    appendLog(QStringLiteral("开始卸载环境"));
    emit actionDispatched(QStringLiteral("uninstall"),
                          {options.deleteData, options.purgeConfig});
    emit statusChanged();
    emit busyChanged();
    emit progressChanged();
    m_orchestrator->beginUninstall(options);
    return QString();
}

// ---- SetupOrchestrator 信号 ----

void EnvController::onStageChanged(setup::Stage stage, const QString &text)
{
    m_stage = stage;
    m_stageKey = setup::stageName(stage);
    m_stageText = text;

    if (stage == setup::Stage::S0_NotInstalled) {
        m_progressVisible = false;
        clearBanner();
    } else if (stage == setup::Stage::S2r_PendingReboot) {
        m_progressVisible = false;
        setBanner(QStringLiteral("reboot"),
                  text.isEmpty() ? QStringLiteral("需要重启后继续") : text);
    } else if (stage == setup::Stage::S4_PendingRelogin) {
        m_progressVisible = false;
        setBanner(QStringLiteral("relogin"),
                  text.isEmpty() ? QStringLiteral("需要重启后继续") : text);
    } else if (stage == setup::Stage::S6_Done) {
        m_progressVisible = false;
        clearBanner();
    } else {
        m_progressVisible = true;
        m_progressPercent = stage == setup::Stage::S1_Installing ? 0 : -1;
        clearBanner();
    }
    if (!text.isEmpty())
        appendLog(QStringLiteral("阶段：%1").arg(text));
    emit stageChanged();
    emit progressChanged();
    emit busyChanged();
    emit statusChanged();
}

void EnvController::onProgressChanged(int percentage, const QString &packageName)
{
    m_progressVisible = true;
    m_progressPercent = percentage;
    if (percentage < 0) {
        m_progressText = packageName.isEmpty() ? QStringLiteral("正在执行…") : packageName;
    } else {
        m_progressText = packageName.isEmpty()
                             ? QStringLiteral("正在安装 KVM 组件…")
                             : QStringLiteral("正在安装 KVM 组件…（%1）").arg(packageName);
    }
    m_statusMessage = m_progressText;
    emit progressChanged();
    emit busyChanged();
    emit statusChanged();
}

void EnvController::onErrorOccurred(const QString &message)
{
    const QString translated = errorl10n::translate(message).message;
    const bool cancelled = message.contains(QStringLiteral("取消"));
    m_op = Op::Idle;
    m_progressVisible = false;
    if (cancelled) {
        m_noticeText = translated;
        m_errorText.clear();
        clearBanner();
    } else {
        m_errorText = translated;
        m_noticeText.clear();
    }
    m_statusMessage = translated;
    appendLog((cancelled ? QStringLiteral("已取消：") : QStringLiteral("错误：")) + translated);
    emit statusChanged();
    emit busyChanged();
    emit progressChanged();
    emit actionRejected(translated);
}

void EnvController::onRebootRequired()
{
    m_progressVisible = false;
    setBanner(QStringLiteral("reboot"),
              QStringLiteral("需要重启后继续：请手动重启系统，重启后重新打开本应用即可继续"
                             "（本应用不会自动重启）。"));
    appendLog(QStringLiteral("需要重启后继续"));
    emit progressChanged();
}

void EnvController::onReloginRequired()
{
    m_progressVisible = false;
    setBanner(QStringLiteral("relogin"),
              QStringLiteral("权限已写入，但当前会话尚未生效。请依次操作：\n"
                             "1) 保存当前工作，重启系统（已验证有效）；\n"
                             "2) 重启后重新打开本应用；\n"
                             "3) 点「我已重启，重新检测」继续。"));
    appendLog(QStringLiteral("权限已写入，请重启系统使权限生效"));
    emit progressChanged();
}

void EnvController::onCompleted()
{
    m_op = Op::Idle;
    m_progressVisible = false;
    m_progressPercent = 100;
    m_progressText.clear();
    clearBanner();
    m_errorText.clear();
    m_noticeText = QStringLiteral("环境已就绪");
    m_statusMessage = m_noticeText;
    m_stage = setup::Stage::S6_Done;
    m_stageKey = setup::stageName(m_stage);
    m_stageText = setup::stageTitle(m_stage);
    appendLog(QStringLiteral("环境已就绪"));
    emit stageChanged();
    emit progressChanged();
    emit statusChanged();
    emit busyChanged();
    refresh();
}

void EnvController::onSetupNotice(const QString &text)
{
    if (text.isEmpty())
        return;
    m_noticeText = text;
    m_statusMessage = text;
    appendLog(QStringLiteral("说明：%1").arg(text));
    emit statusChanged();
}

void EnvController::onStateChanged()
{
    // 状态已持久化到 setup-state.json；展示层只按信号刷新忙碌态。
    emit busyChanged();
}

void EnvController::onRepairStarted(int totalSteps)
{
    m_op = Op::Repair;
    m_errorText.clear();
    m_noticeText.clear();
    clearBanner();
    m_progressVisible = totalSteps > 0;
    m_progressPercent = totalSteps > 0 ? 0 : -1;
    m_progressText = QStringLiteral("正在修复环境…");
    m_statusMessage = m_progressText;
    appendLog(QStringLiteral("修复计划共 %1 步").arg(totalSteps));
    emit progressChanged();
    emit busyChanged();
    emit statusChanged();
}

void EnvController::onRepairProgress(int index, int totalSteps, const QString &text)
{
    m_progressVisible = totalSteps > 0;
    m_progressPercent = totalSteps > 0
                            ? qBound(0, int(qint64(qMax(0, index - 1)) * 100 / totalSteps), 100)
                            : -1;
    m_progressText = QStringLiteral("正在修复（%1/%2）：%3")
                         .arg(index)
                         .arg(totalSteps)
                         .arg(text);
    m_statusMessage = m_progressText;
    appendLog(m_progressText);
    emit progressChanged();
    emit statusChanged();
}

void EnvController::onRepairFinished(bool ok, const QString &summary,
                                     const QStringList &notes)
{
    const QString translated = errorl10n::translate(summary).message;
    m_op = Op::Idle;
    m_progressVisible = false;
    QString detail = translated;
    if (!notes.isEmpty())
        detail += QStringLiteral("\n") + notes.join(QLatin1Char('\n'));
    if (ok) {
        m_noticeText = detail;
        m_errorText.clear();
    } else {
        m_errorText = detail;
        m_noticeText.clear();
    }
    m_statusMessage = translated;
    appendLog(QStringLiteral("修复%1：%2").arg(ok ? QStringLiteral("完成") : QStringLiteral("失败"),
                                                translated));
    for (const QString &note : notes)
        appendLog(note);
    emit progressChanged();
    emit busyChanged();
    emit statusChanged();
    if (!ok)
        emit actionRejected(detail);
    refresh();
}

void EnvController::onUninstallPrecheckReady(repair::UninstallPrecheck precheck)
{
    m_precheck = precheck;
    m_precheckVisible = true;
    const QString blockReason = readyReasonFor(precheck);
    m_precheckBlocked = !blockReason.isEmpty();
    m_precheckBlockReason = blockReason;
    m_precheckExplain = precheck.decision.explain;
    m_precheckSummary = QStringLiteral("default 池内卷：%1 个 / %2 GiB")
                            .arg(precheck.volumeCount)
                            .arg(precheck.volumeGiB);
    m_precheckCanDeleteData = precheck.decision.removePackages;
    m_precheckCanPurgeConfig = precheck.decision.removePackages;
    m_statusMessage = m_precheckBlocked ? blockReason : QStringLiteral("请确认卸载选项");
    appendLog(QStringLiteral("卸载预检完成：%1").arg(m_precheckSummary));
    emit precheckChanged();
    emit statusChanged();
}

void EnvController::onUninstallStarted(int totalSteps)
{
    m_op = Op::Uninstall;
    m_errorText.clear();
    m_noticeText.clear();
    clearBanner();
    m_progressVisible = totalSteps > 0;
    m_progressPercent = totalSteps > 0 ? 0 : -1;
    m_progressText = QStringLiteral("正在卸载环境…");
    m_statusMessage = m_progressText;
    appendLog(QStringLiteral("卸载步骤共 %1 步").arg(totalSteps));
    emit progressChanged();
    emit busyChanged();
    emit statusChanged();
}

void EnvController::onUninstallProgress(int index, int totalSteps, const QString &text)
{
    m_progressVisible = totalSteps > 0;
    m_progressPercent = totalSteps > 0
                            ? qBound(0, int(qint64(qMax(0, index - 1)) * 100 / totalSteps), 100)
                            : -1;
    m_progressText = QStringLiteral("正在卸载（%1/%2）：%3")
                         .arg(index)
                         .arg(totalSteps)
                         .arg(text);
    m_statusMessage = m_progressText;
    appendLog(m_progressText);
    emit progressChanged();
    emit statusChanged();
}

void EnvController::onUninstallFinished(bool ok, const QString &summary,
                                        const QStringList &notes)
{
    const QString translated = errorl10n::translate(summary).message;
    m_op = Op::Idle;
    m_progressVisible = false;
    QString detail = translated;
    if (!notes.isEmpty())
        detail += QStringLiteral("\n") + notes.join(QLatin1Char('\n'));
    if (ok) {
        m_noticeText = detail;
        m_errorText.clear();
    } else {
        m_errorText = detail;
        m_noticeText.clear();
    }
    m_statusMessage = translated;
    appendLog(QStringLiteral("卸载%1：%2").arg(ok ? QStringLiteral("完成") : QStringLiteral("失败"),
                                                translated));
    for (const QString &note : notes)
        appendLog(note);
    emit progressChanged();
    emit busyChanged();
    emit statusChanged();
    if (!ok)
        emit actionRejected(detail);
    refresh();
}

// ---- PackageKitService ----

void EnvController::onPkProgress(const PackageKitService::Progress &progress)
{
    if (!progress.packageName.isEmpty())
        m_packageStatus = QStringLiteral("正在处理：%1").arg(progress.packageName);
    else
        m_packageStatus = QStringLiteral("正在处理组件…");
    emit packageChanged();
}

void EnvController::onPkPackage(const QString &packageId, uint info)
{
    const QString name = PackageKitService::packageNameFromId(packageId);
    if (!name.isEmpty())
        m_packageStatus = QStringLiteral("组件：%1（%2）").arg(name).arg(info);
    emit packageChanged();
}

void EnvController::onPkDetails(const QString &packageId, uint size)
{
    const QString name = PackageKitService::packageNameFromId(packageId);
    m_packageStatus = QStringLiteral("组件：%1（%2 MiB）")
                          .arg(name)
                          .arg(double(size) / (1024.0 * 1024.0), 0, 'f', 1);
    emit packageChanged();
}

void EnvController::onPkFinished(PackageKitService::Exit exit, const QString &detail)
{
    if (exit == PackageKitService::Exit::Success
        || exit == PackageKitService::Exit::NeedRestart) {
        m_packageStatus = QStringLiteral("组件操作完成");
    } else if (exit == PackageKitService::Exit::Cancelled
               || PackageKitService::isAuthorizationDenied(detail)) {
        m_packageStatus = QStringLiteral("已取消（未修改系统）");
    } else {
        const QString message = errorl10n::translate(
            detail.isEmpty() ? PackageKitService::errorMessage(0) : detail).message;
        m_packageStatus = QStringLiteral("组件操作失败：%1").arg(message);
    }
    emit packageChanged();
    appendLog(QStringLiteral("PackageKit：%1").arg(m_packageStatus));
}

void EnvController::onPkError(uint errorCode, const QString &message)
{
    if (PackageKitService::isAuthorizationDenied(message))
        m_packageStatus = QStringLiteral("授权已取消（未修改系统）");
    else if (errorl10n::isBusyPackageError(message))
        m_packageStatus = QStringLiteral("系统正在安装或更新软件，请稍后重试");
    else
        m_packageStatus = PackageKitService::errorMessage(errorCode, message);
    emit packageChanged();
    appendLog(QStringLiteral("PackageKit：%1").arg(m_packageStatus));
}

// ---- HelperClient ----

void EnvController::onHelperFinished(HelperClient::Result result, const QString &output,
                                     const QString &error)
{
    switch (result) {
    case HelperClient::Result::Success:
        m_helperStatus = QStringLiteral("授权操作完成");
        break;
    case HelperClient::Result::Cancelled:
        m_helperStatus = QStringLiteral("授权已取消");
        break;
    case HelperClient::Result::Failed:
        m_helperStatus = QStringLiteral("授权操作失败：%1")
                             .arg(error.trimmed().isEmpty() ? output.trimmed()
                                                            : error.trimmed());
        break;
    }
    emit packageChanged();
    appendLog(QStringLiteral("特权助手：%1").arg(m_helperStatus));
}
