#ifndef LIBVIRTSERVICE_H
#define LIBVIRTSERVICE_H

// M2-B/C 门面：主线程只与 LibvirtService 交互，所有 libvirt 调用在专属线程执行。
// 列表轮询走只读长连接；写操作在 worker 内临时打开 RW 短连接，用完即关。

#include "base/libvirttypes.h"
#include "base/libvirtwriter.h"

#include <QObject>
#include <QStringList>

class LibvirtWorker;

class LibvirtService : public QObject
{
    Q_OBJECT

public:
    explicit LibvirtService(QObject *parent = nullptr);
    ~LibvirtService() override;

    void start();
    void stop();
    bool isConnected() const;
    // 最近一次只读快照（主线程缓存）；libvirt 调用绝不发生在主线程。
    bool hasSnapshot() const { return m_hasSnapshot; }
    libvirtdata::Snapshot snapshot() const { return m_snapshot; }

public slots:
    void refresh();

    // M2-C1~C5 写操作：全部转交工作线程，主线程不阻塞。
    void startDomain(const QString &name);
    void shutdownDomain(const QString &name);
    void forceOffDomain(const QString &name);
    void forceRebootDomain(const QString &name);
    void pauseDomain(const QString &name);
    void resumeDomain(const QString &name);
    void rebootDomain(const QString &name);
    void saveState(const QString &name);
    void restoreState(const QString &name);
    void discardSavedState(const QString &name);
    void renameDomain(const QString &oldName, const QString &newName);
    void setNote(const QString &name, const QString &note);
    void removeDomain(const QString &name, bool removeDisks);
    void sendKey(const QString &name, const QString &combo);
    void changeMedia(const QString &name, const QString &isoPath);
    void startDomains(const QStringList &names);
    void shutdownDomains(const QStringList &names);
    void createDomain(const libvirtwrite::CreatePlan &plan);

    // M3a-D1/D2：只读详情/快照/池卷与快照、池写操作。
    void requestDomainDetail(const QString &name);
    void requestSnapshots(const QString &name);
    void requestPools();
    void createSnapshot(const QString &domainName, const QString &snapshotName,
                        const QString &description, bool includeMemory);
    void revertSnapshot(const QString &domainName, const QString &snapshotName);
    void deleteSnapshot(const QString &domainName, const QString &snapshotName,
                        bool deleteChildren);
    void createPool(const QString &poolName, const QString &path);
    void deletePool(const QString &poolName, bool deleteVolumes);
    void ensurePoolRunningAutostart(const QString &poolName);
    void resizeDisk(const QString &domainName, const QString &diskTarget,
                    qint64 newCapacityBytes);
    void migrateDisks(const QString &domainName, const QString &targetPoolName,
                      bool deleteOld);
    void cloneDomain(const QString &sourceName, const QString &newName,
                     const QString &targetPoolName);
    void cloneDomainLinked(const QString &sourceName, const QString &newName,
                           const QString &targetPoolName);
    void cancelCopy();
    void applyComputeConfig(const QString &domainName, int vcpu, int memoryMiB, bool reboot);
    void setAutostart(const QString &domainName, bool enabled);
    void setBootOrder(const QString &domainName, const QStringList &devices);
    void addNic(const QString &domainName, const QString &model, const QString &mac,
                const QString &network);
    void removeNic(const QString &domainName, const QString &mac);
    void setNicNetwork(const QString &domainName, const QString &mac, const QString &network);
    void importIso(const QString &poolName, const QString &sourcePath);
    void deleteIsoVolume(const QString &poolName, const QString &volumeName);
    void exportDomainDisks(const QString &domainName, const QString &destDir);
    void importDomainBackup(const QString &backupDir, const QString &newName,
                            const QString &targetPoolName);
    void setVideoModel(const QString &domainName, const QString &model);
    void addDisk(const QString &domainName, const QString &poolName, int sizeGiB);
    void removeDisk(const QString &domainName, const QString &target, bool deleteVolume);
    void ejectMedia(const QString &domainName);
    void probeSnapshot(const QString &domainName);
    void connectNat(const QString &domainName);
    // M3b 扩展：仅主机网络 hostonly0（VMware VMnet1 等价，不能上外网）。
    void connectHostOnly(const QString &domainName);
    // M1-⑦b：确保 default NAT 网络 / 目录池存在、活动、自启（幂等）。
    void ensureDefaultNetwork();
    // 确保 hostonly0 仅主机网络存在/活动/自启，并在旧默认网段时迁移。
    void ensureHostOnlyNetwork();
    void ensureDefaultPool();
    // 网络编辑器：新建私有网络、修改已有网络网段、删除私有网络。
    void createPrivateNetwork(const QString &name, const QString &cidr);
    void updateNetworkSubnet(const QString &name, const QString &cidr);
    void deleteNetwork(const QString &name);

signals:
    void snapshotReady(libvirtdata::Snapshot snapshot);
    void connectionChanged(bool connected, const QString &message);
    void domainStateChanged(const QString &name, int state);
    void operationFinished(bool ok, const QString &message);
    void importProgress(int percent, const QString &message);
    void isoImported(bool ok, const QString &sourcePath, const QString &volumePath);
    void domainCreated(bool ok, const QString &message, const QString &domainName);
    void domainRenamed(const QString &oldName, const QString &newName);
    void domainDetailReady(const QString &name, libvirtdata::DomainDetail detail);
    void snapshotsReady(const QString &name, QVector<libvirtdata::SnapshotInfo> snapshots);
    void poolsReady(QVector<libvirtdata::PoolDetail> pools);
    void readFailed(const QString &target, const QString &message);

private:
    LibvirtWorker *m_worker = nullptr;
    libvirtdata::Snapshot m_snapshot;
    bool m_hasSnapshot = false;
};

#endif // LIBVIRTSERVICE_H
