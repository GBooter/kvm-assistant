#ifndef KVM_CONSOLE_SESSIONS_H
#define KVM_CONSOLE_SESSIONS_H

// 多标签控制台会话的纯逻辑层（阶段 2）：管理「域名 → 内嵌显示会话」集合，
// 提供打开（幂等置前）/关闭（只断 SPICE，不动 VM 电源）/遍历/状态查询。
// 与 viewer::ViewerSessionManager 同构，但不含外部进程、不依赖 X11 reparent。
//
// 真正的 SPICE 连接、QWidget 画面放在 SpiceDisplayWidget / ConsoleTabWidget；
// 本类只记录会话元数据与选中态，全部方法为纯逻辑，单测不需要真实虚拟机。

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace console {

struct ConsoleSessionInfo {
    QString name;      // 域名
    QString host;      // SPICE 端点（诊断展示，不含密码）
    int port = 0;
    bool connected = false;
};

class ConsoleSessionManager : public QObject
{
    Q_OBJECT

public:
    explicit ConsoleSessionManager(QObject *parent = nullptr);

    // 打开会话：已存在则只更新端点并返回 false（幂等，不重复建连）；
    // 新会话追加并返回 true。域名为空被拒绝。
    bool open(const QString &domainName, const QString &host, int port,
              bool connected = false);

    // 标记会话连接态变化（由显示层回传）。返回是否找到该会话。
    bool setConnected(const QString &domainName, bool connected);

    // 关闭会话：仅移除“显示”记录，绝不触碰 VM 电源（语义与关闭标签一致）。
    // 返回是否确实移除了一个会话。
    bool close(const QString &domainName);
    void closeAll();

    QVector<ConsoleSessionInfo> sessions() const;
    QStringList sessionNames() const;
    bool contains(const QString &domainName) const;
    int count() const;

    // 选中态：仅记录当前应展示的标签，不影响会话集合。
    void setCurrent(const QString &domainName);
    QString current() const;
    void clearCurrent();

signals:
    void sessionsChanged();
    void currentChanged(const QString &domainName);

private:
    int indexOf(const QString &domainName) const;

    struct Session {
        ConsoleSessionInfo info;
    };
    QVector<Session> m_sessions;
    QString m_current;
};

} // namespace console

#endif // KVM_CONSOLE_SESSIONS_H
