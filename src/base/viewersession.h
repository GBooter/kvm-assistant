#ifndef VIEWERSESSION_H
#define VIEWERSESSION_H

// 单窗口标签页模式的会话层：用受管 QProcess 记录“域名 → 显示进程”，
// 提供置前 / 关闭 / 进程退出自动清理。virt-viewer 仍是外部独立窗口，
// 这里统管的只是进程与标签，不做 X11 reparent（Wayland 下不可用）。
//
// 窗口置前的外部命令调用做成可注入，纯逻辑（窗口 ID 解析、会话增删）可单测。

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

class QProcess;

namespace viewer {

struct SessionInfo {
    QString name;
    qint64 pid = 0;
};

class ViewerSessionManager : public QObject
{
    Q_OBJECT

public:
    explicit ViewerSessionManager(QObject *parent = nullptr);
    ~ViewerSessionManager() override;

    // 置前函数：成功返回 true，失败时写入 message。默认用 xdotool 按 PID 找窗口。
    using WindowActivator = std::function<bool(qint64, QString *)>;
    void setWindowActivator(WindowActivator activator);

    // 登记一个已有会话（process 可为空，用于测试或接管外部进程）。
    // 同名重复登记会覆盖旧记录，不会启动任何进程。
    void registerSession(const QString &domainName, qint64 pid,
                         QProcess *process = nullptr);

    // 打开显示：已在会话中则直接置前，否则受管启动并登记。
    bool open(const QString &domainName, const QString &sharedDir,
              const QString &program = QString(), QString *error = nullptr);
    // 把已有显示窗口置前。
    bool activate(const QString &domainName, QString *error = nullptr);
    // 关闭某个显示（终止进程；进程退出后会话自动移除）。
    bool close(const QString &domainName);
    void closeAll();

    QVector<SessionInfo> sessions() const;
    QStringList sessionNames() const;
    bool contains(const QString &domainName) const;
    int count() const;
    qint64 pidOf(const QString &domainName) const;

    // 纯逻辑：从 `xdotool search --pid` 的输出里挑出合法窗口 ID。
    // 只接受十进制数字行，过滤空行与错误文本。
    static QStringList parseWindowIds(const QByteArray &output);

signals:
    void sessionsChanged();
    void activationFailed(const QString &domainName, const QString &message);

private:
    struct Session {
        QString name;
        qint64 pid = 0;
        QProcess *process = nullptr;
    };

    int indexOf(const QString &domainName) const;
    void onProcessFinished(qint64 pid);
    void dropSession(int index);

    QVector<Session> m_sessions;
    WindowActivator m_activator;
};

// 默认置前实现：xdotool search --pid → windowactivate。
// 独立函数便于单测注入替身，也便于在没有 X11 的环境里优雅降级。
bool activateWindowByPid(qint64 pid, QString *error);

} // namespace viewer

#endif // VIEWERSESSION_H
