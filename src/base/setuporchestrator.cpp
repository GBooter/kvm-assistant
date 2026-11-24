#include "base/setuporchestrator.h"

#include "base/helperclient.h"
#include "base/libvirtservice.h"
#include "base/libvirtwriter.h"
#include "base/packagekitservice.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QTimer>
#include <QtConcurrentRun>

#include <pwd.h>
#include <unistd.h>

namespace {

constexpr char REBOOT_MARKER[] = "/var/run/reboot-required";

QString currentUserName()
{
    const QString env = qEnvironmentVariable("USER");
    if (!env.isEmpty())
        return env;
    if (const passwd *pw = getpwuid(getuid()))
        return QString::fromLocal8Bit(pw->pw_name);
    return QString();
}

} // namespace

SetupOrchestrator::SetupOrchestrator(PackageKitService *packageKit, HelperClient *helper,
                                     LibvirtService *libvirt, const QString &stateDir,
                                     QObject *parent)
    : QObject(parent)
    , m_packageKit(packageKit)
    , m_helper(helper)
    , m_libvirt(libvirt)
    , m_stateDir(stateDir)
    , m_user(currentUserName())
    , m_detect(new QFutureWatcher<QVector<env::CardResult>>(this))
{
    bool ok = false;
    m_state = setup::loadState(m_stateDir, ok);
    if (!ok) {
        m_state = setup::SetupState{};
        m_state.appVersion = QCoreApplication::applicationVersion();
    }

    if (m_packageKit) {
        connect(m_packageKit, &PackageKitService::package, this,
                [this](const QString &id) { onPackage(id); });
        connect(m_packageKit, &PackageKitService::progressChanged, this,
                [this](const PackageKitService::Progress &p) {
                    if (m_phase == Phase::Install)
                        emit progressChanged(p.percentage, p.packageName);
                });
        connect(m_packageKit, &PackageKitService::finished, this,
                [this](PackageKitService::Exit exit, const QString &detail) {
                    onPackageFinished(int(exit), detail);
                });
        connect(m_packageKit, &PackageKitService::errorOccurred, this,
                [this](uint, const QString &message) {
                    if (m_repairing) {
                        finishRepair(false, message);
                        return;
                    }
                    if (m_phase == Phase::Resolve || m_phase == Phase::Install) {
                        m_state.lastError = message;
                        persist();
                        emit errorOccurred(message);
                    }
                });
    }

    if (m_helper) {
        connect(m_helper, &HelperClient::finished, this,
                [this](HelperClient::Result result, const QString &output, const QString &error) {
                    onHelperFinished(int(result), output, error);
                });
    }

    if (m_libvirt) {
        connect(m_libvirt, &LibvirtService::operationFinished, this,
                &SetupOrchestrator::onLibvirtOperationFinished);
    }

    connect(m_detect, &QFutureWatcher<QVector<env::CardResult>>::finished,
            this, &SetupOrchestrator::onDetectFinished);
}

SetupOrchestrator::~SetupOrchestrator() = default;

bool SetupOrchestrator::busy() const
{
    return m_repairing || setup::stageActive(m_state.stage) || m_phase != Phase::Idle;
}

void SetupOrchestrator::beginInstall()
{
    if (busy())
        return;
    m_state.lastError.clear();
    m_state.packagesDone = false;
    m_state.groupsAdded = false;
    m_libvirtWaitTries = 0;
    setStage(setup::Stage::S1_Installing);
    startDetect(Pending::Install);
}

void SetupOrchestrator::beginRepair()
{
    if (busy())
        return;
    if (m_detect->isRunning()) {
        emit repairFinished(false, QStringLiteral("正在检测环境，请稍后再试。"), QStringList());
        return;
    }
    m_repairing = true;
    m_repairPlan.clear();
    m_repairIndex = 0;
    m_repairNotes.clear();
    startDetect(Pending::Repair);
}

