#ifndef HELPERCLIENT_H
#define HELPERCLIENT_H

#include <QObject>
#include <QString>
#include <QStringList>

class QProcess;

// GUI 侧 helper 客户端：QProcess 异步调 pkexec，主线程不阻塞。
// 只暴露意图方法，argv 拼装与安全校验全部在 helper 进程内完成。
// 退出码（方案 §5 错误场景 4）：0 成功；126/127 授权取消→停留可重试；其他→失败。
class HelperClient : public QObject
{
    Q_OBJECT

public:
    explicit HelperClient(QObject *parent = nullptr);
    ~HelperClient() override;

    enum class Result { Success, Cancelled, Failed };
    Q_ENUM(Result)

    // helper 可执行路径：默认安装路径，测试/开发可覆盖（本会话不安装到系统）。
    static QString defaultHelperPath();
    void setHelperPath(const QString &path);
    QString helperPath() const;

    bool isRunning() const;

    // 意图方法（异步）；返回 false 表示已有任务在跑，未发起。
    bool addGroups(const QString &user);
    bool removeGroups(const QString &user, const QString &group);
    bool serviceCtl(const QString &action);
    bool readVmLog(const QString &domain);
    // F2 只读枚举：统计除 excludePid 外指向 libvirt socket 的打开连接数。
    bool listLibvirtClients(int excludePid);
    // 卸载可选：删除 /etc/libvirt（helper 内固定路径）。
    bool purgeLibvirtConfig();
    // PackageKit 不可用时的 apt 兜底：只允许固定 KVM 安装集（helper 内白名单校验）。
    // packages 为空表示整个安装集；install=false 对应 apt remove（保留配置文件）。
    bool aptPackages(bool install, const QStringList &packages = QStringList());
    // M1-⑨：只升级已安装组件（apt-get install --only-upgrade），同样只允许安装集。
    bool aptUpgrade(const QStringList &packages = QStringList());
    // M1-⑯：安装/升级前用 aria2c 把 deb 预取进 /var/cache/apt/archives（best-effort）。
    // 包名经 prefetchlogic::packageListArg 校验后以空格分隔单参数传入；非法或空列表返回 false。
    bool aptPrefetch(const QStringList &packages);
    // 给 QEMU 用户授予单个 ISO 的最小只读 ACL（目录仅 x，文件仅 r）。
    bool grantIsoAccess(const QString &path);

    // 纯函数：退出码 → 结果（126/127 = pkexec 授权取消）。
    static Result resultFromExitCode(int exitCode);
    // 纯函数：组装 pkexec 命令行（helper 路径 + 操作 + 参数）。
    static QStringList buildPkexecArgv(const QString &helperPath, const QString &operation,
                                       const QStringList &args = QStringList());

signals:
    void finished(HelperClient::Result result, const QString &output, const QString &error);

private:
    bool invoke(const QString &operation, const QStringList &args);

    QString m_helperPath;
    QProcess *m_process = nullptr;
};

#endif // HELPERCLIENT_H
