#include "packagekitservice.h"

#include <QDBusConnection>
#include <QDBusError>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDebug>
#include <QFileInfo>
#include <QSet>
#include <QTimer>

#include "envdetector.h"

// 接口签名权威来源（2026-11-22 本机实证）：
//   /usr/share/dbus-1/interfaces/org.freedesktop.PackageKit.xml
//   /usr/share/dbus-1/interfaces/org.freedesktop.PackageKit.Transaction.xml
// 与方案 §4.3 文字的差异（以实现为准，已记入 M1-② 验证记录）：
//   - 方案写 ResolvePackages；真实 Transaction 方法名为 Resolve。
//   - 方案写 RemovePackages 三参；真实为四参 (t flags, as ids, b allow_deps, b autoremove)。
//     第三参是 allow_deps（允许连带删除依赖），第四参才是 autoremove（嵌入式精简）；本应用用
//     allow_deps=false、autoremove=调用方意图，避免误开激进删依赖。
//   - 方案写 RestartRequired 信号；真实 Transaction 信号为 RequireRestart(u type, s package_id)，
//     主接口另有 RestartSchedule()。重启判定 = RequireRestart 信号 或 /var/run/reboot-required 存在。
//   - 进度：Transaction 无 PropertyChanged 信号（Percentage 是只读属性）。包级进度用
//     ItemProgress(s id, u status, u percentage)；101 表示无法计算 → indeterminate（C7）。
//   - 错误码数值不硬编码：PackageKit 错误枚举无本机头文件可查，按方案 B13「未映射原文折叠展示」，
//     只按 detail 关键词识别忙/锁（T-16 不抢锁），其余原样交给 UI 折叠展示，避免臆造数值。

namespace {

constexpr char PK_SERVICE[] = "org.freedesktop.PackageKit";
constexpr char PK_PATH[] = "/org/freedesktop/PackageKit";
constexpr char PK_IFACE[] = "org.freedesktop.PackageKit";
constexpr char PK_TX_IFACE[] = "org.freedesktop.PackageKit.Transaction";
constexpr char REBOOT_MARKER[] = "/var/run/reboot-required";

// PackageKit PkExitEnum（公开稳定枚举）：unknown=0, success=1, failed=2,
// cancelled=3, key-required=4, eula-required=5, need-reboot=6。
// 注意：旧实现整体错位（success=0），会把成功事务判为失败（M1-⑫ 实测）。
constexpr uint PK_EXIT_SUCCESS = 1;
constexpr uint PK_EXIT_FAILED = 2;
constexpr uint PK_EXIT_CANCELLED = 3;
constexpr uint PK_EXIT_NEED_REBOOT = 6;

bool containsAny(const QString &text, const QStringList &keywords)
{
    for (const QString &kw : keywords) {
        if (!kw.isEmpty() && text.contains(kw, Qt::CaseInsensitive))
            return true;
    }
    return false;
}

// 只取 apt 的错误行（E: 前缀）。W: 告警/普通输出不代表事务失败：
// 例如 "W: Not using locking for read only lock file /var/lib/dpkg/lock-frontend"
// 会被旧的关键字 lock 误判成「系统忙」，掩盖真实的 404 缺包错误。
QStringList aptErrorLines(const QString &detail)
{
    QStringList errors;
    const QStringList lines = detail.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QStringLiteral("E:")))
            errors << trimmed;
    }
    return errors;
}

} // namespace

class PackageKitService::Private
{
public:
    QDBusInterface *tx = nullptr;   // 当前事务对象；成功后由调用方持有直到 finished
    QString txPath;                 // 当前事务对象路径；空 = 无有效事务（已结束/已超时）
    bool busy = false;
    bool sawRequireRestart = false;
    Method method = Method::InstallPackages;
    QTimer *watchdog = nullptr;      // 事务看门狗：守护进程崩溃不发 Finished 时兜底释放 busy
};

int PackageKitService::transactionTimeoutMs()
{
    // 默认保留 10 分钟上限，兼容既有调用与测试。
    return transactionTimeoutMs(Method::InstallPackages);
}

int PackageKitService::transactionTimeoutMs(Method method)
{
    switch (method) {
    case Method::Resolve:
    case Method::GetUpdates:
        return 60000;
    case Method::InstallPackages:
    case Method::RemovePackages:
    case Method::UpdatePackages:
    case Method::RepairSystem:
    default:
        return 600000;
    }
}

