#ifndef LIBVIRTWORKER_H
#define LIBVIRTWORKER_H

// M2-B2：libvirt 专属工作线程。
// 不使用 libvirt 默认事件循环：实测 QCoreApplication 存在时，默认实现在非主线程会卡在
// 内部锁（主线程正常、纯 std::thread 正常）。这里用 virEventRegisterImpl 自实现 poll 循环，
// 所有 libvirt 调用仍只在本线程执行，主线程永不阻塞。
// 重连采用指数退避（1s → 30s 上限），命令通过管道唤醒。

#include "base/libvirttypes.h"

#include <libvirt/libvirt.h>

#include <QHash>
#include <QMutex>
#include <QQueue>
#include <QThread>

#include <atomic>

class LibvirtWorker : public QThread
{
    Q_OBJECT

public:
    enum Command {
        Refresh,
        Shutdown,
    };

    explicit LibvirtWorker(QObject *parent = nullptr);
    ~LibvirtWorker() override;

    void post(Command command);
    void requestStop();
    bool isConnected() const;

signals:
    void snapshotReady(libvirtdata::Snapshot snapshot);
    void connectionChanged(bool connected, QString message);
    void domainStateChanged(QString name, int state);

protected:
    void run() override;

private:
    struct Handle {
        int fd = 0;
        int events = 0;
        virEventHandleCallback cb = nullptr;
        void *opaque = nullptr;
        virFreeCallback ff = nullptr;
    };

    struct Timer {
        int interval = -1;
        qint64 next = 0;
        virEventTimeoutCallback cb = nullptr;
        void *opaque = nullptr;
        virFreeCallback ff = nullptr;
    };

    void registerEventImpl();
    void openConnection();
    void refreshNow();
    void closeConnection(bool intentional);
    void processCommands();
    void runOnce();
    int computeTimeoutMs() const;
    void dispatchTimers();
    void wake();

    // virEventRegisterImpl 回调（仅工作线程调用）
    static int addHandleImpl(int fd, int events, virEventHandleCallback cb,
                             void *opaque, virFreeCallback ff);
    static void updateHandleImpl(int watch, int events);
    static int removeHandleImpl(int watch);
    static int addTimeoutImpl(int interval, virEventTimeoutCallback cb,
                              void *opaque, virFreeCallback ff);
    static void updateTimeoutImpl(int timer, int interval);
    static int removeTimeoutImpl(int timer);

    static void tickCallback(int timer, void *opaque);
    static void closeCallback(virConnectPtr conn, int reason, void *opaque);
    static void lifecycleCallback(virConnectPtr conn, virDomainPtr domain,
                                  int event, int detail, void *opaque);

    static LibvirtWorker *s_eventOwner;

    mutable QMutex m_mutex;
    QQueue<Command> m_commands;
    int m_wakeFds[2] = {-1, -1};

    std::atomic<bool> m_stop{false};
    std::atomic<bool> m_connected{false};

    // 以下成员仅在工作线程访问
    QHash<int, Handle> m_handles;
    QHash<int, Timer> m_timers;
    int m_nextHandle = 1;
    int m_nextTimer = 1;

    virConnectPtr m_conn = nullptr;
    bool m_stopping = false;
    int m_backoffSec = 1;
    qint64 m_nextRetryMs = 0;
};

#endif // LIBVIRTWORKER_H
