#include "libvirtservice.h"

#include "libvirtworker.h"

namespace {

LibvirtWorker::WriteRequest request(LibvirtWorker::WriteRequest::Type type,
                                    const QString &name = QString(),
                                    const QString &arg = QString(),
                                    bool flag = false)
{
    LibvirtWorker::WriteRequest value;
    value.type = type;
    value.name = name;
    value.arg = arg;
    value.flag = flag;
    return value;
}

} // namespace

LibvirtService::LibvirtService(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<libvirtdata::Snapshot>("libvirtdata::Snapshot");
    qRegisterMetaType<libvirtdata::DomainDetail>("libvirtdata::DomainDetail");
    qRegisterMetaType<libvirtdata::SnapshotInfo>("libvirtdata::SnapshotInfo");
    qRegisterMetaType<libvirtdata::PoolDetail>("libvirtdata::PoolDetail");
    qRegisterMetaType<QVector<libvirtdata::SnapshotInfo>>("QVector<libvirtdata::SnapshotInfo>");
    qRegisterMetaType<QVector<libvirtdata::PoolDetail>>("QVector<libvirtdata::PoolDetail>");

    m_worker = new LibvirtWorker(this);
    connect(m_worker, &LibvirtWorker::snapshotReady,
            this, [this](const libvirtdata::Snapshot &snapshot) {
                m_snapshot = snapshot;
                m_hasSnapshot = true;
                emit snapshotReady(snapshot);
            }, Qt::QueuedConnection);
    connect(m_worker, &LibvirtWorker::connectionChanged,
            this, &LibvirtService::connectionChanged, Qt::QueuedConnection);
    connect(m_worker, &LibvirtWorker::domainStateChanged,
            this, &LibvirtService::domainStateChanged, Qt::QueuedConnection);
    connect(m_worker, &LibvirtWorker::operationFinished,
            this, &LibvirtService::operationFinished, Qt::QueuedConnection);
    connect(m_worker, &LibvirtWorker::importProgress,
            this, &LibvirtService::importProgress, Qt::QueuedConnection);
    connect(m_worker, &LibvirtWorker::isoImported,
            this, &LibvirtService::isoImported, Qt::QueuedConnection);
    connect(m_worker, &LibvirtWorker::domainCreated,
            this, &LibvirtService::domainCreated, Qt::QueuedConnection);
    connect(m_worker, &LibvirtWorker::domainRenamed,
            this, &LibvirtService::domainRenamed, Qt::QueuedConnection);
    connect(m_worker, &LibvirtWorker::domainDetailReady,
            this, &LibvirtService::domainDetailReady, Qt::QueuedConnection);
    connect(m_worker, &LibvirtWorker::snapshotsReady,
            this, &LibvirtService::snapshotsReady, Qt::QueuedConnection);
    connect(m_worker, &LibvirtWorker::poolsReady,
            this, &LibvirtService::poolsReady, Qt::QueuedConnection);
    connect(m_worker, &LibvirtWorker::readFailed,
            this, &LibvirtService::readFailed, Qt::QueuedConnection);
}

LibvirtService::~LibvirtService()
{
    stop();
}

void LibvirtService::start()
{
    if (!m_worker->isRunning())
        m_worker->start();
}

void LibvirtService::stop()
{
    m_worker->requestStop();
    if (m_worker->isRunning())
        m_worker->wait(5000);
}

bool LibvirtService::isConnected() const
{
    return m_worker->isConnected();
}

void LibvirtService::refresh()
{
    m_worker->post(LibvirtWorker::Refresh);
}

void LibvirtService::startDomain(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::Start, name));
}

void LibvirtService::shutdownDomain(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::Shutdown, name));
}

void LibvirtService::forceOffDomain(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::ForceOff, name));
}

void LibvirtService::forceRebootDomain(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::ForceReboot, name));
}

void LibvirtService::pauseDomain(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::Pause, name));
}

void LibvirtService::resumeDomain(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::Resume, name));
}

void LibvirtService::rebootDomain(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::Reboot, name));
}

void LibvirtService::saveState(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::SaveState, name));
}

void LibvirtService::restoreState(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::RestoreState, name));
}

void LibvirtService::discardSavedState(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::DiscardSave, name));
}

void LibvirtService::renameDomain(const QString &oldName, const QString &newName)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::Rename, oldName, newName));
}

