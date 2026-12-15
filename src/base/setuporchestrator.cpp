#include "base/setuporchestrator.h"

#include "base/helperclient.h"
#include "base/appconfig.h"
#include "base/libvirtservice.h"
#include "base/libvirtwriter.h"
#include "base/packagekitservice.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QProcess>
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

// F2 降级：dpkg 检测常见 libvirt 客户端，避免卸载把它们一并废掉。
// 在后台线程执行，dpkg-query 缺失或超时按「未安装」处理。
bool consumerClientInstalled()
{
    const QStringList clients{QStringLiteral("virt-manager"), QStringLiteral("virt-viewer"),
                              QStringLiteral("gnome-boxes")};
    for (const QString &pkg : clients) {
        QProcess proc;
        proc.start(QStringLiteral("/usr/bin/dpkg-query"),
                   {QStringLiteral("-W"), QStringLiteral("-f=${db:Status-Status}"), pkg});
        if (!proc.waitForFinished(3000)) {
            proc.kill();
            proc.waitForFinished();
            continue;
        }
        if (proc.exitCode() == 0
            && QString::fromUtf8(proc.readAllStandardOutput()).trimmed()
                   == QLatin1String("installed"))
            return true;
    }
    return false;
}

// dpkg 实况校验：返回安装集里仍处于 installed 状态的包名。
// V1 实测：deepin 25 的 aptcc 后端事务日志为 success，但客户端可能收到 failed；
// 反向也可能出现部分失败，因此终态以 dpkg 实况为准，而不是只看事务退出码。
QStringList stillInstalledFromSet()
{
    QStringList left;
    for (const QString &pkg : env::EnvDetector::installSet()) {
        QProcess proc;
        proc.start(QStringLiteral("/usr/bin/dpkg-query"),
                   {QStringLiteral("-W"), QStringLiteral("-f=${db:Status-Status}"), pkg});
        if (!proc.waitForFinished(3000)) {
            proc.kill();
            proc.waitForFinished();
            left << pkg;   // 查询失败按「仍在」处理，避免误判成功
            continue;
        }
        if (QString::fromUtf8(proc.readAllStandardOutput()).trimmed()
                == QLatin1String("installed"))
            left << pkg;
    }
    return left;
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
                [this](const QString &id, uint info) { onPackage(id, info); });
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
                [this](uint code, const QString &message) {
                    // code==0 是 D-Bus/事务层失败（服务不可用、CreateTransaction 失败等）；
                    // 非 0 是事务内 ErrorCode，可能只是单包提示，不能据此改走 apt。
                    const bool serviceDown = (code == 0);
                    if (m_repairing) {
                        finishRepair(false, message);
                        return;
                    }
                    if (m_uninstalling) {
                        // 服务不可用发生在 Resolve 阶段（尚未动包）时改走 apt；
                        // 已在删除事务中则以失败收尾，避免状态不明。
                        if (serviceDown && m_phase == Phase::Resolve
                            && tryAptFallback(QStringLiteral("PackageKit 不可用")))
                            return;
                        finishUninstall(false, message);
                        return;
                    }
                    if (m_phase == Phase::Resolve) {
                        m_phase = Phase::Idle;
                        if (serviceDown
                            && tryAptFallback(QStringLiteral("PackageKit 不可用")))
                            return;
                        m_state.lastError = message;
                        persist();
                        emit errorOccurred(message);
                    } else if (m_phase == Phase::Install) {
                        // 事务中途失败：先释放 busy，用户可重试或改走修复。
                        m_phase = Phase::Idle;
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

    m_consumerWatch = new QFutureWatcher<bool>(this);
    connect(m_consumerWatch, &QFutureWatcher<bool>::finished,
            this, &SetupOrchestrator::continuePrecheck);

    if (m_libvirt) {
        connect(m_libvirt, &LibvirtService::poolsReady, this,
                [this](const QVector<libvirtdata::PoolDetail> &pools) {
                    if (m_precheckStep != PrecheckStep::Pools)
                        return;
                    for (const libvirtdata::PoolDetail &pool : pools) {
                        if (pool.name != QLatin1String("default"))
                            continue;
                        m_precheck.defaultPoolPath = pool.path;
                        // 目录型条目（池目录内的子目录）不参与删除，也不计入可删卷数：
                        // 彻底删除只删文件卷，绝不递归删池目录（V1 实测 m1sub/ 会顶住删除）。
                        qint64 total = 0;
                        int count = 0;
                        for (const libvirtdata::PoolVolumeInfo &volume : pool.volumes) {
                            if (QFileInfo(volume.path).isDir())
                                continue;
                            ++count;
                            total += volume.capacityGiB;
                        }
                        m_precheck.volumeCount = count;
                        m_precheck.volumeGiB = total;
                    }
                    finishPrecheck();
                });
    }
}

SetupOrchestrator::~SetupOrchestrator() = default;

bool SetupOrchestrator::busy() const
{
    return m_repairing || m_uninstalling || m_precheckStep != PrecheckStep::None
           || setup::stageActive(m_state.stage) || m_phase != Phase::Idle;
}

bool SetupOrchestrator::inProgress() const
{
    return m_repairing || m_uninstalling || m_precheckStep != PrecheckStep::None
           || m_phase != Phase::Idle;
}

void SetupOrchestrator::beginInstall()
{
    if (busy())
        return;
    m_state.lastError.clear();
    m_state.packagesDone = false;
    m_state.groupsAdded = false;
    m_libvirtWaitTries = 0;
    m_aptTried = false;
    m_configNote.clear();
    setStage(setup::Stage::S1_Installing);
    // 立即给一条忙碌进度：从切到 S1 到第一个 PackageKit 百分比之间有一段
    // 检测依赖的静默期，没有这条信号 UI 进度条静止、观感像"卡住"。
    emit progressChanged(-1, QStringLiteral("正在检查环境并准备安装组件…"));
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
    m_aptTried = false;
    startDetect(Pending::Repair);
}

void SetupOrchestrator::beginRepairPackages()
{
    // M1-⑩：V1 实测通过后开放的单动作入口；不重跑九卡检测，直接执行 RepairSystem。
    if (busy() || m_detect->isRunning()) {
        emit repairFinished(false, QStringLiteral("正在检测或执行其他操作，请稍后再试。"),
                            QStringList());
        return;
    }
    m_repairing = true;
    m_repairPlan.clear();
    m_repairPlan << repair::RepairStep{env::Card::Packages, repair::Action::RepairPackages, true};
    m_repairIndex = 0;
    m_repairNotes.clear();
    m_repairPkgDetail.clear();
    m_aptTried = false;
    emit repairStarted(m_repairPlan.size());
    startRepairStep();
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
    if ((m_phase == Phase::Groups || m_phase == Phase::Prefetch)
        && m_helper && m_helper->isRunning())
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
    } else if (m_pending == Pending::RepairVerify) {
        // RepairSystem 事务退出码不可靠（aptcc 常返回非 0），以 Packages 卡实况判定。
        const bool fixed = cardState(cards, env::Card::Packages) == env::State::Green;
        if (fixed) {
            m_repairNotes << repair::repairSystemText(true);
        } else {
            QString note = repair::repairSystemText(false);
            if (!m_repairPkgDetail.isEmpty())
                note = QStringLiteral("包系统修复未完成：%1\n%2").arg(m_repairPkgDetail, note);
            m_repairNotes << note;
        }
        ++m_repairIndex;
        startRepairStep();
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
    // 解析依赖阶段无百分比：给一条忙碌进度，避免进度条静止被误判为卡住。
    emit progressChanged(-1, QStringLiteral("正在解析组件依赖…"));
    if (!m_packageKit) {
        if (tryAptFallback(QStringLiteral("PackageKit 不可用")))
            return;
        const QString message = QStringLiteral("PackageKit 不可用，且 apt 兜底不可用，无法安装组件。");
        if (m_repairing) {
            finishRepair(false, message);
            return;
        }
        if (m_uninstalling) {
            finishUninstall(false, QStringLiteral("PackageKit 不可用，且 apt 兜底不可用，无法卸载组件。"));
            return;
        }
        emit errorOccurred(message);
        return;
    }
    m_phase = Phase::Resolve;
    m_resolvedIds.clear();
    // PackageKit Resolve 的 package_id 形如 name;version;arch;repo，Install/RemovePackages 需要完整 id。
    if (!m_packageKit->beginTransaction(PackageKitService::Method::Resolve,
                                        env::EnvDetector::installSet())) {
        m_phase = Phase::Idle;
        const QString message = QStringLiteral("无法启动安装事务（PackageKit 忙）。");
        if (m_repairing) {
            finishRepair(false, message);
            return;
        }
        if (m_uninstalling) {
            finishUninstall(false, QStringLiteral("无法启动卸载事务（PackageKit 忙）。"));
            return;
        }
        emit errorOccurred(message);
    }
}

bool SetupOrchestrator::tryAptFallback(const QString &reason)
{
    // 只在本轮尚未兜底、且 helper 可用时触发；一键修复的 RepairSystem 不纳入本期兜底。
    if (m_aptTried || m_repairing || !m_helper)
        return false;
    m_aptTried = true;
    m_aptInstalling = !m_uninstalling;
    m_phase = Phase::AptPackages;
    if (!m_uninstalling) {
        // 卸载进度由 uninstallProgress 驱动，这里只给安装流程补充来源说明。
        emit progressChanged(-1, QStringLiteral("%1，改用 apt 兜底").arg(reason));
    }
    if (!m_helper->aptPackages(m_aptInstalling, {})) {
        m_phase = Phase::Idle;
        return false;
    }
    return true;
}

bool SetupOrchestrator::prefetchPackages(const QStringList &packages)
{
    // M1-⑯：best-effort。未发起（未开启下载加速/无 helper/已尝试过同批包）时返回 false，调用方直接开事务。
    if (!AppConfig::downloadAccelerateEnabled()) {
        return false;
    }
    if (!m_helper || packages.isEmpty() || m_prefetchedPackages == packages)
        return false;
    m_prefetchedPackages = packages;   // 同一批包只尝试一次，失败也不重试
    m_phase = Phase::Prefetch;
    emit progressChanged(-1, QStringLiteral("正在预取安装包…"));
    if (!m_helper->aptPrefetch(packages)) {
        m_phase = Phase::Idle;
        return false;
    }
    return true;
}

void SetupOrchestrator::startInstallTransaction()
{
    m_phase = Phase::Install;
    if (m_packageKit->beginTransaction(PackageKitService::Method::InstallPackages, m_resolvedIds))
        return;
    m_phase = Phase::Idle;
    const QString message = QStringLiteral("无法启动安装事务（PackageKit 忙）。");
    if (m_repairing) {
        finishRepair(false, message);
        return;
    }
    emit errorOccurred(message);
}

void SetupOrchestrator::onPackage(const QString &packageId, uint info)
{
    if (m_phase != Phase::Resolve || packageId.isEmpty())
        return;
    // PkInfoEnum：installed=1，available=2。Resolve 会同时返回本机架构与 i386 候选，
    // 若按包名去重会保留首个 i386 结果，把未安装的 i386 包塞进 RemovePackages 导致事务失败（V1 实测）。
    const QStringList parts = packageId.split(QLatin1Char(';'));
    if (parts.size() >= 3 && parts.at(2) == QLatin1String("i386"))
        return;
    const bool installed = (info == 1);
    if (m_uninstalling != installed)   // 卸载只取已安装；安装只取待安装候选
        return;
    if (!m_resolvedIds.contains(packageId))
        m_resolvedIds << packageId;
}

void SetupOrchestrator::onPackageFinished(int exitValue, const QString &detail)
{
    const auto exit = PackageKitService::Exit(exitValue);

    if (m_phase == Phase::RepairPackages) {
        // M1-⑩：事务结束后重新本地检测，Packages 卡转绿才算修复成功。
        m_phase = Phase::Idle;
        m_repairPkgDetail = detail;
        startDetect(Pending::RepairVerify);
        return;
    }

    if (m_phase == Phase::UninstallPackages) {
        m_phase = Phase::Idle;
        if (exit == PackageKitService::Exit::Success
            || exit == PackageKitService::Exit::NeedRestart) {
            ++m_uninstallIndex;
            startUninstallStep();
        } else {
            // 事务退出码与实况不符时以 dpkg 为准：全部移除即视为成功，避免谎报失败。
            const QStringList left = stillInstalledFromSet();
            qWarning("uninstall packages exit=%d left=%d detail=%s",
                     int(exit), int(left.size()), qPrintable(detail));
            if (left.isEmpty()) {
                m_uninstallNotes << QStringLiteral(
                    "PackageKit 事务返回异常，但 dpkg 校验显示组件已移除，按成功继续。");
                ++m_uninstallIndex;
                startUninstallStep();
                return;
            }
            const QString message = exit == PackageKitService::Exit::Cancelled
                ? QStringLiteral("卸载已取消。")
                : (detail.isEmpty()
                       ? QStringLiteral("卸载组件失败，以下包仍处于安装状态：%1")
                             .arg(left.join(QStringLiteral("、")))
                       : detail);
            finishUninstall(false, message);
        }
        return;
    }

    if (m_phase == Phase::Resolve) {
        // 判定依据是「解析到多少包」而不是事务退出码：deepin 25 的 PackageKit(aptcc)
        // 在 Resolve 末尾常以 failed 结束，但 Package 信号已完整送达（V1 实测）。
        // 只要解析到包就继续；完全解析不到才视为失败，避免误报「无法解析」。
        if (m_resolvedIds.isEmpty()) {
            m_phase = Phase::Idle;
            // PackageKit 解析不到任何包：可能是软件源/后端异常，先尝试 apt 兜底，
            // 仍不行再按原逻辑报错。
            if (!m_repairing && tryAptFallback(QStringLiteral("PackageKit 无法解析组件包")))
                return;
            const QString message = detail.isEmpty()
                ? QStringLiteral("无法解析组件包，请检查软件源后重试。")
                : detail;
            if (m_repairing) {
                finishRepair(false, message);
                return;
            }
            if (m_uninstalling) {
                finishUninstall(false, message);
                return;
            }
            m_state.lastError = message;
            persist();
            emit errorOccurred(message);
            return;
        }
        // 卸载也复用 Resolve：RemovePackages 同样需要完整 package_id。
        if (m_uninstalling) {
            m_phase = Phase::UninstallPackages;
            if (!m_packageKit->beginTransaction(PackageKitService::Method::RemovePackages,
                                                m_resolvedIds)) {
                m_phase = Phase::Idle;
                finishUninstall(false, QStringLiteral("无法启动卸载事务（PackageKit 忙）。"));
            }
            return;
        }
        // M1-⑯：安装事务前先 best-effort 预取 deb；helper 完成后由 onHelperFinished 续开事务。
        if (prefetchPackages(env::EnvDetector::installSet()))
            return;
        startInstallTransaction();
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

    // 同上：事务退出码不可靠时以 dpkg 实况为准（安装集全部就位即视为成功）。
    if (exit != PackageKitService::Exit::Cancelled
        && stillInstalledFromSet().size() == env::EnvDetector::installSet().size()) {
        qWarning("install packages exit=%d, but dpkg shows all installed", int(exit));
        if (m_repairing) {
            ++m_repairIndex;
            startRepairStep();
            return;
        }
        m_state.packagesDone = true;
        afterPackages(exit == PackageKitService::Exit::NeedRestart
                      || QFileInfo::exists(QLatin1String(REBOOT_MARKER)));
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
    emit progressChanged(-1, QStringLiteral("正在加入 libvirt / kvm 用户组（可能需要授权）…"));
    if (!m_helper->addGroups(m_user)) {
        m_phase = Phase::Idle;
        emit errorOccurred(QStringLiteral("另一个特权操作正在进行，请稍后重试。"));
    }
}

void SetupOrchestrator::onHelperFinished(int result, const QString &output, const QString &error)
{
    const auto helperResult = HelperClient::Result(result);

    // M1-⑯：预取结果不影响安装——失败仅告警，继续发起 PackageKit 安装事务。
    if (m_phase == Phase::Prefetch) {
        m_phase = Phase::Idle;
        if (helperResult != HelperClient::Result::Success) {
            qWarning("apt prefetch skipped/failed (result=%d): %s", result,
                     qPrintable(error.trimmed()));
        }
        startInstallTransaction();
        return;
    }

    // ⑦d 预检：只读枚举其他 libvirt 连接。
    if (m_precheckStep == PrecheckStep::Clients) {
        if (helperResult == HelperClient::Result::Success) {
            bool ok = false;
            const int count = output.trimmed().toInt(&ok);
            m_precheck.consumers.activeNonSelfConnections = ok ? count : 0;
            if (!ok)
                m_consumerCheckFailed = true;
        } else {
            // 取消/失败：无法确认是否有其他客户端，保守按“有消费者”处理。
            m_precheck.consumers.activeNonSelfConnections = 1;
            m_consumerCheckFailed = true;
        }
        m_precheckStep = PrecheckStep::Pools;
        if (m_libvirt && m_libvirt->isConnected()) {
            m_libvirt->requestPools();
            QTimer::singleShot(3000, this, [this] {
                if (m_precheckStep == PrecheckStep::Pools)
                    finishPrecheck();
            });
        } else {
            finishPrecheck();
        }
        return;
    }

    // apt 兜底（PackageKit 不可用）：安装或卸载，终态同样以 dpkg 实况判定。
    if (m_phase == Phase::AptPackages) {
        m_phase = Phase::Idle;
        const bool installing = m_aptInstalling;
        if (helperResult != HelperClient::Result::Success) {
            const QString message = helperResult == HelperClient::Result::Cancelled
                ? QStringLiteral("授权已取消，可重新点击重试。")
                : (error.isEmpty() ? QStringLiteral("apt 执行失败。") : error);
            if (m_uninstalling) {
                finishUninstall(false, message);
                return;
            }
            if (m_repairing) {
                finishRepair(false, message);
                return;
            }
            m_state.lastError = message;
            persist();
            emit errorOccurred(message);
            return;
        }
        const QStringList left = stillInstalledFromSet();
        QStringList missing;
        for (const QString &pkg : env::EnvDetector::installSet()) {
            if (!left.contains(pkg))
                missing << pkg;
        }
        if (installing && !missing.isEmpty()) {
            const QString message = QStringLiteral("apt 安装后仍缺少组件包：%1")
                                        .arg(missing.join(QStringLiteral("、")));
            m_state.lastError = message;
            persist();
            emit errorOccurred(message);
            return;
        }
        if (!installing && !left.isEmpty()) {
            const QString message = QStringLiteral("apt 卸载后仍有组件包安装：%1")
                                        .arg(left.join(QStringLiteral("、")));
            finishUninstall(false, message);
            return;
        }
        if (installing) {
            if (m_repairing) {
                ++m_repairIndex;
                startRepairStep();
                return;
            }
            m_state.packagesDone = true;
            afterPackages(QFileInfo::exists(QLatin1String(REBOOT_MARKER)));
            return;
        }
        m_uninstallNotes << QStringLiteral("PackageKit 不可用，组件已通过 apt 卸载。");
        ++m_uninstallIndex;
        startUninstallStep();
        return;
    }

    // ⑦d 执行：停/禁用服务、移组、清配置。
    if (m_uninstalling) {
        if (m_phase != Phase::UninstallHelper)
            return;
        m_phase = Phase::Idle;
        if (helperResult != HelperClient::Result::Success) {
            if (helperResult == HelperClient::Result::Cancelled) {
                finishUninstall(false, QStringLiteral("授权已取消，可重新点击一键卸载。"));
                return;
            }
            // 组本就不存在时 gpasswd 会失败（中英文两套文案），不应视为卸载失败。
            if (error.contains(QLatin1String("not a member"))
                || (error.contains(QStringLiteral("不是"))
                    && error.contains(QStringLiteral("成员")))) {
                m_uninstallNotes << QStringLiteral("用户本不在该组，已跳过。");
                ++m_uninstallIndex;
                startUninstallStep();
                return;
            }
            finishUninstall(false, error.isEmpty() ? QStringLiteral("卸载步骤失败。") : error);
            return;
        }
        ++m_uninstallIndex;
        startUninstallStep();
        return;
    }

    if (m_phase != Phase::Groups && m_phase != Phase::ServiceStart)
        return;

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
            m_repairNotes << QStringLiteral("已加入 libvirt/kvm 用户组：需重启系统后权限才生效。");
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
    emit progressChanged(-1, QStringLiteral("正在配置默认网络与存储池…"));
    m_libvirt->ensureDefaultNetwork();
}

void SetupOrchestrator::onLibvirtOperationFinished(bool ok, const QString &message)
{
    if (m_uninstalling) {
        if (!ok) {
            finishUninstall(false, message.isEmpty()
                                       ? QStringLiteral("删除 default 池内卷失败。")
                                       : message);
            return;
        }
        ++m_uninstallIndex;
        startUninstallStep();
        return;
    }

    if (m_repairing) {
        if (m_phase != Phase::Configuring)
            return;
        if (!ok) {
            finishRepair(false, message.isEmpty()
                                    ? QStringLiteral("修复默认网络/存储池失败。")
                                    : message);
            return;
        }
        if (!message.isEmpty() && message != QLatin1String("默认网络已就绪")
            && message != QLatin1String("默认存储池已就绪"))
            m_repairNotes << message;   // 例如网段冲突改用备用网段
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
        if (!message.isEmpty() && message != QLatin1String("默认网络已就绪"))
            m_configNote = message;   // 网段冲突说明，成功后随阶段文案展示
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
    if (!m_configNote.isEmpty()) {
        emit setupNotice(m_configNote);
        m_configNote.clear();
    }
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
            // M1-⑩：V1 半配置实测通过，实际调用 PackageKit RepairSystem。
            if (!m_packageKit) {
                m_repairNotes << repair::repairSystemText(false);
                ++m_repairIndex;
                continue;
            }
            m_phase = Phase::RepairPackages;
            if (!m_packageKit->beginTransaction(PackageKitService::Method::RepairSystem)) {
                m_phase = Phase::Idle;
                m_repairNotes << QStringLiteral("无法启动包系统修复事务（PackageKit 忙）。");
                ++m_repairIndex;
                continue;
            }
            return;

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

// ---- 一键卸载（⑦d）----

void SetupOrchestrator::requestUninstallPrecheck()
{
    if (busy() || m_precheckStep != PrecheckStep::None)
        return;
    m_precheck = repair::UninstallPrecheck{};
    m_consumerCheckFailed = false;

    // 运行域与池路径取自只读快照（主线程缓存，不直接调 libvirt）。
    if (m_libvirt && m_libvirt->hasSnapshot()) {
        const libvirtdata::Snapshot snap = m_libvirt->snapshot();
        for (const libvirtdata::DomainInfo &domain : snap.domains) {
            if (domain.state == vmstate::PowerState::Running
                || domain.state == vmstate::PowerState::Paused
                || domain.state == vmstate::PowerState::Pmsuspended)
                m_precheck.runningDomains << domain.name;
        }
        for (const libvirtdata::PoolInfo &pool : snap.pools) {
            if (pool.name == QLatin1String("default"))
                m_precheck.defaultPoolPath = pool.path;
        }
        m_precheck.libvirtAvailable = true;
    } else {
        m_precheck.libvirtAvailable = false;
    }

    m_precheckStep = PrecheckStep::Packages;
    m_consumerWatch->setFuture(QtConcurrent::run(consumerClientInstalled));
}

void SetupOrchestrator::continuePrecheck()
{
    if (m_precheckStep != PrecheckStep::Packages)
        return;
    m_precheck.consumers.virtManagerInstalled = m_consumerWatch->result();

    m_precheckStep = PrecheckStep::Clients;
    if (m_helper && !m_helper->isRunning()
        && m_helper->listLibvirtClients(static_cast<int>(::getpid())))
        return;   // 结果由 onHelperFinished 继续

    m_precheckStep = PrecheckStep::Pools;
    if (m_libvirt && m_libvirt->isConnected()) {
        m_libvirt->requestPools();
        QTimer::singleShot(3000, this, [this] {
            if (m_precheckStep == PrecheckStep::Pools)
                finishPrecheck();
        });
    } else {
        finishPrecheck();
    }
}

void SetupOrchestrator::finishPrecheck()
{
    m_precheckStep = PrecheckStep::None;
    m_precheck.decision = repair::decideUnload(m_precheck.consumers);
    if (m_consumerCheckFailed) {
        m_precheck.decision.explain +=
            QStringLiteral("（其他 libvirt 连接未能枚举，已按保守策略保留服务与组）");
    }
    m_consumerCheckFailed = false;
    emit uninstallPrecheckReady(m_precheck);
}

void SetupOrchestrator::beginUninstall(const repair::UninstallOptions &options)
{
    if (busy())
        return;
    m_uninstallOptions = options;
    m_unloadDecision = m_precheck.decision;
    m_uninstallSteps = repair::uninstallSteps(m_unloadDecision, options);
    m_uninstallIndex = 0;
    m_uninstallNotes.clear();
    m_aptTried = false;
    m_uninstalling = true;

    if (!m_unloadDecision.removePackages) {
        m_uninstallNotes << m_unloadDecision.explain;
    } else if (!options.deleteData) {
        m_uninstallNotes << QStringLiteral("已保留虚拟机定义与 default 池内磁盘（池目录未改动）。");
    }

    emit uninstallStarted(m_uninstallSteps.size());
    startUninstallStep();
}

void SetupOrchestrator::startUninstallStep()
{
    m_phase = Phase::Idle;
    while (m_uninstallIndex < m_uninstallSteps.size()) {
        const repair::UninstallAction action = m_uninstallSteps.at(m_uninstallIndex);
        emit uninstallProgress(m_uninstallIndex + 1, m_uninstallSteps.size(),
                               repair::uninstallActionTitle(action));

        switch (action) {
        case repair::UninstallAction::DeleteVolumes:
            if (!m_libvirt) {
                m_uninstallNotes << QStringLiteral("libvirt 不可用，未删除池内卷。");
                ++m_uninstallIndex;
                continue;
            }
            // 仅删 default 池内卷 + 池定义；池目录与其它池不受影响（libvirtwriter 不递归删目录）。
            m_phase = Phase::Configuring;
            m_libvirt->deletePool(QStringLiteral("default"), true);
            return;

        case repair::UninstallAction::StopService:
        case repair::UninstallAction::DisableService:
        case repair::UninstallAction::RemoveGroupLibvirt:
        case repair::UninstallAction::RemoveGroupKvm:
        case repair::UninstallAction::PurgeConfig: {
            if (!m_helper) {
                m_uninstallNotes << QStringLiteral("特权助手不可用，跳过：%1。")
                                        .arg(repair::uninstallActionTitle(action));
                ++m_uninstallIndex;
                continue;
            }
            bool started = false;
            if (action == repair::UninstallAction::StopService) {
                started = m_helper->serviceCtl(QStringLiteral("stop"));
            } else if (action == repair::UninstallAction::DisableService) {
                started = m_helper->serviceCtl(QStringLiteral("disable"));
            } else if (action == repair::UninstallAction::RemoveGroupLibvirt) {
                started = !m_user.isEmpty()
                          && m_helper->removeGroups(m_user, QStringLiteral("libvirt"));
            } else if (action == repair::UninstallAction::RemoveGroupKvm) {
                started = !m_user.isEmpty()
                          && m_helper->removeGroups(m_user, QStringLiteral("kvm"));
            } else {
                started = m_helper->purgeLibvirtConfig();
            }
            if (!started) {
                m_uninstallNotes << QStringLiteral("另一个特权操作正在进行，跳过：%1。")
                                        .arg(repair::uninstallActionTitle(action));
                ++m_uninstallIndex;
                continue;
            }
            m_phase = Phase::UninstallHelper;
            return;
        }

        case repair::UninstallAction::RemovePackages:
            if (!m_packageKit) {
                // 兜底：helper 侧 apt remove（仅固定安装集），成功后由 AptPackages 分支续跑。
                if (tryAptFallback(QStringLiteral("PackageKit 不可用")))
                    return;
                m_uninstallNotes << QStringLiteral("PackageKit 不可用，未移除组件。");
                ++m_uninstallIndex;
                continue;
            }
            // RemovePackages 需要完整 package_id：复用 Resolve（onPackageFinished 会转 RemovePackages）。
            beginResolve();
            return;
        }
    }
    finishUninstall(true, uninstallSummary());
}

QString SetupOrchestrator::uninstallSummary() const
{
    if (!m_unloadDecision.removePackages)
        return QStringLiteral("已清理本应用安装状态；检测到其他消费者，libvirt 组件与服务保持不变。");
    return QStringLiteral("环境卸载完成。");
}

void SetupOrchestrator::finishUninstall(bool ok, const QString &message)
{
    m_phase = Phase::Idle;
    m_uninstalling = false;

    if (!ok) {
        emit uninstallFinished(false, message, m_uninstallNotes);
        return;
    }

    if (m_uninstallOptions.deleteData) {
        m_uninstallNotes << QStringLiteral(
                                "已删除 default 池内 %1 个卷（约 %2 GiB）；池目录与其它存储池未改动。")
                                .arg(m_precheck.volumeCount)
                                .arg(m_precheck.volumeGiB);
    }

    // 清理安装状态（无论是否有消费者）：回到 S0。
    setup::SetupState cleared;
    cleared.stage = setup::Stage::S0_NotInstalled;
    cleared.appVersion = QCoreApplication::applicationVersion();
    m_state = cleared;
    persist();

    if (m_libvirt)
        m_libvirt->refresh();
    emit stageChanged(m_state.stage, setup::stageTitle(m_state.stage));
    emit uninstallFinished(true, message, m_uninstallNotes);
}
