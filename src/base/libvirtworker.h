#ifndef LIBVIRTWORKER_H
#define LIBVIRTWORKER_H

// M2-B2：libvirt 专属工作线程。
// 不使用 libvirt 默认事件循环：实测 QCoreApplication 存在时，默认实现在非主线程会卡在
// 内部锁（主线程正常、纯 std::thread 正常）。这里用 virEventRegisterImpl 自实现 poll 循环，
// 所有 libvirt 调用仍只在本线程执行，主线程永不阻塞。
// 重连采用指数退避（1s → 30s 上限），命令通过管道唤醒。

#include "base/libvirttypes.h"
#include "base/libvirtwriter.h"

#include <libvirt/libvirt.h>

#include <QHash>
#include <QMutex>
#include <QQueue>
#include <QThread>
#include <QVector>

#include <atomic>

class LibvirtWorker : public QThread
{
    Q_OBJECT

public:
    enum Command {
        Refresh,
        Shutdown,
    };

    struct WriteRequest {
        enum Type {
            Start,
            Shutdown,
            ForceOff,
            ForceReboot,
            Pause,
            Resume,
            Reboot,
            SaveState,
            RestoreState,
            DiscardSave,
            Rename,
            SetNote,
            Remove,
            SendKey,
            ChangeMedia,
            BatchStart,
            BatchShutdown,
            CreateDomain,
            SnapshotCreate,
            SnapshotRevert,
            SnapshotDelete,
            PoolCreate,
            PoolDelete,
            PoolEnsureRunning,
            ResizeDisk,
            MigrateDisks,
            CloneDomain,
            CloneLinked,
            SetCompute,
            SetAutostart,
            SetBootOrder,
            AddNic,
            RemoveNic,
            SetNicNetwork,
            ImportIso,
            DeleteIso,
            SetVideo,
            AddDisk,
            RemoveDisk,
            EjectMedia,
            ProbeSnapshot,
            ConnectNat,
            ConnectHostOnly,
            EnsureDefaultNetwork,
            EnsureHostOnlyNetwork,
            EnsureDefaultPool,
            CreatePrivateNetwork,
            UpdateNetworkSubnet,
            DeleteNetwork,
            ExportDisks,
            ImportBackup,
        };

        Type type = Start;
        QString name;
        QString arg;        // 新名称/备注/按键/ISO 路径/快照名/池路径/磁盘设备名/网卡型号
        QString description;
        QString mac;
        QStringList names;  // 批量操作
        QStringList bootOrder;
        bool flag = false;  // 删除时是否同时删磁盘/删卷/删子快照/自启开关
        bool includeMemory = false;
        bool reboot = false;
        int vcpu = 0;
        int memoryMiB = 0;
        int sizeGiB = 0;
        qint64 value = 0;   // 扩容目标字节数
        libvirtwrite::CreatePlan plan;
    };

    // M3a 只读请求：详情/快照/池卷，均在专属线程用只读长连接执行。
    struct ReadRequest {
        enum Type {
            Detail,
            Snapshots,
            Pools,
        };
        Type type = Detail;
        QString name;
    };

    explicit LibvirtWorker(QObject *parent = nullptr);
    ~LibvirtWorker() override;

    void post(Command command);
    void postWrite(const WriteRequest &request);
    void postRead(const ReadRequest &request);
    void requestCancelCopy();
    void requestStop();
    bool isConnected() const;

signals:
    void snapshotReady(libvirtdata::Snapshot snapshot);
    void connectionChanged(bool connected, QString message);
    void domainStateChanged(QString name, int state);
    void operationFinished(bool ok, QString message);
    void importProgress(int percent, QString message);
    // M3a-⑨：导入结束带出池内卷路径（失败为空），供拖拽后自动挂载。
    void isoImported(bool ok, QString sourcePath, QString volumePath);
    void domainCreated(bool ok, QString message, QString domainName);
    // 重命名成功：带出旧/新域名，供上层迁移文件夹归属与顺序。
    void domainRenamed(QString oldName, QString newName);
    void domainDetailReady(QString name, libvirtdata::DomainDetail detail);
    void snapshotsReady(QString name, QVector<libvirtdata::SnapshotInfo> snapshots);
    void poolsReady(QVector<libvirtdata::PoolDetail> pools);
    void readFailed(QString target, QString message);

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

    // libvirt 可能在持有自身对象锁时移除 handle/timer，此时同步调用 ff 会经
    // virObjectUnref 重入同一把非递归锁导致自锁。头文件允许 ff 在移除调用
    // “during or after” 执行，因此推迟到 libvirt 调用完全退栈后再释放。
    struct PendingFree {
        virFreeCallback ff = nullptr;
        void *opaque = nullptr;
    };

    void registerEventImpl();
    void openConnection();
    void refreshNow();
    void pollPendingComputeRestart();
    void finishPendingComputeRestart(bool ok, const QString &message);
    void closeConnection(bool intentional);
    void processCommands();
    void executeWrite(const WriteRequest &request);
    void executeRead(const ReadRequest &request);
    void runOnce();
    int computeTimeoutMs() const;
    void dispatchTimers();
    void drainPendingFrees();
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
    QQueue<WriteRequest> m_writes;
    QQueue<ReadRequest> m_reads;
    int m_wakeFds[2] = {-1, -1};

    std::atomic<bool> m_stop{false};
    std::atomic<bool> m_connected{false};
    std::atomic<bool> m_cancelCopy{false};

    // 以下成员仅在工作线程访问
    QHash<int, Handle> m_handles;
    QHash<int, Timer> m_timers;
    QVector<PendingFree> m_pendingFrees;
    int m_nextHandle = 1;
    int m_nextTimer = 1;

    virConnectPtr m_conn = nullptr;
    bool m_stopping = false;
    int m_backoffSec = 1;
    qint64 m_nextRetryMs = 0;
    // 上次已发出的快照；内容未变化时不重复 emit，避免 GUI 每 3 秒全量重建列表。
    libvirtdata::Snapshot m_lastSnapshot;
    bool m_hasLastSnapshot = false;
    // 运行中 VM 改计算配置后的异步“关机 → 重新开机”状态，由 tick 推进，不阻塞 worker。
    struct PendingComputeRestart {
        bool active = false;
        QString domainName;
        qint64 deadlineMs = 0;
    };
    PendingComputeRestart m_pendingComputeRestart;
};

#endif // LIBVIRTWORKER_H