bool PackageKitService::isSignalForTransaction(const QString &currentTxPath, const QString &signalPath)
{
    return !currentTxPath.isEmpty() && signalPath == currentTxPath;
}

void PackageKitService::cleanupTransaction()
{
    // 断开旧路径上的全部事务信号：即使守护进程稍后补发 Finished，也不会再进入 onTxSignal。
    if (!d->txPath.isEmpty()) {
        QDBusConnection bus = QDBusConnection::systemBus();
        const char *signalNames[] = {"ItemProgress", "Package", "Details", "ErrorCode",
                                     "Finished", "RequireRestart"};
        for (const char *sig : signalNames) {
            bus.disconnect(QLatin1String(PK_SERVICE), d->txPath, QLatin1String(PK_TX_IFACE),
                           QLatin1String(sig), this, SLOT(onTxSignal(QDBusMessage)));
        }
    }
    d->txPath.clear();
    delete d->tx;
    d->tx = nullptr;
}

PackageKitService::PackageKitService(QObject *parent)
    : QObject(parent)
    , d(new Private())
{
    d->watchdog = new QTimer(this);
    d->watchdog->setSingleShot(true);
    connect(d->watchdog, &QTimer::timeout, this, &PackageKitService::onWatchdogTimeout);
}

PackageKitService::~PackageKitService()
{
    delete d;
}

QString PackageKitService::methodName(Method method)
{
    switch (method) {
    case Method::InstallPackages: return QStringLiteral("InstallPackages");
    case Method::RemovePackages:  return QStringLiteral("RemovePackages");
    case Method::UpdatePackages:  return QStringLiteral("UpdatePackages");
    case Method::GetUpdates:      return QStringLiteral("GetUpdates");
    case Method::Resolve:         return QStringLiteral("Resolve");
    case Method::RepairSystem:    return QStringLiteral("RepairSystem");
    }
    return QString();
}

PackageKitService::Progress PackageKitService::progressFromPercentage(int raw, const QString &packageName)
{
    Progress p;
    // 归一到 UI 约定：-1 = indeterminate（C7）。raw<0 或 >100（PackageKit 用 101 表示无法计算）都归一为 -1。
    p.percentage = isIndeterminate(raw) ? -1 : raw;
    p.packageName = packageName;
    return p;
}

bool PackageKitService::isIndeterminate(int rawPercentage)
{
    // PackageKit XML：percentage=101 表示后端无法计算完成度；-1 是 UI indeterminate 约定。
    return rawPercentage < 0 || rawPercentage > 100;
}

bool PackageKitService::isBusyError(uint /*errorCode*/, const QString &detail)
{
    // T-16：apt 锁占用 / PackageKit 忙 → 友好提示稍后重试，不抢锁不删锁。
    // 只看 apt 的 E: 错误行：W: 告警（如 "Not using locking for read only lock file"）
    // 与包名（如 qemu-block-extra）都不是忙；没有 E: 行一律判为非忙，
    // 避免把「仓库 404 缺包」误报成「系统正在安装更新」。
    const QStringList errors = aptErrorLines(detail);
    if (errors.isEmpty())
        return false;

    // 明确的忙碌短语白名单（大小写不敏感），不再用裸关键字 lock/busy。
    static const QStringList phrases{
        QStringLiteral("could not get lock"),
        QStringLiteral("unable to acquire the dpkg frontend lock"),
        QStringLiteral("dpkg frontend lock"),
        QStringLiteral("is another process using it"),
        QStringLiteral("dpkg was interrupted"),
        QStringLiteral("无法获得锁"),
        QStringLiteral("dpkg 前端锁"),
        QStringLiteral("transaction in progress"),
        QStringLiteral("another transaction is in progress"),
    };
    for (const QString &line : errors) {
        if (containsAny(line, phrases))
            return true;
    }
    return false;
}

bool PackageKitService::isAuthorizationDenied(const QString &detail)
{
    // M1-⑬：polkit 关闭授权框/拒绝授权时，PackageKit 以错误详情返回（并非事务失败）。
    // 与错误码数值解耦，仅按 detail 关键词识别，避免臆造 PkErrorEnum 数值。
    static const QStringList keywords{
        QStringLiteral("obtain authentication"),
        QStringLiteral("not authorized"), QStringLiteral("not authorised"),
        QStringLiteral("authorization failed"), QStringLiteral("authorisation failed"),
        QStringLiteral("access denied"), QStringLiteral("permission denied"),
    };
    return containsAny(detail, keywords);
}

