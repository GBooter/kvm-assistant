#ifndef PACKAGEKITSERVICE_H
#define PACKAGEKITSERVICE_H

#include <QObject>
#include <QString>
#include <QStringList>

class QDBusPendingCallWatcher;
class QDBusVariant;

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
    static Exit exitFromFinished(uint exitCode);
    static bool needsRestart(bool requireRestartSignal, bool rebootMarkerExists);
    static QString errorMessage(uint errorCode, const QString &fallbackDetail = QString());
    static QStringList installSet();

    // ---- 实例：异步 D-Bus 调用 ----
    bool beginTransaction(Method method, const QStringList &packageIds = QStringList(),
                          bool autoremove = false, bool transactionFlagsForce = false);
    void cancel();
    bool isBusy() const;

signals:
    void progressChanged(const PackageKitService::Progress &progress);
    void package(const QString &packageName);
    void finished(PackageKitService::Exit exit, const QString &detail);
    void errorOccurred(uint errorCode, const QString &message);

private slots:
    void onCreateFinished(QDBusPendingCallWatcher *watcher);
    void onPropertyChanged(const QString &name, const QDBusVariant &value);
    void onPackageSignal(uint info, const QString &packageId, const QString &summary);
    void onErrorCode(uint errorCode, const QString &detail);
    void onFinished(uint exitCode, uint runtime);
    void onRequireRestart(uint type, const QString &packageId);

private:
    class Private;
    Private *d;
};

#endif // PACKAGEKITSERVICE_H
