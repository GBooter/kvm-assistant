#ifndef PACKAGEKITSERVICE_H
#define PACKAGEKITSERVICE_H

#include <QObject>
#include <QString>
#include <QStringList>

class QDBusPendingCallWatcher;
class QDBusMessage;
class QTimer;

// PackageKit D-Bus 封装（方案 §4.3）。
// 设计要点：主线程不阻塞——全部事务调用走 QtDBus 异步（pendingCall + 信号）；
// 判定/映射逻辑抽成 static 纯函数，便于断言式单元测试，不依赖真实 D-Bus 服务。
//
// 接口签名以本机权威 XML /usr/share/dbus-1/interfaces/org.freedesktop.PackageKit*.xml 为准
// （2026-11-22 实证），与方案 §4.3 文字有出入处见 .cpp 顶部注释。
class PackageKitService : public QObject
{
    Q_OBJECT

public:
    explicit PackageKitService(QObject *parent = nullptr);
    ~PackageKitService() override;

    // 事务方法枚举，对应 Transaction 接口的真实 D-Bus 方法名。
    enum class Method {
        InstallPackages,
        RemovePackages,
        UpdatePackages,
        GetUpdates,
        Resolve,
        RepairSystem,
    };
    Q_ENUM(Method)

    // 事务终态（Finished exit 枚举归一 + 错误）。
    enum class Exit { Success, Failed, Cancelled, NeedRestart };
    Q_ENUM(Exit)

    struct Progress {
        int percentage = -1;       // -1 = indeterminate（方案 C7）
        QString packageName;
    };

    // ---- 纯函数：可单测，不触发 D-Bus ----
    static QString methodName(Method method);
    static Progress progressFromPercentage(int raw, const QString &packageName = QString());
    static bool isIndeterminate(int rawPercentage);
    static bool isBusyError(uint errorCode, const QString &detail);
    // M1-⑬：授权失败/取消（polkit 拒绝或关闭授权框）不是升级失败，UI 应按「已取消」中性展示。
    static bool isAuthorizationDenied(const QString &detail);
    static Exit exitFromFinished(uint exitCode);
    static bool needsRestart(bool requireRestartSignal, bool rebootMarkerExists);
    static QString errorMessage(uint errorCode, const QString &fallbackDetail = QString());
    static QStringList installSet();
    // M1-⑨：package_id 形如 name;version;arch;repo。
    static QString packageNameFromId(const QString &packageId);
    // 按包名白名单过滤 / 去重（保持顺序）；whitelist 为空时使用安装集。
    static QStringList whitelistedUpdateIds(const QStringList &packageIds,
                                            const QStringList &whitelist = QStringList());
    static QStringList whitelist();
    // 事务看门狗超时（毫秒）：方法调用成功但守护进程崩溃不发 Finished 时，兜底释放 busy。
    static int transactionTimeoutMs();
    // 按事务类型分级：Resolve/GetUpdates 较短，Install/Remove/Repair 允许更久。
    static int transactionTimeoutMs(Method method);
    // 信号归属判定（纯函数）：仅当前事务对象路径的信号才处理。
    // 当前路径为空（事务已结束/已超时）或路径不匹配（旧事务晚到）→ 丢弃，避免串扰与二次 finished。
    static bool isSignalForTransaction(const QString &currentTxPath, const QString &signalPath);

    // ---- 实例：异步 D-Bus 调用 ----
    bool beginTransaction(Method method, const QStringList &packageIds = QStringList(),
                          bool autoremove = false, bool transactionFlagsForce = false);
    void cancel();
    bool isBusy() const;

signals:
    void progressChanged(const PackageKitService::Progress &progress);
    // 第二参是 PkInfoEnum（installed=1 / available=2）：安装与卸载必须按安装状态筛选，
    // 否则会把 Resolve 一并返回的未安装 i386 候选塞进安装/卸载事务（V1 实测会导致失败）。
    void package(const QString &packageId, uint info);
    // M1-⑨：Details(id, summary, license, group, size, url) 的下载大小（字节）。
    void details(const QString &packageId, uint size);
    void finished(PackageKitService::Exit exit, const QString &detail);
    void errorOccurred(uint errorCode, const QString &message);

private slots:
    void onCreateFinished(QDBusPendingCallWatcher *watcher);
    // 事务信号统一走 QDBusConnection 按名连接（不依赖 QDBusInterface 内省），
    // 用 QDBusMessage 按参数位置解析，避免动态信号签名不匹配导致连接静默失败。
    void onTxSignal(const QDBusMessage &message);
    void onWatchdogTimeout();

private:
    // 断开并释放当前事务：清空路径后，旧事务晚到的信号一律被 isSignalForTransaction 丢弃。
    void cleanupTransaction();

    class Private;
    Private *d;
};

#endif // PACKAGEKITSERVICE_H