void LibvirtService::setNote(const QString &name, const QString &note)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::SetNote, name, note));
}

void LibvirtService::removeDomain(const QString &name, bool removeDisks)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::Remove, name, QString(), removeDisks));
}

void LibvirtService::sendKey(const QString &name, const QString &combo)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::SendKey, name, combo));
}

void LibvirtService::changeMedia(const QString &name, const QString &isoPath)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::ChangeMedia, name, isoPath));
}

void LibvirtService::startDomains(const QStringList &names)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::BatchStart;
    value.names = names;
    m_worker->postWrite(value);
}

void LibvirtService::shutdownDomains(const QStringList &names)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::BatchShutdown;
    value.names = names;
    m_worker->postWrite(value);
}

void LibvirtService::createDomain(const libvirtwrite::CreatePlan &plan)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::CreateDomain;
    value.plan = plan;
    m_worker->postWrite(value);
}

void LibvirtService::requestDomainDetail(const QString &name)
{
    LibvirtWorker::ReadRequest value;
    value.type = LibvirtWorker::ReadRequest::Detail;
    value.name = name;
    m_worker->postRead(value);
}

void LibvirtService::requestSnapshots(const QString &name)
{
    LibvirtWorker::ReadRequest value;
    value.type = LibvirtWorker::ReadRequest::Snapshots;
    value.name = name;
    m_worker->postRead(value);
}

void LibvirtService::requestPools()
{
    LibvirtWorker::ReadRequest value;
    value.type = LibvirtWorker::ReadRequest::Pools;
    m_worker->postRead(value);
}

void LibvirtService::createSnapshot(const QString &domainName, const QString &snapshotName,
                                    const QString &description, bool includeMemory)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::SnapshotCreate;
    value.name = domainName;
    value.arg = snapshotName;
    value.description = description;
    value.includeMemory = includeMemory;
    m_worker->postWrite(value);
}

void LibvirtService::revertSnapshot(const QString &domainName, const QString &snapshotName)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::SnapshotRevert;
    value.name = domainName;
    value.arg = snapshotName;
    m_worker->postWrite(value);
}

void LibvirtService::deleteSnapshot(const QString &domainName, const QString &snapshotName,
                                    bool deleteChildren)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::SnapshotDelete;
    value.name = domainName;
    value.arg = snapshotName;
    value.flag = deleteChildren;
    m_worker->postWrite(value);
}

void LibvirtService::createPool(const QString &poolName, const QString &path)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::PoolCreate;
    value.name = poolName;
    value.arg = path;
    m_worker->postWrite(value);
}

void LibvirtService::deletePool(const QString &poolName, bool deleteVolumes)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::PoolDelete;
    value.name = poolName;
    value.flag = deleteVolumes;
    m_worker->postWrite(value);
}

void LibvirtService::ensurePoolRunningAutostart(const QString &poolName)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::PoolEnsureRunning;
    value.name = poolName;
    m_worker->postWrite(value);
}

void LibvirtService::resizeDisk(const QString &domainName, const QString &diskTarget,
                                qint64 newCapacityBytes)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::ResizeDisk;
    value.name = domainName;
    value.arg = diskTarget;
    value.value = newCapacityBytes;
    m_worker->postWrite(value);
}

void LibvirtService::migrateDisks(const QString &domainName, const QString &targetPoolName,
                                  bool deleteOld)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::MigrateDisks;
    value.name = domainName;
    value.description = targetPoolName;
    value.flag = deleteOld;
    m_worker->postWrite(value);
}

void LibvirtService::cloneDomain(const QString &sourceName, const QString &newName,
                                 const QString &targetPoolName)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::CloneDomain;
    value.name = sourceName;
    value.arg = newName;
    value.description = targetPoolName;
    m_worker->postWrite(value);
}

void LibvirtService::cancelCopy()
{
    m_worker->requestCancelCopy();
}

void LibvirtService::applyComputeConfig(const QString &domainName, int vcpu, int memoryMiB,
                                        bool reboot)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::SetCompute;
    value.name = domainName;
    value.vcpu = vcpu;
    value.memoryMiB = memoryMiB;
    value.reboot = reboot;
    m_worker->postWrite(value);
}

void LibvirtService::setAutostart(const QString &domainName, bool enabled)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::SetAutostart;
    value.name = domainName;
    value.flag = enabled;
    m_worker->postWrite(value);
}