void SetupOrchestrator::resume()
{
    bool ok = false;
    const setup::SetupState loaded = setup::loadState(m_stateDir, ok);
    if (ok)
        m_state = loaded;
    if (m_state.stage == setup::Stage::S0_NotInstalled
        || m_state.stage == setup::Stage::S6_Done) {
        emit stageChanged(m_state.stage, setup::stageTitle(m_state.stage));
        return;
    }
    // 重启标记是 tmpfs，重启后自然消失；标记仍在则继续等待用户重启，绝不自动重启。
    if (m_state.stage == setup::Stage::S2r_PendingReboot
        && QFileInfo::exists(QLatin1String(REBOOT_MARKER))) {
        emit stageChanged(m_state.stage, setup::stageTitle(m_state.stage));
        emit rebootRequired();
        return;
    }
    emit stageChanged(m_state.stage, setup::stageTitle(m_state.stage));
    startDetect(Pending::Resume);
}

void SetupOrchestrator::cancel()
{
    if (m_phase == Phase::Resolve || m_phase == Phase::Install) {
        if (m_packageKit)
            m_packageKit->cancel();
    }
    if (m_phase == Phase::Groups && m_helper && m_helper->isRunning())
        emit errorOccurred(QStringLiteral("授权窗口已打开，请在其界面取消。"));
}

void SetupOrchestrator::persist()
{
    m_state.updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    m_state.appVersion = QCoreApplication::applicationVersion();
    setup::saveState(m_stateDir, m_state);
    emit stateChanged();
}

void SetupOrchestrator::setStage(setup::Stage stage)
{
    m_state.stage = stage;
    m_state.pendingReboot = stage == setup::Stage::S2r_PendingReboot;
    m_state.pendingRelogin = stage == setup::Stage::S4_PendingRelogin;
    persist();
    emit stageChanged(stage, setup::stageTitle(stage));
}

void SetupOrchestrator::startDetect(Pending pending)
{
    if (m_detect->isRunning())
        return;
    m_pending = pending;
    // 只在线程池里跑本地检测；libvirt 默认事件实现在 QtConcurrent 线程会卡死（M2-B2）。
    m_detect->setFuture(QtConcurrent::run([] {
        env::EnvDetector detector;
        return detector.detectLocal();
    }));
}

void SetupOrchestrator::onDetectFinished()
{
    QVector<env::CardResult> cards = m_detect->result();
    // libvirt 三项只取服务线程缓存：主线程调用 virConnectOpen 会与 worker 的
    // libvirt 全局锁互锁，导致主线程永久阻塞、窗口不绘制（V1 实测）。
    if (m_pending == Pending::Resume || m_pending == Pending::Repair)
        cards += libvirtCardsFromService();
    if (m_pending == Pending::Install) {
        if (cardState(cards, env::Card::Packages) == env::State::Green) {
            m_state.packagesDone = true;
            afterPackages(false);
        } else {
            beginResolve();
        }
    } else if (m_pending == Pending::Resume) {
        resumeDecide(cards);
    } else if (m_pending == Pending::Repair) {
        prepareRepair(cards);
    }
    m_pending = Pending::None;
}

env::State SetupOrchestrator::cardState(const QVector<env::CardResult> &cards, env::Card card)
{
    for (const env::CardResult &result : cards) {
        if (result.card == card)
            return result.state;
    }
    return env::State::Red;
}

