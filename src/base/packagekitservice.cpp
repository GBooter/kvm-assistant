#include "packagekitservice.h"

#include <QDBusConnection>
#include <QDBusError>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileInfo>

#include "envdetector.h"

// 接口签名权威来源（2026-11-22 本机实证）：
//   /usr/share/dbus-1/interfaces/org.freedesktop.PackageKit.xml
//   /usr/share/dbus-1/interfaces/org.freedesktop.PackageKit.Transaction.xml
// 与方案 §4.3 文字的差异（以实现为准，已记入 M1-② 验证记录）：
//   - 方案写 ResolvePackages；真实 Transaction 方法名为 Resolve。
//   - 方案写 RemovePackages 三参；真实为四参 (t flags, as ids, b autoremove, b unused)。
//     autoremove 是第三个参数，第四个布尔传 false。
//   - 方案写 RestartRequired 信号；真实 Transaction 信号为 RequireRestart(u type, s package_id)，
//     主接口另有 RestartSchedule()。重启判定 = RequireRestart 信号 或 /var/run/reboot-required 存在。
//   - 进度：Transaction 属性 Percentage(int) 经 PropertyChanged 推送；-1 → indeterminate（C7）。
//   - 错误码数值不硬编码：PackageKit 错误枚举无本机头文件可查，按方案 B13「未映射原文折叠展示」，
//     只按 detail 关键词识别忙/锁（T-16 不抢锁），其余原样交给 UI 折叠展示，避免臆造数值。

namespace {

constexpr char PK_SERVICE[] = "org.freedesktop.PackageKit";
constexpr char PK_PATH[] = "/org/freedesktop/PackageKit";
constexpr char PK_IFACE[] = "org.freedesktop.PackageKit";
constexpr char PK_TX_IFACE[] = "org.freedesktop.PackageKit.Transaction";
constexpr char REBOOT_MARKER[] = "/var/run/reboot-required";

// PackageKit PkExitEnum（公开稳定枚举）：success=0, failed=1, cancelled=2, need-reboot=3。
constexpr uint PK_EXIT_SUCCESS = 0;
constexpr uint PK_EXIT_FAILED = 1;
constexpr uint PK_EXIT_CANCELLED = 2;
constexpr uint PK_EXIT_NEED_REBOOT = 3;

bool containsAny(const QString &text, const QStringList &keywords)
{
    for (const QString &kw : keywords) {
        if (!kw.isEmpty() && text.contains(kw, Qt::CaseInsensitive))
            return true;
    }
    return false;
}

} // namespace

class PackageKitService::Private
{
public:
    QDBusInterface *tx = nullptr;   // 当前事务对象；成功后由调用方持有直到 finished
    bool busy = false;
    bool sawRequireRestart = false;
};

PackageKitService::PackageKitService(QObject *parent)
    : QObject(parent)
    , d(new Private())
{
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
    p.percentage = raw;   // -1 原样保留 → indeterminate（C7）
    p.packageName = packageName;
    return p;
}

bool PackageKitService::isIndeterminate(int rawPercentage)
{
    return rawPercentage < 0;
}

bool PackageKitService::isBusyError(uint /*errorCode*/, const QString &detail)
{
    // T-16：apt 锁占用 / PackageKit 忙 → 友好提示稍后重试，不抢锁不删锁。
    // 以 detail 关键词判定，与错误码数值解耦（本机无错误枚举头文件，避免臆造数值）。
    static const QStringList keywords{
        QStringLiteral("locked"), QStringLiteral("lock"),
        QStringLiteral("busy"), QStringLiteral("in progress"),
        QStringLiteral("another transaction"), QStringLiteral("daemon busy"),
        QStringLiteral("dpkg was interrupted"),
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

bool PackageKitService::isBusy() const
{
    return d->busy;
}

bool PackageKitService::beginTransaction(Method method, const QStringList &packageIds,
                                         bool autoremove, bool transactionFlagsForce)
{
    if (d->busy)
        return false;   // 忙时不抢锁，直接拒绝并由 UI 提示稍后重试（T-16）

    d->busy = true;
    d->sawRequireRestart = false;

    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        d->busy = false;
        emit errorOccurred(0, QStringLiteral("系统 D-Bus 不可连接"));
        return false;
    }

    // 步骤 1：CreateTransaction（异步）→ out object path。
    QDBusInterface root(PK_SERVICE, PK_PATH, PK_IFACE, bus);
    QDBusPendingCall pending = root.asyncCall(QStringLiteral("CreateTransaction"));
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(pending, this);
    // id 与 flags 通过属性暂存到 watcher，避免 lambda 捕获裸指针生命周期问题。
    watcher->setProperty("pk.method", static_cast<int>(method));
    watcher->setProperty("pk.ids", packageIds);
    watcher->setProperty("pk.autoremove", autoremove);
    watcher->setProperty("pk.force", transactionFlagsForce);

    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        onCreateFinished(w);
    });
    return true;
}