PackageKitService::Exit PackageKitService::exitFromFinished(uint exitCode)
{
    switch (exitCode) {
    case PK_EXIT_SUCCESS:      return Exit::Success;
    case PK_EXIT_FAILED:       return Exit::Failed;
    case PK_EXIT_CANCELLED:    return Exit::Cancelled;
    case PK_EXIT_NEED_REBOOT:  return Exit::NeedRestart;
    default:                   return Exit::Failed;   // 未知码保守按失败，UI 展示 detail 原文
    }
}

bool PackageKitService::needsRestart(bool requireRestartSignal, bool rebootMarkerExists)
{
    return requireRestartSignal || rebootMarkerExists;
}

QString PackageKitService::errorMessage(uint errorCode, const QString &fallbackDetail)
{
    // B13：常见错误映射中文；未映射返回原文（UI 折叠展示）。忙/锁单独给「稍后重试」。
    if (isBusyError(errorCode, fallbackDetail))
        return QStringLiteral("系统正在安装更新，稍后重试");
    if (fallbackDetail.isEmpty())
        return QStringLiteral("操作失败（错误码 %1）").arg(errorCode);
    return fallbackDetail;
}

QStringList PackageKitService::installSet()
{
    // 与 §2.1.2 / M1-① EnvDetector 安装集保持单一来源，避免两处常量漂移。
    return env::EnvDetector::installSet();
}

QString PackageKitService::packageNameFromId(const QString &packageId)
{
    return packageId.section(QLatin1Char(';'), 0, 0);
}

QStringList PackageKitService::whitelistedUpdateIds(const QStringList &packageIds,
                                                    const QStringList &whitelist)
{
    const QStringList allowed = whitelist.isEmpty() ? installSet() : whitelist;
    QStringList result;
    QSet<QString> seen;
    for (const QString &id : packageIds) {
        const QString name = packageNameFromId(id);
        if (name.isEmpty() || !allowed.contains(name) || seen.contains(name))
            continue;
        seen.insert(name);
        result << id;
    }
    return result;
}

QStringList PackageKitService::whitelist()
{
    return installSet();
}

bool PackageKitService::isBusy() const
{
    return d->busy;
}

bool PackageKitService::beginTransaction(Method method, const QStringList &packageIds,
                                         bool autoremove, bool transactionFlagsForce)
{
    if (d->busy)
        return false;   // 忙时不抢锁，直接拒绝并由 UI 提示稍后重试（T-16）

    // M1-⑨：升级事务只允许安装集六包；过滤后为空直接拒绝，不创建事务。
    const QStringList ids = (method == Method::UpdatePackages)
                                ? whitelistedUpdateIds(packageIds)
                                : packageIds;
    if (method == Method::UpdatePackages && ids.isEmpty())
        return false;

    cleanupTransaction();   // 清掉上一事务残留（正常路径应为空）
    d->busy = true;
    d->sawRequireRestart = false;
    d->method = method;
    d->watchdog->start(transactionTimeoutMs(method));   // 分级兜底：超时未见 Finished 则释放 busy

    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        d->busy = false;
        d->watchdog->stop();
        emit errorOccurred(0, QStringLiteral("系统 D-Bus 不可连接"));
        return false;
    }

    // 步骤 1：CreateTransaction（异步）→ out object path。
    QDBusInterface root(PK_SERVICE, PK_PATH, PK_IFACE, bus);
    QDBusPendingCall pending = root.asyncCall(QStringLiteral("CreateTransaction"));
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(pending, this);
    // id 与 flags 通过属性暂存到 watcher，避免 lambda 捕获裸指针生命周期问题。
    watcher->setProperty("pk.method", static_cast<int>(method));
    watcher->setProperty("pk.ids", ids);
    watcher->setProperty("pk.autoremove", autoremove);
    watcher->setProperty("pk.force", transactionFlagsForce);

    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        onCreateFinished(w);
    });
    return true;
}