void LibvirtService::setBootOrder(const QString &domainName, const QStringList &devices)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::SetBootOrder;
    value.name = domainName;
    value.bootOrder = devices;
    m_worker->postWrite(value);
}

void LibvirtService::addNic(const QString &domainName, const QString &model,
                            const QString &mac, const QString &network)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::AddNic;
    value.name = domainName;
    value.arg = model;
    value.mac = mac;
    value.description = network;
    m_worker->postWrite(value);
}

void LibvirtService::removeNic(const QString &domainName, const QString &mac)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::RemoveNic;
    value.name = domainName;
    value.arg = mac;
    m_worker->postWrite(value);
}

void LibvirtService::importIso(const QString &poolName, const QString &sourcePath)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::ImportIso;
    value.name = poolName;
    value.arg = sourcePath;
    m_worker->postWrite(value);
}

void LibvirtService::deleteIsoVolume(const QString &poolName, const QString &volumeName)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::DeleteIso;
    value.name = poolName;
    value.arg = volumeName;
    m_worker->postWrite(value);
}

void LibvirtService::cloneDomainLinked(const QString &sourceName, const QString &newName,
                                       const QString &targetPoolName)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::CloneLinked;
    value.name = sourceName;
    value.arg = newName;
    value.description = targetPoolName;
    m_worker->postWrite(value);
}

void LibvirtService::exportDomainDisks(const QString &domainName, const QString &destDir)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::ExportDisks;
    value.name = domainName;
    value.arg = destDir;
    m_worker->postWrite(value);
}

void LibvirtService::importDomainBackup(const QString &backupDir, const QString &newName,
                                        const QString &targetPoolName)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::ImportBackup;
    value.name = newName;
    value.arg = backupDir;
    value.description = targetPoolName;
    m_worker->postWrite(value);
}

void LibvirtService::setVideoModel(const QString &domainName, const QString &model)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::SetVideo;
    value.name = domainName;
    value.arg = model;
    m_worker->postWrite(value);
}

void LibvirtService::addDisk(const QString &domainName, const QString &poolName, int sizeGiB)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::AddDisk;
    value.name = domainName;
    value.arg = poolName;
    value.sizeGiB = sizeGiB;
    m_worker->postWrite(value);
}

void LibvirtService::removeDisk(const QString &domainName, const QString &target,
                                bool deleteVolume)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::RemoveDisk;
    value.name = domainName;
    value.arg = target;
    value.flag = deleteVolume;
    m_worker->postWrite(value);
}

void LibvirtService::ejectMedia(const QString &domainName)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::EjectMedia;
    value.name = domainName;
    m_worker->postWrite(value);
}

void LibvirtService::probeSnapshot(const QString &domainName)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::ProbeSnapshot;
    value.name = domainName;
    m_worker->postWrite(value);
}

void LibvirtService::setNicNetwork(const QString &domainName, const QString &mac,
                                   const QString &network)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::SetNicNetwork;
    value.name = domainName;
    value.mac = mac;
    value.description = network;
    m_worker->postWrite(value);
}

void LibvirtService::connectNat(const QString &domainName)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::ConnectNat;
    value.name = domainName;
    m_worker->postWrite(value);
}

void LibvirtService::connectHostOnly(const QString &domainName)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::ConnectHostOnly;
    value.name = domainName;
    m_worker->postWrite(value);
}

void LibvirtService::ensureDefaultNetwork()
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::EnsureDefaultNetwork;
    m_worker->postWrite(value);
}

void LibvirtService::ensureHostOnlyNetwork()
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::EnsureHostOnlyNetwork;
    m_worker->postWrite(value);
}

void LibvirtService::ensureDefaultPool()
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::EnsureDefaultPool;
    m_worker->postWrite(value);
}

void LibvirtService::createPrivateNetwork(const QString &name, const QString &cidr)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::CreatePrivateNetwork;
    value.name = name;
    value.arg = cidr;
    m_worker->postWrite(value);
}

void LibvirtService::updateNetworkSubnet(const QString &name, const QString &cidr)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::UpdateNetworkSubnet;
    value.name = name;
    value.arg = cidr;
    m_worker->postWrite(value);
}

void LibvirtService::deleteNetwork(const QString &name)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::DeleteNetwork;
    value.name = name;
    m_worker->postWrite(value);
}