void PackageKitService::onCreateFinished(QDBusPendingCallWatcher *watcher)
{
    QDBusPendingReply<QDBusObjectPath> reply(*watcher);
    watcher->deleteLater();

    if (reply.isError()) {
        const QString detail = reply.error().message();
        d->busy = false;
        emit errorOccurred(0, errorMessage(0, detail));
        return;
    }

    const Method method = static_cast<Method>(watcher->property("pk.method").toInt());
    const QStringList ids = watcher->property("pk.ids").toStringList();
    const bool autoremove = watcher->property("pk.autoremove").toBool();
    const bool force = watcher->property("pk.force").toBool();
    const QString path = reply.value().path();

    delete d->tx;
    d->tx = new QDBusInterface(PK_SERVICE, path, PK_TX_IFACE, QDBusConnection::systemBus(), this);

    connect(d->tx, SIGNAL(PropertyChanged(QString,QDBusVariant)),
            this, SLOT(onPropertyChanged(QString,QDBusVariant)));
    connect(d->tx, SIGNAL(Package(uint,QString,QString)),
            this, SLOT(onPackageSignal(uint,QString,QString)));
    connect(d->tx, SIGNAL(ErrorCode(uint,QString)),
            this, SLOT(onErrorCode(uint,QString)));
    connect(d->tx, SIGNAL(Finished(uint,uint)),
            this, SLOT(onFinished(uint,uint)));
    connect(d->tx, SIGNAL(RequireRestart(uint,QString)),
            this, SLOT(onRequireRestart(uint,QString)));

    // flags：0 = 默认；force = TransactionFlagForce(1<<6=64)，方案无强制场景默认 0。
    const quint64 flags = force ? 64ULL : 0ULL;

    // 每种方法单独发起 watcher（QDBusPendingCall 无默认构造，不能先声明后赋值）。
    QDBusPendingCallWatcher *mw = nullptr;
    switch (method) {
    case Method::InstallPackages:
        mw = new QDBusPendingCallWatcher(
                 d->tx->asyncCall(QStringLiteral("InstallPackages"), flags, ids), this); break;
    case Method::RemovePackages:
        // 真实签名为四参 (t, as, b autoremove, b unused)；第四参固定 false。
        mw = new QDBusPendingCallWatcher(
                 d->tx->asyncCall(QStringLiteral("RemovePackages"), flags, ids, autoremove, false), this); break;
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
        connect(mw, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
            QDBusPendingReply<> r(*w);
            if (r.isError()) {
                const QString detail = r.error().message();
                emit errorOccurred(0, errorMessage(0, detail));
                // finished 信号可能不会到来，主动收尾。
                if (d->busy) {
                    d->busy = false;
                    emit finished(exitFromFinished(PK_EXIT_FAILED), detail);
                }
            }
            w->deleteLater();
        });
    }
}

void PackageKitService::onPropertyChanged(const QString &name, const QDBusVariant &value)
{
    if (name == QStringLiteral("Percentage")) {
        emit progressChanged(progressFromPercentage(value.variant().toInt()));
    }
}

void PackageKitService::onPackageSignal(uint /*info*/, const QString &packageId, const QString &/*summary*/)
{
    emit package(packageId);
}

void PackageKitService::onErrorCode(uint errorCode, const QString &detail)
{
    emit errorOccurred(errorCode, errorMessage(errorCode, detail));
}

void PackageKitService::onFinished(uint exitCode, uint /*runtime*/)
{
    d->busy = false;
    const Exit ex = exitFromFinished(exitCode);
    if (needsRestart(d->sawRequireRestart, QFileInfo::exists(QLatin1String(REBOOT_MARKER))))
        emit finished(Exit::NeedRestart, QString());
    else
        emit finished(ex, QString());
}

void PackageKitService::onRequireRestart(uint /*type*/, const QString &/*packageId*/)
{
    d->sawRequireRestart = true;
}

void PackageKitService::cancel()
{
    if (!d->busy || !d->tx)
        return;
    // 取消 → 状态停留原地可续，不回滚半成品；终态由 Finished(CANCELLED) 信号驱动。
    d->tx->asyncCall(QStringLiteral("Cancel"));
}