void PackageKitService::onCreateFinished(QDBusPendingCallWatcher *watcher)
{
    // 超时已收尾（busy=false）后晚到的 CreateTransaction 回复：不得复活事务。
    if (!d->busy) {
        watcher->deleteLater();
        return;
    }

    QDBusPendingReply<QDBusObjectPath> reply(*watcher);
    watcher->deleteLater();

    if (reply.isError()) {
        const QString detail = reply.error().message();
        d->busy = false;
        d->watchdog->stop();
        emit errorOccurred(0, errorMessage(0, detail));
        return;
    }

    const Method method = static_cast<Method>(watcher->property("pk.method").toInt());
    const QStringList ids = watcher->property("pk.ids").toStringList();
    const bool autoremove = watcher->property("pk.autoremove").toBool();
    const bool force = watcher->property("pk.force").toBool();
    const QString path = reply.value().path();

    cleanupTransaction();   // 防御旧事务残留；正常路径此时为空
    d->tx = new QDBusInterface(PK_SERVICE, path, PK_TX_IFACE, QDBusConnection::systemBus(), this);
    d->txPath = path;

    // M1-⑫：显式声明交互式事务，允许 polkit 在需要授权时弹窗。
    // 缺省为非交互，PackageKit 会直接返回 “Failed to obtain authentication”，
    // 导致升级路径在需要管理员授权时必然失败（V1 实测）。
    d->tx->asyncCall(QStringLiteral("SetHints"),
                     QStringList{QStringLiteral("interactive=true")});

    // 关键（M4 审阅修复）：QDBusInterface 的 SIGNAL() 字符串连接依赖接口内省生成 metaObject；
    // 服务未激活/内省失败时静默返回 false，所有信号都收不到。改用 QDBusConnection 按名连接，
    // 不依赖内省。实测 5 个连接均返回 true。
    QDBusConnection bus = QDBusConnection::systemBus();
    const char *signalNames[] = {"ItemProgress", "Package", "Details", "ErrorCode",
                                 "Finished", "RequireRestart"};
    for (const char *sig : signalNames) {
        bus.connect(QLatin1String(PK_SERVICE), path, QLatin1String(PK_TX_IFACE),
                    QLatin1String(sig), this, SLOT(onTxSignal(QDBusMessage)));
    }
    // 进度：Transaction 的 Percentage 是只读属性，没有 PropertyChanged 信号；
    // 包级进度走 ItemProgress(s id, u status, u percentage)，在 onTxSignal 中解析。

    // flags：0 = 默认；force = TransactionFlagForce(1<<6=64)，方案无强制场景默认 0。
    const quint64 flags = force ? 64ULL : 0ULL;

    // 每种方法单独发起 watcher（QDBusPendingCall 无默认构造，不能先声明后赋值）。
    QDBusPendingCallWatcher *mw = nullptr;
    switch (method) {
    case Method::InstallPackages:
        mw = new QDBusPendingCallWatcher(
                 d->tx->asyncCall(QStringLiteral("InstallPackages"), flags, ids), this); break;
    case Method::RemovePackages:
        // 真实四参 (t flags, as ids, b allow_deps, b autoremove)：
        // 第三参 allow_deps=false（不连带删依赖），第四参才是 autoremove。
        mw = new QDBusPendingCallWatcher(
                 d->tx->asyncCall(QStringLiteral("RemovePackages"), flags, ids, false, autoremove), this); break;
    case Method::UpdatePackages:
        mw = new QDBusPendingCallWatcher(
                 d->tx->asyncCall(QStringLiteral("UpdatePackages"), flags, ids), this); break;
    case Method::GetUpdates:
        mw = new QDBusPendingCallWatcher(
                 d->tx->asyncCall(QStringLiteral("GetUpdates"), flags), this); break;
    case Method::Resolve:
        mw = new QDBusPendingCallWatcher(
                 d->tx->asyncCall(QStringLiteral("Resolve"), flags, ids), this); break;
    case Method::RepairSystem:
        // F4：接口存在≠功能可用；调用成功仅代表进入修复事务，真实效果须故障注入实测。
        mw = new QDBusPendingCallWatcher(
                 d->tx->asyncCall(QStringLiteral("RepairSystem"), flags), this); break;
    }

    // 方法调用本身失败（非事务 ErrorCode 信号）也要能闭环，避免 busy 卡死。
    if (mw) {
        // 绑定发起时的事务路径：超时/结束后晚到的回复，或新事务期间的旧回复，一律忽略。
        const QString txPath = d->txPath;
        connect(mw, &QDBusPendingCallWatcher::finished, this, [this, txPath](QDBusPendingCallWatcher *w) {
            QDBusPendingReply<> r(*w);
            if (r.isError() && d->busy && d->txPath == txPath) {
                const QString detail = r.error().message();
                emit errorOccurred(0, errorMessage(0, detail));
                // finished 信号可能不会到来，主动收尾。
                d->busy = false;
                d->watchdog->stop();
                cleanupTransaction();   // 旧路径此后即使有信号也一律丢弃
                emit finished(exitFromFinished(PK_EXIT_FAILED), detail);
            }
            w->deleteLater();
        });
    }
}