QVector<env::CardResult> SetupOrchestrator::libvirtCardsFromService()
{
    QVector<env::CardResult> cards;
    const QString notConnected = QStringLiteral("libvirt 尚未连接");
    if (!m_libvirt || !m_libvirt->isConnected()) {
        cards << env::EnvDetector::libvirtd(false, notConnected);
        cards << env::CardResult{env::Card::DefaultNet, env::State::Red,
                                 env::Guidance::StartService, notConnected};
        cards << env::CardResult{env::Card::DefaultPool, env::State::Red,
                                 env::Guidance::StartService, notConnected};
        return cards;
    }

    cards << env::EnvDetector::libvirtd(true, QString());
    if (!m_libvirt->hasSnapshot()) {
        const QString waiting = QStringLiteral("等待 libvirt 快照");
        cards << env::CardResult{env::Card::DefaultNet, env::State::Yellow,
                                 env::Guidance::None, waiting};
        cards << env::CardResult{env::Card::DefaultPool, env::State::Yellow,
                                 env::Guidance::None, waiting};
        return cards;
    }

    const libvirtdata::Snapshot snapshot = m_libvirt->snapshot();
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

void SetupOrchestrator::beginResolve()
{
    if (!m_packageKit) {
        const QString message = QStringLiteral("PackageKit 不可用，无法安装组件。");
        if (m_repairing) {
            finishRepair(false, message);
            return;
        }
        emit errorOccurred(message);
        return;
    }
    m_phase = Phase::Resolve;
    m_resolvedIds.clear();
    // PackageKit Resolve 的 package_id 形如 name;version;arch;repo，InstallPackages 需要完整 id。
    if (!m_packageKit->beginTransaction(PackageKitService::Method::Resolve,
                                        env::EnvDetector::installSet())) {
        m_phase = Phase::Idle;
        const QString message = QStringLiteral("无法启动安装事务（PackageKit 忙）。");
        if (m_repairing) {
            finishRepair(false, message);
            return;
        }
        emit errorOccurred(message);
    }
}

void SetupOrchestrator::onPackage(const QString &packageId)
{
    if (m_phase != Phase::Resolve || packageId.isEmpty())
        return;
    const QString name = packageId.section(QLatin1Char(';'), 0, 0);
    for (const QString &id : m_resolvedIds) {
        if (id.section(QLatin1Char(';'), 0, 0) == name)
            return;
    }
    m_resolvedIds << packageId;
}

void SetupOrchestrator::onPackageFinished(int exitValue, const QString &detail)
{
    const auto exit = PackageKitService::Exit(exitValue);

    if (m_phase == Phase::Resolve) {
        if (exit != PackageKitService::Exit::Success || m_resolvedIds.isEmpty()) {
            m_phase = Phase::Idle;
            const QString message = detail.isEmpty()
                ? QStringLiteral("无法解析组件包，请检查软件源后重试。")
                : detail;
            if (m_repairing) {
                finishRepair(false, message);
                return;
            }
            m_state.lastError = message;
            persist();
            emit errorOccurred(message);
            return;
        }
        m_phase = Phase::Install;
        if (!m_packageKit->beginTransaction(PackageKitService::Method::InstallPackages,
                                            m_resolvedIds)) {
            m_phase = Phase::Idle;
            const QString message = QStringLiteral("无法启动安装事务（PackageKit 忙）。");
            if (m_repairing) {
                finishRepair(false, message);
                return;
            }
            emit errorOccurred(message);
        }
        return;
    }

    if (m_phase != Phase::Install)
        return;

    m_phase = Phase::Idle;
    if (exit == PackageKitService::Exit::Success
        || exit == PackageKitService::Exit::NeedRestart) {
        if (m_repairing) {
            ++m_repairIndex;
            startRepairStep();
            return;
        }
        m_state.packagesDone = true;
        const bool marker = QFileInfo::exists(QLatin1String(REBOOT_MARKER));
        afterPackages(exit == PackageKitService::Exit::NeedRestart || marker);
        return;
    }

    const QString message = exit == PackageKitService::Exit::Cancelled
        ? QStringLiteral("安装已取消。")
        : (detail.isEmpty() ? QStringLiteral("安装失败，请检查日志后重试。") : detail);
    if (m_repairing) {
        finishRepair(false, message);
        return;
    }
    m_state.lastError = message;
    persist();
    emit errorOccurred(message);
}

void SetupOrchestrator::afterPackages(bool rebootNeeded)
{
    const setup::StageDecision decision = setup::decideNext(
        setup::Stage::S1_Installing, true, rebootNeeded, false, false, false);
    setStage(decision.next);
    if (decision.next == setup::Stage::S2r_PendingReboot) {
        emit rebootRequired();
        return;
    }
    if (decision.next == setup::Stage::S3_AddingGroups)
        doAddGroups();
}

void SetupOrchestrator::doAddGroups()
{
    if (!m_helper) {
        emit errorOccurred(QStringLiteral("特权助手不可用，无法加入用户组。"));
        return;
    }
    if (m_user.isEmpty()) {
        emit errorOccurred(QStringLiteral("无法获取当前用户名。"));
        return;
    }
    m_phase = Phase::Groups;
    if (!m_helper->addGroups(m_user)) {
        m_phase = Phase::Idle;
        emit errorOccurred(QStringLiteral("另一个特权操作正在进行，请稍后重试。"));
    }
}

void SetupOrchestrator::onHelperFinished(int result, const QString &output, const QString &error)
{
    if (m_phase != Phase::Groups && m_phase != Phase::ServiceStart)
        return;

    const auto helperResult = HelperClient::Result(result);

    if (m_phase == Phase::Groups) {
        if (helperResult != HelperClient::Result::Success) {
            m_phase = Phase::Idle;
            const QString message = helperResult == HelperClient::Result::Cancelled
                ? (m_repairing ? QStringLiteral("授权已取消，可重新点击一键修复。")
                               : QStringLiteral("授权已取消，可重新点击一键安装继续。"))
                : (error.isEmpty() ? QStringLiteral("加入用户组失败。") : error);
            if (m_repairing) {
                finishRepair(false, message);
                return;
            }
            m_state.lastError = message;
            persist();
            emit errorOccurred(message);
            return;
        }
        m_phase = Phase::Idle;
        if (m_repairing) {
            m_repairNotes << QStringLiteral("已加入 libvirt/kvm 用户组：需注销并重新登录后权限才生效。");
            emit reloginRequired();
            ++m_repairIndex;
            startRepairStep();
            return;
        }
        m_state.groupsAdded = true;
        setStage(setup::Stage::S4_PendingRelogin);
        emit reloginRequired();
        return;
    }

    // ServiceStart：libvirtd 启动后稍等再配置网络/池。
    m_phase = Phase::Idle;
    if (helperResult != HelperClient::Result::Success) {
        const QString message = helperResult == HelperClient::Result::Cancelled
            ? QStringLiteral("授权已取消，无法启动 libvirtd。")
            : (error.isEmpty() ? QStringLiteral("启动 libvirtd 失败。") : error);
        if (m_repairing) {
            finishRepair(false, message);
            return;
        }
        m_state.lastError = message;
        persist();
        emit errorOccurred(message);
        return;
    }
    if (m_repairing) {
        ++m_repairIndex;
            QTimer::singleShot(1500, this, &SetupOrchestrator::startRepairStep);
        return;
    }
    QTimer::singleShot(1500, this, &SetupOrchestrator::doConfigureLibvirt);
}

void SetupOrchestrator::doStartService()
{
    if (!m_helper) {
        doConfigureLibvirt();
        return;
    }
    m_phase = Phase::ServiceStart;
    if (!m_helper->serviceCtl(QStringLiteral("start"))) {
        m_phase = Phase::Idle;
        doConfigureLibvirt();
    }
}

void SetupOrchestrator::continueS5()
{
    if (m_state.stage != setup::Stage::S5_ConfiguringLibvirt || m_phase != Phase::Idle)
        return;

    // 服务连接由专属线程建立，启动后需要短暂等待；此期间不做“起服务”误判。
    if (m_libvirt && !m_libvirt->isConnected()) {
        if (m_libvirtWaitTries < 40) {
            ++m_libvirtWaitTries;
            QTimer::singleShot(500, this, &SetupOrchestrator::continueS5);
            return;
        }
        doStartService();
        return;
    }

    // 仅当 libvirtd 本身不可用才启动服务；网络/池缺失直接交给服务线程补齐。
    const QVector<env::CardResult> cards = libvirtCardsFromService();
    if (cardState(cards, env::Card::Libvirtd) != env::State::Green) {
        doStartService();
        return;
    }
    doConfigureLibvirt();
}

void SetupOrchestrator::doConfigureLibvirt()
{
    if (!m_libvirt) {
        const QString message = QStringLiteral("libvirt 服务不可用，无法配置默认网络/存储池。");
        m_state.lastError = message;
        persist();
        emit errorOccurred(message);
        return;
    }
    // 交给服务专属线程执行：libvirt 的默认事件实现在既有 QThread 上下文里会卡死
    // （M2-B2 已记录），不能在 QtConcurrent 线程直接调用 vir*。
    m_phase = Phase::Configuring;
    m_configStep = 0;
    m_libvirt->ensureDefaultNetwork();
}

void SetupOrchestrator::onLibvirtOperationFinished(bool ok, const QString &message)
{
    if (m_repairing) {
        if (m_phase != Phase::Configuring)
            return;
        if (!ok) {
            finishRepair(false, message.isEmpty()
                                    ? QStringLiteral("修复默认网络/存储池失败。")
                                    : message);
            return;
        }
        ++m_repairIndex;
        startRepairStep();
        return;
    }

    if (m_phase != Phase::Configuring)
        return;

    if (!ok) {
        m_phase = Phase::Idle;
        const QString text = message.isEmpty()
            ? QStringLiteral("配置默认网络/存储池失败。")
            : message;
        m_state.lastError = text;
        persist();
        emit errorOccurred(text);
        return;
    }

    if (m_configStep == 0) {
        m_configStep = 1;
        m_libvirt->ensureDefaultPool();
        return;
    }

    m_phase = Phase::Idle;
    m_state.networkReady = true;
    m_state.poolReady = true;
    m_state.lastError.clear();
    setStage(setup::Stage::S6_Done);
    if (m_libvirt)
        m_libvirt->refresh();
    emit completed();
}

void SetupOrchestrator::resumeDecide(const QVector<env::CardResult> &cards)
{
    const bool packagesDone = cardState(cards, env::Card::Packages) == env::State::Green;
    const env::State groupState = cardState(cards, env::Card::Groups);
    const bool groupsOk = groupState == env::State::Green;
    const bool groupsAdded = groupsOk || groupState == env::State::Yellow;
    const bool libvirtOk = cardState(cards, env::Card::Libvirtd) == env::State::Green
                           && cardState(cards, env::Card::DefaultNet) == env::State::Green
                           && cardState(cards, env::Card::DefaultPool) == env::State::Green;
    const bool rebootNeeded = QFileInfo::exists(QLatin1String(REBOOT_MARKER));

    if (m_state.stage == setup::Stage::S2r_PendingReboot) {
        if (rebootNeeded) {
            emit rebootRequired();
            return;
        }
        if (!packagesDone) {   // 重启后组件仍未装好 → 重试安装
            beginResolve();
            return;
        }
    }

    const setup::StageDecision decision = setup::decideNext(
        m_state.stage, packagesDone, rebootNeeded, groupsAdded, groupsOk, libvirtOk);

    switch (decision.next) {
    case setup::Stage::S1_Installing:
        if (!packagesDone) {
            beginResolve();
            return;
        }
        break;
    case setup::Stage::S2r_PendingReboot:
        setStage(decision.next);
        emit rebootRequired();
        return;
    case setup::Stage::S3_AddingGroups:
        if (!groupsAdded) {
            setStage(decision.next);
            doAddGroups();
            return;
        }
        break;
    case setup::Stage::S4_PendingRelogin:
        setStage(decision.next);
        emit reloginRequired();
        return;
    case setup::Stage::S5_ConfiguringLibvirt:
        setStage(decision.next);
        m_libvirtWaitTries = 0;
        continueS5();
        return;
    case setup::Stage::S6_Done:
        m_state.networkReady = true;
        m_state.poolReady = true;
        m_state.lastError.clear();
        setStage(decision.next);
        emit completed();
        return;
    case setup::Stage::S0_NotInstalled:
        break;
    }
}

// ---- 一键修复（⑦c）----

void SetupOrchestrator::prepareRepair(const QVector<env::CardResult> &cards)
{
    if (!m_repairing)
        return;
    m_repairPlan = repair::orderPlan(repair::buildPlan(cards));
    m_repairIndex = 0;
    m_repairNotes.clear();
    emit repairStarted(m_repairPlan.size());
    startRepairStep();
}

void SetupOrchestrator::startRepairStep()
{
    m_phase = Phase::Idle;
    while (m_repairIndex < m_repairPlan.size()) {
        const repair::RepairStep step = m_repairPlan.at(m_repairIndex);
        if (!step.automatable) {
            m_repairNotes << QStringLiteral("%1（需手动处理）").arg(repair::actionTitle(step.action));
            ++m_repairIndex;
            continue;
        }

        emit repairProgress(m_repairIndex + 1, m_repairPlan.size(),
                            repair::actionTitle(step.action));

        switch (step.action) {
        case repair::Action::InstallPackages:
            beginResolve();
            return;

        case repair::Action::RepairPackages:
            // F4：RepairSystem 未在 V1 实测（PackageKit 不可激活），不得宣称一键修复，
            // 仅给出手动指引并继续后续可自动项。
            m_repairNotes << repair::repairSystemText(false);
            ++m_repairIndex;
            continue;

        case repair::Action::StartService:
            if (!m_helper) {
                m_repairNotes << QStringLiteral("特权助手不可用，无法启动 libvirtd。");
                ++m_repairIndex;
                continue;
            }
            m_phase = Phase::ServiceStart;
            if (!m_helper->serviceCtl(QStringLiteral("start"))) {
                m_phase = Phase::Idle;
                m_repairNotes << QStringLiteral("另一个特权操作正在进行，未能启动 libvirtd。");
                ++m_repairIndex;
                continue;
            }
            return;

        case repair::Action::AddGroups:
            if (!m_helper || m_user.isEmpty()) {
                m_repairNotes << QStringLiteral("无法获取特权助手或用户名，未能加入用户组。");
                ++m_repairIndex;
                continue;
            }
            m_phase = Phase::Groups;
            if (!m_helper->addGroups(m_user)) {
                m_phase = Phase::Idle;
                m_repairNotes << QStringLiteral("另一个特权操作正在进行，未能加入用户组。");
                ++m_repairIndex;
                continue;
            }
            return;

        case repair::Action::DefineNetwork:
        case repair::Action::DefinePool:
            if (!m_libvirt) {
                m_repairNotes << QStringLiteral("libvirt 服务不可用，未能补齐默认网络/存储池。");
                ++m_repairIndex;
                continue;
            }
            // 写操作在服务线程内自建连接（不依赖只读长连接），服务刚启动也可直接执行。
            m_phase = Phase::Configuring;
            if (step.action == repair::Action::DefineNetwork)
                m_libvirt->ensureDefaultNetwork();
            else
                m_libvirt->ensureDefaultPool();
            return;

        default:
            m_repairNotes << QStringLiteral("%1（需手动处理）").arg(repair::actionTitle(step.action));
            ++m_repairIndex;
            continue;
        }
    }

    finishRepair(true, repairSummary());
}

QString SetupOrchestrator::repairSummary() const
{
    int automatic = 0;
    for (const repair::RepairStep &step : m_repairPlan) {
        if (step.automatable)
            ++automatic;
    }
    if (automatic == 0 && m_repairNotes.isEmpty())
        return QStringLiteral("未发现需要修复的问题。");
    if (automatic == 0)
        return QStringLiteral("没有可自动修复的项，请按提示手动处理。");
    if (!m_repairNotes.isEmpty())
        return QStringLiteral("自动修复已完成 %1 项，另有需手动处理的项。").arg(automatic);
    return QStringLiteral("自动修复已完成 %1 项。").arg(automatic);
}

void SetupOrchestrator::finishRepair(bool ok, const QString &message)
{
    m_phase = Phase::Idle;
    m_repairing = false;
    if (ok && m_libvirt)
        m_libvirt->refresh();
    emit repairFinished(ok, message, m_repairNotes);
}