void PackageKitService::onTxSignal(const QDBusMessage &message)
{
    // 只处理当前事务的信号：事务结束/超时后晚到的旧信号一律丢弃，
    // 否则会二次发 finished，或把旧事务的终态串到新事务上。
    if (!isSignalForTransaction(d->txPath, message.path()))
        return;

    // 按信号名分派；参数从 QDBusMessage::arguments() 按位置取（D-Bus 基础类型已转 QVariant）。
    const QString member = message.member();
    const QList<QVariant> a = message.arguments();
    const auto argUInt = [&a](int i) -> uint { return i < a.size() ? a.at(i).toUInt() : 0; };
    const auto argStr  = [&a](int i) -> QString { return i < a.size() ? a.at(i).toString() : QString(); };
    // 有效进度/包信息到达即续期看门狗，避免长下载/大包安装被误判为守护进程无响应。
    const auto touchWatchdog = [this]() {
        if (d->busy && d->watchdog)
            d->watchdog->start(transactionTimeoutMs(d->method));
    };

    if (member == QLatin1String("ItemProgress")) {
        // ItemProgress(s id, u status, u percentage)：第三参 percentage；101 = 无法计算 → indeterminate。
        PackageKitService::Progress p = progressFromPercentage(static_cast<int>(argUInt(2)));
        p.packageName = argStr(0);
        touchWatchdog();
        emit progressChanged(p);
    } else if (member == QLatin1String("Package")) {
        // Package(u info, s package_id, s summary)
        touchWatchdog();
        emit package(argStr(1), argUInt(0));
    } else if (member == QLatin1String("Details")) {
        // Details(s id, s summary, s license, s group, u size, s url)：size 为下载字节数。
        touchWatchdog();
        emit details(argStr(0), argUInt(4));
    } else if (member == QLatin1String("ErrorCode")) {
        // ErrorCode(u code, s detail)
        const uint code = argUInt(0);
        emit errorOccurred(code, errorMessage(code, argStr(1)));
    } else if (member == QLatin1String("Finished")) {
        // Finished(u exit, u runtime)
        const Exit ex = exitFromFinished(argUInt(0));
        const bool restartNeeded = d->sawRequireRestart;
        d->busy = false;
        d->watchdog->stop();   // 事务正常结束，取消看门狗
        cleanupTransaction();  // 断开并清空旧路径：重复/晚到的 Finished 不再二次发信号
        // 只有成功的事务才允许升级为 NeedRestart：/var/run/reboot-required 是系统级标记，
        // 可能由更早的更新遗留；若失败/取消也被它覆盖，会误导用户以为成功。
        if (ex == Exit::Success
            && needsRestart(restartNeeded, QFileInfo::exists(QLatin1String(REBOOT_MARKER))))
            emit finished(Exit::NeedRestart, QString());
        else
            emit finished(ex, QString());
    } else if (member == QLatin1String("RequireRestart")) {
        // RequireRestart(u type, s package_id)
        d->sawRequireRestart = true;
        touchWatchdog();
    }
}

void PackageKitService::onWatchdogTimeout()
{
    // 看门狗触发：方法已发出但 PackageKit 守护进程崩溃/卡死，始终没来 Finished。
    // 必须释放 busy，否则 UI 永久停在"装包中"且无法重试。
    if (!d->busy)
        return;
    // 超时先 best-effort 请求取消，避免守护进程只是卡顿却继续占用事务/包锁。
    if (!d->txPath.isEmpty()) {
        const QDBusMessage cancelMsg = QDBusMessage::createMethodCall(
            QLatin1String(PK_SERVICE), d->txPath, QLatin1String(PK_TX_IFACE),
            QStringLiteral("Cancel"));
        QDBusConnection::systemBus().asyncCall(cancelMsg);
    }
    d->busy = false;
    d->watchdog->stop();
    cleanupTransaction();   // 清空路径：守护进程稍后补发的 Finished 会被归属判定丢弃
    emit errorOccurred(0, QStringLiteral("包管理服务无响应，操作已中止，可重试"));
    emit finished(Exit::Failed, QStringLiteral("transaction timeout"));
}

void PackageKitService::cancel()
{
    if (!d->busy || !d->tx)
        return;
    // 取消 → 状态停留原地可续，不回滚半成品；终态由 Finished(CANCELLED) 信号驱动。
    d->tx->asyncCall(QStringLiteral("Cancel"));
}
