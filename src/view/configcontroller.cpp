#include "configcontroller.h"

#include "base/appconfig.h"
#include "base/capabilitytable.h"
#include "base/domaincopy.h"
#include "base/isolibrary.h"
#include "base/isoaccess.h"
#include "base/libvirtservice.h"
#include "base/settingslogic.h"
#include "base/sharelogic.h"
#include "base/vmconfiglogic.h"
#include "view/systemfiledialog.h"
#include "view/vmlistmodel.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

namespace {

// Windows 客户机工具官方安装包（与 1.4.1 一致：spice-guest-tools + spice-webdavd x64/x86）。
const QStringList &guestToolsUrls()
{
    static const QStringList urls{
        QStringLiteral("https://www.spice-space.org/download/windows/spice-guest-tools/spice-guest-tools-latest.exe"),
        QStringLiteral("https://www.spice-space.org/download/windows/spice-webdavd/spice-webdavd-x64-latest.msi"),
        QStringLiteral("https://www.spice-space.org/download/windows/spice-webdavd/spice-webdavd-x86-latest.msi"),
    };
    return urls;
}

const QStringList &guestToolsNames()
{
    static const QStringList names{
        QStringLiteral("spice-guest-tools-latest.exe"),
        QStringLiteral("spice-webdavd-x64-latest.msi"),
        QStringLiteral("spice-webdavd-x86-latest.msi"),
    };
    return names;
}

// 返回 ISO 生成程序与“输出文件之前”的参数；找不到返回空。
bool findIsoCreator(QString *program, QStringList *prefixArgs)
{
    QString exe = QStandardPaths::findExecutable(QStringLiteral("genisoimage"));
    if (exe.isEmpty())
        exe = QStandardPaths::findExecutable(QStringLiteral("mkisofs"));
    if (!exe.isEmpty()) {
        *program = exe;
        *prefixArgs = {QStringLiteral("-quiet"), QStringLiteral("-J"), QStringLiteral("-R"),
                       QStringLiteral("-V"), QStringLiteral("KVM-TOOLS")};
        return true;
    }
    exe = QStandardPaths::findExecutable(QStringLiteral("xorriso"));
    if (!exe.isEmpty()) {
        *program = exe;
        *prefixArgs = {QStringLiteral("-as"), QStringLiteral("mkisofs"), QStringLiteral("-J"),
                       QStringLiteral("-R"), QStringLiteral("-V"), QStringLiteral("KVM-TOOLS")};
        return true;
    }
    return false;
}

int readHostMemoryMiB()
{
    QFile file(QStringLiteral("/proc/meminfo"));
    if (!file.open(QIODevice::ReadOnly))
        return 4096;
    const QString line = QString::fromLatin1(file.readLine());
    const QStringList parts =
        line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (parts.size() < 2)
        return 4096;
    bool ok = false;
    const qint64 kib = parts.at(1).toLongLong(&ok);
    return ok ? int(kib / 1024) : 4096;
}

capability::PowerState gateState(vmstate::PowerState state)
{
    switch (state) {
    case vmstate::PowerState::Running: return capability::PowerState::Running;
    case vmstate::PowerState::Paused:  return capability::PowerState::Paused;
    default:                           return capability::PowerState::Shutoff;
    }
}

} // namespace

ConfigController::ConfigController(LibvirtService *libvirt, QObject *parent)
    : QObject(parent)
    , m_libvirt(libvirt)
{
    if (m_libvirt) {
        connect(m_libvirt, &LibvirtService::domainDetailReady,
                this, &ConfigController::onDomainDetailReady);
        connect(m_libvirt, &LibvirtService::snapshotsReady,
                this, &ConfigController::onSnapshotsReady);
        connect(m_libvirt, &LibvirtService::poolsReady,
                this, &ConfigController::onPoolsReady);
        connect(m_libvirt, &LibvirtService::operationFinished,
                this, &ConfigController::onOperationFinished);
        connect(m_libvirt, &LibvirtService::readFailed,
                this, &ConfigController::onReadFailed);
    }
}

QString ConfigController::stateKey() const
{
    return VmListModel::stateKey(m_detail.state);
}

QString ConfigController::stateText() const
{
    return vmstate::text(m_detail.state);
}

bool ConfigController::isShutoff() const
{
    return m_detail.state == vmstate::PowerState::Shutoff;
}

bool ConfigController::coldBlocked() const
{
    return m_detail.state == vmstate::PowerState::Running
        || m_detail.state == vmstate::PowerState::Paused
        || m_detail.state == vmstate::PowerState::Pmsuspended;
}

QVariantMap ConfigController::detail() const
{
    if (!m_loaded)
        return QVariantMap();
    QVariantMap map;
    map.insert(QStringLiteral("name"), m_detail.name);
    map.insert(QStringLiteral("uuid"), m_detail.uuid);
    map.insert(QStringLiteral("stateKey"), stateKey());
    map.insert(QStringLiteral("stateText"), stateText());
    map.insert(QStringLiteral("vcpu"), m_detail.vcpu);
    map.insert(QStringLiteral("memoryMiB"), m_detail.memoryMiB);
    map.insert(QStringLiteral("uefi"), m_detail.uefi);
    map.insert(QStringLiteral("firmware"), m_detail.uefi
               ? QStringLiteral("UEFI (OVMF)") : QStringLiteral("BIOS"));
    map.insert(QStringLiteral("hasRawDisk"), m_detail.hasRawDisk);
    map.insert(QStringLiteral("hasHostdev"), m_detail.hasHostdev);
    map.insert(QStringLiteral("autostart"), m_detail.autostart);
    map.insert(QStringLiteral("hasManagedSave"), m_detail.hasManagedSave);
    map.insert(QStringLiteral("snapshotCount"), m_detail.snapshotCount);
    map.insert(QStringLiteral("note"), m_detail.note);
    map.insert(QStringLiteral("ip"), m_detail.ip);
    map.insert(QStringLiteral("videoModel"), m_detail.videoModel);
    map.insert(QStringLiteral("spice"), m_detail.spice);
    map.insert(QStringLiteral("spiceListen"), m_detail.spiceListen);
    map.insert(QStringLiteral("spicePort"), m_detail.spicePort);
    QVariantList boot;
    for (const QString &device : m_detail.bootOrder)
        boot << device;
    map.insert(QStringLiteral("bootOrder"), boot);
    map.insert(QStringLiteral("diskCount"), m_detail.disks.size());
    map.insert(QStringLiteral("nicCount"), m_detail.nics.size());
    return map;
}

QVariantList ConfigController::disks() const
{
    QVariantList list;
    for (const libvirtdata::DiskInfo &disk : m_detail.disks) {
        QVariantMap map;
        map.insert(QStringLiteral("target"), disk.target);
        map.insert(QStringLiteral("bus"), disk.bus);
        map.insert(QStringLiteral("device"), disk.device);
        map.insert(QStringLiteral("isCdrom"), disk.device == QLatin1String("cdrom"));
        map.insert(QStringLiteral("format"), disk.format);
        map.insert(QStringLiteral("path"), disk.path);
        map.insert(QStringLiteral("capacityGiB"), disk.capacityGiB);
        map.insert(QStringLiteral("allocationGiB"), disk.allocationGiB);
        map.insert(QStringLiteral("discard"), disk.discard);
        list << map;
    }
    return list;
}

QVariantList ConfigController::nics() const
{
    QVariantList list;
    for (const libvirtdata::NicInfo &nic : m_detail.nics) {
        QVariantMap map;
        map.insert(QStringLiteral("mac"), nic.mac);
        map.insert(QStringLiteral("model"), nic.model);
        map.insert(QStringLiteral("type"), nic.type);
        map.insert(QStringLiteral("source"), nic.source);
        map.insert(QStringLiteral("ip"), nic.ip);
        list << map;
    }
    return list;
}

QVariantList ConfigController::pools() const
{
    QVariantList list;
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        QVariantMap map;
        map.insert(QStringLiteral("name"), pool.name);
        map.insert(QStringLiteral("path"), pool.path);
        map.insert(QStringLiteral("active"), pool.active);
        map.insert(QStringLiteral("autostart"), pool.autostart);
        map.insert(QStringLiteral("capacityGiB"), pool.capacityGiB);
        map.insert(QStringLiteral("availableGiB"), pool.availableGiB);
        list << map;
    }
    return list;
}

QVariantList ConfigController::snapshots() const
{
    QVariantList list;
    for (const libvirtdata::SnapshotInfo &info : m_snapshots) {
        QVariantMap map;
        map.insert(QStringLiteral("name"), info.name);
        map.insert(QStringLiteral("description"), info.description);
        map.insert(QStringLiteral("createdAt"), info.createdAt.isValid()
                   ? info.createdAt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) : QString());
        map.insert(QStringLiteral("current"), info.current);
        map.insert(QStringLiteral("includesMemory"), info.includesMemory);
        map.insert(QStringLiteral("parent"), info.parent);
        list << map;
    }
    return list;
}

QVariantList ConfigController::bootDevices() const
{
    QVariantList list;
    const QStringList devices = vmconfiglogic::bootDevices();
    for (const QString &device : devices)
        list << device;
    return list;
}

QStringList ConfigController::videoModels() const { return vmconfiglogic::videoModels(); }
QVariantList ConfigController::videoModelOptions() const { return vmconfiglogic::videoModelOptions(); }
QStringList ConfigController::nicModels() const { return vmconfiglogic::nicModels(); }
int ConfigController::hostCores() const { return qMax(1, QThread::idealThreadCount()); }
int ConfigController::hostMemoryMiB() const
{
    static const int cached = readHostMemoryMiB();
    return cached;
}

bool ConfigController::dirty() const { return m_transaction.isDirty(); }
QString ConfigController::previewText() const { return m_transaction.previewText(); }

int ConfigController::pendingVcpu() const
{
    const QString value = m_transaction.pendingValue(QStringLiteral("vcpu"));
    return value.isEmpty() ? m_detail.vcpu : value.toInt();
}

int ConfigController::pendingMemory() const
{
    const QString value = m_transaction.pendingValue(QStringLiteral("memory"));
    return value.isEmpty() ? m_detail.memoryMiB : value.toInt();
}

QString ConfigController::pendingVideo() const
{
    const QString value = m_transaction.pendingValue(QStringLiteral("video"));
    return value.isEmpty() ? m_detail.videoModel : value;
}

QString ConfigController::pendingNote() const
{
    if (!m_transaction.hasKey(QStringLiteral("note")))
        return m_detail.note;
    return m_transaction.pendingValue(QStringLiteral("note"));
}

bool ConfigController::pendingAutostart() const
{
    if (!m_transaction.hasKey(QStringLiteral("autostart")))
        return m_detail.autostart;
    return m_transaction.pendingValue(QStringLiteral("autostart")) == QLatin1String("true");
}

QStringList ConfigController::pendingBootOrder() const
{
    if (!m_transaction.hasKey(QStringLiteral("boot")))
        return m_detail.bootOrder;
    return m_transaction.pendingValue(QStringLiteral("boot"))
        .split(QLatin1Char(','), Qt::SkipEmptyParts);
}

bool ConfigController::snapshotAllowed() const
{
    if (!m_loaded)
        return false;
    if (m_probeDone)
        return m_probeAllowed;
    capability::SnapshotFacts facts;
    facts.firmware = m_detail.uefi ? capability::FirmwareKind::UefiPflash
                                   : capability::FirmwareKind::Bios;
    facts.state = gateState(m_detail.state);
    facts.hasRawDisk = m_detail.hasRawDisk;
    facts.hasHostdev = m_detail.hasHostdev;
    return capability::snapshotCapability(facts).allowed;
}

QString ConfigController::snapshotGateReason() const
{
    if (!m_loaded)
        return QString();
    if (m_probeDone) {
        return m_probeAllowed
            ? QStringLiteral("快照可用（运行时探测通过）。")
            : QStringLiteral("运行时探测未通过：%1").arg(m_probeReason);
    }
    capability::SnapshotFacts facts;
    facts.firmware = m_detail.uefi ? capability::FirmwareKind::UefiPflash
                                   : capability::FirmwareKind::Bios;
    facts.state = gateState(m_detail.state);
    facts.hasRawDisk = m_detail.hasRawDisk;
    facts.hasHostdev = m_detail.hasHostdev;
    const capability::SnapshotCapability cap = capability::snapshotCapability(facts);
    if (cap.allowed)
        return QStringLiteral("快照可用（判定来源：静态能力表，未做实例探测）。");
    return QStringLiteral("快照不可用：%1").arg(cap.reason);
}

int ConfigController::snapshotCount() const
{
    return m_snapshots.size();
}

QString ConfigController::spiceFolder() const
{
    return m_domain.isEmpty() ? QString() : sharelogic::spiceFolder(m_domain);
}

QString ConfigController::smbFolder() const
{
    return m_domain.isEmpty() ? QString() : sharelogic::smbFolder(m_domain);
}

QString ConfigController::smbUrl() const
{
    if (m_domain.isEmpty())
        return QString();
    const QString host = sharelogic::hostShareAddress();
    if (host.isEmpty())
        return QString();
    return sharelogic::windowsUncPath(host, sharelogic::shareName(m_domain));
}

int ConfigController::cloneRequiredGiB() const
{
    return int(domaincopy::requiredGiB(m_detail.disks));
}

void ConfigController::openConfig(const QString &domain)
{
    if (domain.isEmpty())
        return;
    // 切换配置对象时收起上一次尚未关闭的系统文件对话框，避免把旧 VM 的选择回填到新页面。
    if (m_fileDialog && m_fileDialog->busy())
        m_fileDialog->close();
    m_domain = domain;
    m_loaded = false;
    m_statusMessage.clear();
    m_probeDone = false;
    m_probeAllowed = false;
    m_probeReason.clear();
    m_transaction.clear();
    emit domainChanged();
    emit detailChanged();
    emit transactionChanged();
    emit shareChanged();
    emit configOpened(domain);
    if (m_libvirt) {
        m_libvirt->requestDomainDetail(domain);
        m_libvirt->requestSnapshots(domain);
        m_libvirt->requestPools();
    }
}

void ConfigController::closeConfig()
{
    if (m_fileDialog && m_fileDialog->busy())
        m_fileDialog->close();
    // 内容保留供再次打开秒显；下次 openConfig() 会重新请求。
}

void ConfigController::reload()
{
    if (m_domain.isEmpty() || !m_libvirt)
        return;
    m_libvirt->requestDomainDetail(m_domain);
    m_libvirt->requestSnapshots(m_domain);
    m_libvirt->requestPools();
}

void ConfigController::setPendingVcpu(int value)
{
    m_transaction.setPending(QStringLiteral("vcpu"), QString::number(value));
    emitTransactionChanged();
}

void ConfigController::setPendingMemory(int value)
{
    m_transaction.setPending(QStringLiteral("memory"), QString::number(value));
    emitTransactionChanged();
}

void ConfigController::setPendingVideo(const QString &model)
{
    m_transaction.setPending(QStringLiteral("video"), model);
    emitTransactionChanged();
}

void ConfigController::setPendingNote(const QString &note)
{
    m_transaction.setPending(QStringLiteral("note"), note);
    emitTransactionChanged();
}

void ConfigController::setPendingAutostart(bool enabled)
{
    m_transaction.setPending(QStringLiteral("autostart"),
                             enabled ? QStringLiteral("true") : QStringLiteral("false"));
    emitTransactionChanged();
}

void ConfigController::setPendingBootOrder(const QStringList &devices)
{
    m_transaction.setPending(QStringLiteral("boot"), devices.join(QLatin1Char(',')));
    emitTransactionChanged();
}

void ConfigController::moveBootDevice(int index, int delta)
{
    QStringList devices = pendingBootOrder();
    const int target = index + delta;
    if (index < 0 || index >= devices.size() || target < 0 || target >= devices.size())
        return;
    devices.move(index, target);
    setPendingBootOrder(devices);
}

void ConfigController::discardChanges()
{
    m_transaction.revert();
    emit transactionChanged();
}

QString ConfigController::applyChanges()
{
    if (!m_transaction.isDirty())
        return QString();

    const QStringList keys = m_transaction.dirtyKeys();
    const bool computeDirty = keys.contains(QStringLiteral("vcpu"))
                              || keys.contains(QStringLiteral("memory"));
    const bool videoDirty = keys.contains(QStringLiteral("video"));
    const bool bootDirty = keys.contains(QStringLiteral("boot"));
    const bool noteDirty = keys.contains(QStringLiteral("note"));
    const bool autostartDirty = keys.contains(QStringLiteral("autostart"));

    QString problem;
    if (computeDirty) {
        problem = vmconfiglogic::computeError(pendingVcpu(), pendingMemory(),
                                              hostCores(), hostMemoryMiB());
    }
    if (problem.isEmpty() && videoDirty)
        problem = vmconfiglogic::videoModelError(pendingVideo());
    if (problem.isEmpty() && bootDirty)
        problem = vmconfiglogic::bootOrderError(pendingBootOrder());
    if (!problem.isEmpty()) {
        setStatus(problem);
        emit applyRejected(problem);
        return problem;
    }

    if (computeDirty) {
        const bool reboot = m_detail.state == vmstate::PowerState::Running;
        QVariantMap args;
        args.insert(QStringLiteral("vcpu"), pendingVcpu());
        args.insert(QStringLiteral("memoryMiB"), pendingMemory());
        args.insert(QStringLiteral("reboot"), reboot);
        if (m_libvirt)
            m_libvirt->applyComputeConfig(m_domain, pendingVcpu(), pendingMemory(), reboot);
        dispatch(QStringLiteral("applyComputeConfig"), args);
        m_detail.vcpu = pendingVcpu();
        m_detail.memoryMiB = pendingMemory();
    }
    if (videoDirty) {
        QVariantMap args;
        args.insert(QStringLiteral("model"), pendingVideo());
        if (m_libvirt)
            m_libvirt->setVideoModel(m_domain, pendingVideo());
        dispatch(QStringLiteral("setVideoModel"), args);
        m_detail.videoModel = pendingVideo();
    }
    if (bootDirty) {
        const QStringList devices = pendingBootOrder();
        QVariantMap args;
        QVariantList list;
        for (const QString &device : devices)
            list << device;
        args.insert(QStringLiteral("devices"), list);
        if (m_libvirt)
            m_libvirt->setBootOrder(m_domain, devices);
        dispatch(QStringLiteral("setBootOrder"), args);
        m_detail.bootOrder = devices;
    }
    if (noteDirty) {
        QVariantMap args;
        args.insert(QStringLiteral("note"), pendingNote());
        if (m_libvirt)
            m_libvirt->setNote(m_domain, pendingNote());
        dispatch(QStringLiteral("setNote"), args);
        m_detail.note = pendingNote();
    }
    if (autostartDirty) {
        QVariantMap args;
        args.insert(QStringLiteral("enabled"), pendingAutostart());
        if (m_libvirt)
            m_libvirt->setAutostart(m_domain, pendingAutostart());
        dispatch(QStringLiteral("setAutostart"), args);
        m_detail.autostart = pendingAutostart();
    }

    m_transaction.markApplied();
    emit detailChanged();
    emit transactionChanged();
    return QString();
}

QString ConfigController::addDisk(const QString &poolName, int sizeGiB)
{
    if (!isShutoff())
        return QStringLiteral("请先关机再修改磁盘。");
    if (poolName.trimmed().isEmpty())
        return QStringLiteral("请选择存储池。");
    if (sizeGiB <= 0)
        return QStringLiteral("磁盘容量必须大于 0。");
    QVariantMap args;
    args.insert(QStringLiteral("pool"), poolName);
    args.insert(QStringLiteral("sizeGiB"), sizeGiB);
    if (m_libvirt)
        m_libvirt->addDisk(m_domain, poolName, sizeGiB);
    dispatch(QStringLiteral("addDisk"), args);
    return QString();
}

QString ConfigController::removeDisk(const QString &target, bool deleteVolume)
{
    if (!isShutoff())
        return QStringLiteral("请先关机再修改磁盘。");
    if (target.trimmed().isEmpty())
        return QStringLiteral("请先选择要移除的磁盘。");
    QVariantMap args;
    args.insert(QStringLiteral("target"), target);
    args.insert(QStringLiteral("deleteVolume"), deleteVolume);
    if (m_libvirt)
        m_libvirt->removeDisk(m_domain, target, deleteVolume);
    dispatch(QStringLiteral("removeDisk"), args);
    return QString();
}

QString ConfigController::resizeDisk(const QString &target, qint64 newCapacityGiB)
{
    if (!isShutoff())
        return QStringLiteral("请先关机再调整磁盘。");
    const libvirtdata::DiskInfo *disk = nullptr;
    for (const libvirtdata::DiskInfo &item : m_detail.disks) {
        if (item.target == target) {
            disk = &item;
            break;
        }
    }
    if (!disk)
        return QStringLiteral("未找到磁盘 %1。").arg(target);
    if (newCapacityGiB <= disk->capacityGiB)
        return QStringLiteral("新容量必须大于当前容量（%1 GiB）。").arg(disk->capacityGiB);
    const capability::ResizeRule rule =
        capability::resizeRule(m_detail.snapshotCount, disk->capacityGiB, newCapacityGiB);
    if (!rule.allowed)
        return rule.reason;
    QVariantMap args;
    args.insert(QStringLiteral("target"), target);
    args.insert(QStringLiteral("capacityGiB"), newCapacityGiB);
    if (m_libvirt)
        m_libvirt->resizeDisk(m_domain, target,
                              newCapacityGiB * 1024LL * 1024LL * 1024LL);
    dispatch(QStringLiteral("resizeDisk"), args);
    return QString();
}

QString ConfigController::migrateDisks(const QString &targetPool, bool deleteOld)
{
    if (!isShutoff())
        return QStringLiteral("请先关机再迁移存储。");
    if (targetPool.trimmed().isEmpty())
        return QStringLiteral("请选择目标存储池。");
    QVariantMap args;
    args.insert(QStringLiteral("pool"), targetPool);
    args.insert(QStringLiteral("deleteOld"), deleteOld);
    if (m_libvirt)
        m_libvirt->migrateDisks(m_domain, targetPool, deleteOld);
    dispatch(QStringLiteral("migrateDisks"), args);
    return QString();
}

QString ConfigController::insertMedia(const QString &isoPath)
{
    if (isoPath.trimmed().isEmpty())
        return QStringLiteral("请选择 ISO 文件。");
    // 清掉上一次操作的提示，保证 CD/DVD 页的「挂载中 → 成功/失败」状态机不会读到陈旧文案。
    setStatus(QString());
    QVariantMap args;
    args.insert(QStringLiteral("path"), isoPath);
    if (m_libvirt)
        m_libvirt->changeMedia(m_domain, isoPath);
    dispatch(QStringLiteral("changeMedia"), args);
    return QString();
}

QString ConfigController::ejectMedia()
{
    setStatus(QString());
    if (m_libvirt)
        m_libvirt->ejectMedia(m_domain);
    dispatch(QStringLiteral("ejectMedia"), QVariantMap());
    return QString();
}

void ConfigController::browseIsoFile(const QString &title, const QString &startDir,
                                     const QString &selectedPath, const QStringList &nameFilters)
{
    if (m_domain.isEmpty()) {
        emit isoFileDialogFailed(tr("请先选择虚拟机。"));
        return;
    }
    if (!m_fileDialog) {
        m_fileDialog = new SystemFileDialog(this);
        connect(m_fileDialog, &SystemFileDialog::fileSelected, this,
                [this](const QString &path) { emit isoFileDialogSelected(path); });
        connect(m_fileDialog, &SystemFileDialog::cancelled, this,
                &ConfigController::isoFileDialogRejected);
        connect(m_fileDialog, &SystemFileDialog::failed, this,
                &ConfigController::isoFileDialogFailed);
    }
    if (m_fileDialog->busy()) {
        qWarning() << "[ConfigController] browseIsoFile ignored: file dialog already open";
        return;
    }
    m_fileDialog->open(title, startDir, nameFilters, selectedPath);
}

void ConfigController::setFileDialogServiceForTest(const QString &serviceName)
{
    if (!m_fileDialog) {
        m_fileDialog = new SystemFileDialog(this);
        connect(m_fileDialog, &SystemFileDialog::fileSelected, this,
                [this](const QString &path) { emit isoFileDialogSelected(path); });
        connect(m_fileDialog, &SystemFileDialog::cancelled, this,
                &ConfigController::isoFileDialogRejected);
        connect(m_fileDialog, &SystemFileDialog::failed, this,
                &ConfigController::isoFileDialogFailed);
    }
    m_fileDialog->setServiceName(serviceName);
}

SystemFileDialog *ConfigController::ensureDirDialog()
{
    if (!m_dirDialog) {
        m_dirDialog = new SystemFileDialog(this);
        connect(m_dirDialog, &SystemFileDialog::directorySelected, this,
                [this](const QString &path) { emit directoryDialogSelected(path); });
        connect(m_dirDialog, &SystemFileDialog::cancelled, this,
                &ConfigController::directoryDialogRejected);
        connect(m_dirDialog, &SystemFileDialog::failed, this,
                &ConfigController::directoryDialogFailed);
    }
    return m_dirDialog;
}

void ConfigController::browseDirectory(const QString &title, const QString &startDir,
                                       const QString &selectedPath)
{
    SystemFileDialog *dlg = ensureDirDialog();
    if (dlg->busy()) {
        qWarning() << "[ConfigController] browseDirectory ignored: directory dialog already open";
        return;
    }
    dlg->openDirectory(title, startDir, selectedPath);
}

void ConfigController::setDirFileDialogServiceForTest(const QString &serviceName)
{
    ensureDirDialog()->setServiceName(serviceName);
}

SystemFileDialog *ConfigController::ensureLocalFileDialog()
{
    if (!m_localFileDialog) {
        m_localFileDialog = new SystemFileDialog(this);
        connect(m_localFileDialog, &SystemFileDialog::fileSelected, this,
                [this](const QString &path) { emit localFileDialogSelected(path); });
        connect(m_localFileDialog, &SystemFileDialog::cancelled, this,
                &ConfigController::localFileDialogRejected);
        connect(m_localFileDialog, &SystemFileDialog::failed, this,
                &ConfigController::localFileDialogFailed);
    }
    return m_localFileDialog;
}

void ConfigController::browseLocalFile(const QString &title, const QString &startDir,
                                       const QStringList &nameFilters,
                                       const QString &selectedPath)
{
    SystemFileDialog *dlg = ensureLocalFileDialog();
    if (dlg->busy()) {
        qWarning() << "[ConfigController] browseLocalFile ignored: file dialog already open";
        return;
    }
    dlg->open(title, startDir, nameFilters, selectedPath);
}

void ConfigController::setLocalFileDialogServiceForTest(const QString &serviceName)
{
    ensureLocalFileDialog()->setServiceName(serviceName);
}

QVariantMap ConfigController::isoFileInfo(const QString &path) const
{
    const QString cleaned = QDir::cleanPath(path.trimmed());
    const QFileInfo info(cleaned);
    const bool exists = !cleaned.isEmpty() && info.exists() && info.isFile();
    const QString suffix = info.suffix();
    QVariantMap map;
    map.insert(QStringLiteral("path"), cleaned);
    map.insert(QStringLiteral("fileName"), info.fileName());
    map.insert(QStringLiteral("exists"), exists);
    map.insert(QStringLiteral("isIso"), exists && suffix.compare(QStringLiteral("iso"), Qt::CaseInsensitive) == 0);
    map.insert(QStringLiteral("sizeBytes"), exists ? info.size() : 0);
    map.insert(QStringLiteral("sizeText"), exists ? isolibrary::sizeText(info.size()) : QString());
    return map;
}

void ConfigController::setConfig(AppConfig *config)
{
    if (m_config == config)
        return;
    if (m_config)
        disconnect(m_config, nullptr, this, nullptr);
    m_config = config;
    if (m_config) {
        connect(m_config, &AppConfig::changed, this, [this](const QString &key) {
            if (key == QLatin1String("downloadDir"))
                emit guestToolsChanged();
        });
    }
    emit guestToolsChanged();
}

QString ConfigController::guestToolsCacheDir() const
{
    // downloadDir 配置有效时用作下载/缓存目录；否则沿用 AppDataLocation/guest-tools（所有虚拟机共用）。
    if (m_config) {
        const QString configured = settingslogic::normalizedDir(m_config->downloadDir());
        if (!configured.isEmpty())
            return configured;
    }
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty())
        base = QDir(QDir::homePath()).filePath(QStringLiteral(".local/share/kvm-assistant"));
    return QDir(base).filePath(QStringLiteral("guest-tools"));
}

QString ConfigController::guestToolsIsoFile() const
{
    return QDir(guestToolsCacheDir()).filePath(QStringLiteral("spice-guest-tools.iso"));
}

QString ConfigController::guestToolsMetaFile() const
{
    return QDir(guestToolsCacheDir()).filePath(QStringLiteral("tools.json"));
}

QJsonObject ConfigController::readGuestToolsMeta() const
{
    QFile file(guestToolsMetaFile());
    if (!file.open(QIODevice::ReadOnly))
        return QJsonObject();
    return QJsonDocument::fromJson(file.readAll()).object();
}

bool ConfigController::writeGuestToolsMeta(const QJsonObject &meta) const
{
    const QString dir = guestToolsCacheDir();
    if (!QDir().mkpath(dir))
        return false;
    QSaveFile file(guestToolsMetaFile());
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(QJsonDocument(meta).toJson(QJsonDocument::Compact));
    return file.commit();
}

void ConfigController::setGuestToolsState(bool busy, int percent, const QString &status,
                                         const QString &updateText)
{
    m_toolsBusy = busy;
    m_toolsPercent = qBound(0, percent, 100);
    m_toolsStatus = status;
    if (!updateText.isNull())
        m_toolsUpdateText = updateText;
    emit guestToolsChanged();
}

QString ConfigController::guestToolsIsoPath() const
{
    const QString path = guestToolsIsoFile();
    return QFileInfo::exists(path) ? path : QString();
}

QString ConfigController::guestToolsCacheText() const
{
    const QFileInfo info(guestToolsIsoFile());
    if (!info.exists() || !info.isFile())
        return QString();
    const qint64 mib = info.size() / (1024 * 1024);
    return QStringLiteral("%1 · %2 MiB")
        .arg(info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm")))
        .arg(mib);
}

QString ConfigController::mountGuestTools()
{
    const QString path = guestToolsIsoPath();
    if (path.isEmpty()) {
        return QStringLiteral("尚未下载 Windows 客户机工具盘：请点击“下载工具盘”，"
                              "或 Linux 客户机改用下方安装命令。");
    }
    return insertMedia(path);
}

QString ConfigController::downloadGuestTools()
{
    if (m_toolsBusy)
        return QStringLiteral("已有工具盘任务在进行，请稍候。");
    QString program;
    QStringList prefix;
    if (!findIsoCreator(&program, &prefix))
        return QStringLiteral("未找到 genisoimage / mkisofs / xorriso，无法生成工具盘。");
    const QString dir = guestToolsCacheDir();
    if (!QDir().mkpath(dir))
        return QStringLiteral("无法创建缓存目录：%1").arg(dir);
    if (!m_toolsNetwork)
        m_toolsNetwork = new QNetworkAccessManager(this);

    m_toolsCancelled = false;
    m_toolsIndex = 0;
    m_toolsFileMeta = QJsonArray();
    setGuestToolsState(true, 0,
                       QStringLiteral("正在准备下载 %1/%2：%3")
                           .arg(1).arg(guestToolsUrls().size()).arg(guestToolsNames().first()),
                       QString());
    startNextGuestToolsDownload();
    return QString();
}

void ConfigController::startNextGuestToolsDownload()
{
    if (m_toolsCancelled)
        return;
    if (m_toolsIndex >= guestToolsUrls().size()) {
        finishGuestToolsDownload();
        return;
    }
    const QString target = QDir(guestToolsCacheDir()).filePath(guestToolsNames().at(m_toolsIndex));
    m_toolsSave = new QSaveFile(target, this);
    if (!m_toolsSave->open(QIODevice::WriteOnly)) {
        const QString error = m_toolsSave->errorString();
        delete m_toolsSave;
        m_toolsSave = nullptr;
        setGuestToolsState(false, 0, QStringLiteral("无法写入缓存文件：%1").arg(error));
        return;
    }

    QNetworkRequest request{QUrl(guestToolsUrls().at(m_toolsIndex))};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KVM-Assistant/2.0"));
    m_toolsReply = m_toolsNetwork->get(request);
    const int index = m_toolsIndex;

    connect(m_toolsReply, &QNetworkReply::readyRead, this, [this] {
        if (m_toolsSave && m_toolsReply)
            m_toolsSave->write(m_toolsReply->readAll());
    });
    connect(m_toolsReply, &QNetworkReply::downloadProgress, this,
            [this, index](qint64 received, qint64 total) {
                const int filePercent = total > 0 ? int(received * 100 / total) : 0;
                const int overall = int((index * 100.0 + filePercent)
                                        / qMax(1, guestToolsUrls().size()));
                setGuestToolsState(true, overall,
                                   QStringLiteral("正在下载 %1/%2：%3")
                                       .arg(index + 1)
                                       .arg(guestToolsUrls().size())
                                       .arg(guestToolsNames().at(index)),
                                   QString());
            });
    connect(m_toolsReply, &QNetworkReply::finished, this, [this, index] {
        QNetworkReply *reply = m_toolsReply;
        m_toolsReply = nullptr;
        if (!reply)
            return;
        if (m_toolsCancelled) {
            if (m_toolsSave) {
                m_toolsSave->cancelWriting();
                delete m_toolsSave;
                m_toolsSave = nullptr;
            }
            reply->deleteLater();
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            const QString error = reply->errorString();
            reply->deleteLater();
            if (m_toolsSave) {
                m_toolsSave->cancelWriting();
                delete m_toolsSave;
                m_toolsSave = nullptr;
            }
            setGuestToolsState(false, 0, QStringLiteral("下载失败：%1").arg(error));
            return;
        }
        if (m_toolsSave) {
            m_toolsSave->write(reply->readAll());
            if (!m_toolsSave->commit()) {
                const QString error = m_toolsSave->errorString();
                delete m_toolsSave;
                m_toolsSave = nullptr;
                reply->deleteLater();
                setGuestToolsState(false, 0, QStringLiteral("保存安装包失败：%1").arg(error));
                return;
            }
            delete m_toolsSave;
            m_toolsSave = nullptr;
        }

        QJsonObject entry;
        entry.insert(QStringLiteral("name"), guestToolsNames().at(index));
        entry.insert(QStringLiteral("url"), guestToolsUrls().at(index));
        entry.insert(QStringLiteral("lastModified"),
                     QString::fromLatin1(reply->rawHeader("Last-Modified")));
        entry.insert(QStringLiteral("etag"), QString::fromLatin1(reply->rawHeader("ETag")));
        entry.insert(QStringLiteral("size"),
                     static_cast<double>(reply->header(QNetworkRequest::ContentLengthHeader)
                                             .toLongLong()));
        m_toolsFileMeta.append(entry);

        reply->deleteLater();
        ++m_toolsIndex;
        if (m_toolsIndex < guestToolsUrls().size()) {
            setGuestToolsState(true, m_toolsPercent,
                               QStringLiteral("正在下载 %1/%2：%3")
                                   .arg(m_toolsIndex + 1)
                                   .arg(guestToolsUrls().size())
                                   .arg(guestToolsNames().at(m_toolsIndex)),
                               QString());
        }
        startNextGuestToolsDownload();
    });
}

void ConfigController::finishGuestToolsDownload()
{
    setGuestToolsState(true, 100, QStringLiteral("正在生成工具盘…"), QString());
    startGuestToolsIsoBuild();
}

void ConfigController::startGuestToolsIsoBuild()
{
    QString program;
    QStringList args;
    if (!findIsoCreator(&program, &args)) {
        finishGuestToolsIsoBuild(false, QStringLiteral("未找到 ISO 生成工具，无法制作工具盘。"));
        return;
    }

    const QString cacheDir = guestToolsCacheDir();
    // 仅把安装包与 README 放入临时暂存目录，避免把 tools.json/旧 ISO 一并打进镜像。
    const QString stageDir = QDir(cacheDir).filePath(QStringLiteral(".iso-stage"));
    m_toolsStageDir = stageDir;
    m_toolsIsoTimedOut = false;
    QDir(stageDir).removeRecursively();
    if (!QDir().mkpath(stageDir)) {
        finishGuestToolsIsoBuild(false, QStringLiteral("无法创建工具盘暂存目录：%1").arg(stageDir));
        return;
    }
    for (const QString &name : guestToolsNames()) {
        const QString src = QDir(cacheDir).filePath(name);
        const QString dst = QDir(stageDir).filePath(name);
        if (!QFileInfo::exists(src)) {
            finishGuestToolsIsoBuild(false, QStringLiteral("缺少安装包：%1").arg(src));
            return;
        }
        if (!QFile::copy(src, dst)) {
            finishGuestToolsIsoBuild(false, QStringLiteral("复制安装包失败：%1").arg(name));
            return;
        }
    }
    QFile readme(QDir(stageDir).filePath(QStringLiteral("README.txt")));
    if (readme.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        readme.write("Windows SPICE 客户机工具\n"
                     "=====================\n"
                     "1. 运行 spice-guest-tools-latest.exe（剪贴板、自动分辨率）\n"
                     "2. 64 位系统运行 spice-webdavd-x64-latest.msi，32 位系统运行 x86 版本（共享目录）\n"
                     "3. 重启客户机\n\n"
                     "Windows 98/XP 不支持以上工具，请使用 SMB 共享或 USB 直通。\n");
        readme.close();
    }

    const QString isoPath = guestToolsIsoFile();
    QFile::remove(isoPath);
    args << QStringLiteral("-o") << isoPath << stageDir;

    // 异步 QProcess：不在 GUI 线程同步等待 60 秒，生成期间界面保持响应。
    m_toolsProcess = new QProcess(this);
    QProcess *process = m_toolsProcess;
    connect(process, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus status) {
        if (!m_toolsProcess)
            return;
        if (m_toolsCancelled) {
            finishGuestToolsIsoBuild(false, QString());
            return;
        }
        if (m_toolsIsoTimedOut) {
            finishGuestToolsIsoBuild(false, QStringLiteral("生成工具盘超时。"));
            return;
        }
        if (status != QProcess::NormalExit || exitCode != 0) {
            const QString detail = QString::fromLocal8Bit(
                m_toolsProcess->readAllStandardError()).trimmed();
            finishGuestToolsIsoBuild(false,
                                     QStringLiteral("生成工具盘失败：%1").arg(detail));
            return;
        }
        finishGuestToolsIsoBuild(true, QString());
    });
    connect(process, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error) {
        if (!m_toolsProcess || error != QProcess::FailedToStart)
            return;
        const QString detail = m_toolsProcess->errorString();
        finishGuestToolsIsoBuild(false,
                                 QStringLiteral("无法启动 ISO 生成工具：%1").arg(detail));
    });
    QTimer::singleShot(60000, process, [this, process]() {
        if (m_toolsProcess == process && process->state() != QProcess::NotRunning) {
            m_toolsIsoTimedOut = true;
            process->kill();
        }
    });
    process->start(program, args);
}

void ConfigController::finishGuestToolsIsoBuild(bool ok, const QString &error)
{
    QProcess *process = m_toolsProcess;
    m_toolsProcess = nullptr;
    if (process) {
        process->disconnect(this);
        if (process->state() != QProcess::NotRunning)
            process->kill();
        process->deleteLater();
    }
    const QString stageDir = m_toolsStageDir;
    m_toolsStageDir.clear();
    if (!stageDir.isEmpty())
        QDir(stageDir).removeRecursively();
    if (m_toolsCancelled)
        return;
    if (!ok) {
        setGuestToolsState(false, 0, error);
        return;
    }

    const QString isoPath = guestToolsIsoFile();
    QJsonObject meta;
    meta.insert(QStringLiteral("downloadedAt"),
                QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    meta.insert(QStringLiteral("files"), m_toolsFileMeta);
    writeGuestToolsMeta(meta);
    setGuestToolsState(false, 100,
                       QStringLiteral("工具盘已下载并生成：%1；可点击“安装 / 检测”挂载到光驱。")
                           .arg(isoPath),
                       QString());
    dispatch(QStringLiteral("downloadGuestTools"), QVariantMap{{QStringLiteral("path"), isoPath}});
}

QString ConfigController::checkGuestToolsUpdate()
{
    if (m_toolsBusy)
        return QStringLiteral("已有工具盘任务在进行，请稍候。");
    if (guestToolsIsoPath().isEmpty())
        return QStringLiteral("尚未下载工具盘，请先点击“下载工具盘”。");
    const QJsonArray files = readGuestToolsMeta().value(QStringLiteral("files")).toArray();
    if (files.isEmpty())
        return QStringLiteral("工具盘没有下载记录，无法判断版本；可重新下载获取最新版本。");
    if (!m_toolsNetwork)
        m_toolsNetwork = new QNetworkAccessManager(this);
    m_checkIndex = 0;
    m_checkChanged = 0;
    m_checkFailed = 0;
    setGuestToolsState(true, 0, QStringLiteral("正在检查工具更新…"),
                       QStringLiteral("正在检查工具更新…"));
    startNextGuestToolsCheck();
    return QString();
}

void ConfigController::startNextGuestToolsCheck()
{
    if (m_checkIndex >= guestToolsUrls().size()) {
        const int changed = m_checkChanged;
        const int failed = m_checkFailed;
        QString text;
        if (changed > 0) {
            text = QStringLiteral("发现 %1 个安装包在上游有更新（共检查 %2 个），可重新下载工具盘。")
                       .arg(changed).arg(guestToolsUrls().size());
        } else if (failed > 0) {
            text = QStringLiteral("部分安装包无法检查更新（网络错误或缺少下载记录）。");
        } else {
            text = QStringLiteral("工具盘已是上游最新版本。");
        }
        setGuestToolsState(false, 0, text, text);
        dispatch(QStringLiteral("checkGuestToolsUpdate"),
                 QVariantMap{{QStringLiteral("changed"), changed},
                             {QStringLiteral("failed"), failed}});
        return;
    }
    QNetworkRequest request{QUrl(guestToolsUrls().at(m_checkIndex))};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KVM-Assistant/2.0"));
    m_toolsReply = m_toolsNetwork->head(request);
    const int index = m_checkIndex;
    connect(m_toolsReply, &QNetworkReply::finished, this, [this, index] {
        QNetworkReply *reply = m_toolsReply;
        m_toolsReply = nullptr;
        if (!reply)
            return;
        if (reply->error() != QNetworkReply::NoError) {
            ++m_checkFailed;
        } else {
            QJsonObject stored;
            const QJsonArray files = readGuestToolsMeta().value(QStringLiteral("files")).toArray();
            for (const QJsonValue &value : files) {
                const QJsonObject object = value.toObject();
                if (object.value(QStringLiteral("name")).toString() == guestToolsNames().at(index)) {
                    stored = object;
                    break;
                }
            }
            const QString lastModified = QString::fromLatin1(reply->rawHeader("Last-Modified"));
            const QString etag = QString::fromLatin1(reply->rawHeader("ETag"));
            const qint64 size = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
            bool compared = false;
            bool changed = false;
            if (!stored.isEmpty()) {
                const QString oldLastModified =
                    stored.value(QStringLiteral("lastModified")).toString();
                const QString oldEtag = stored.value(QStringLiteral("etag")).toString();
                const qint64 oldSize =
                    static_cast<qint64>(stored.value(QStringLiteral("size")).toDouble());
                if (!lastModified.isEmpty() && !oldLastModified.isEmpty()) {
                    compared = true;
                    changed = lastModified != oldLastModified;
                } else if (!etag.isEmpty() && !oldEtag.isEmpty()) {
                    compared = true;
                    changed = etag != oldEtag;
                } else if (size > 0 && oldSize > 0) {
                    compared = true;
                    changed = size != oldSize;
                }
            }
            if (!compared)
                ++m_checkFailed;
            else if (changed)
                ++m_checkChanged;
        }
        reply->deleteLater();
        ++m_checkIndex;
        startNextGuestToolsCheck();
    });
}

void ConfigController::cancelGuestTools()
{
    if (!m_toolsBusy)
        return;
    m_toolsCancelled = true;
    if (m_toolsReply) {
        QNetworkReply *reply = m_toolsReply;
        m_toolsReply = nullptr;
        disconnect(reply, nullptr, this, nullptr);
        reply->abort();
        reply->deleteLater();
    }
    if (m_toolsSave) {
        m_toolsSave->cancelWriting();
        delete m_toolsSave;
        m_toolsSave = nullptr;
    }
    if (m_toolsProcess) {
        if (m_toolsProcess->state() != QProcess::NotRunning)
            m_toolsProcess->kill();
        else
            finishGuestToolsIsoBuild(false, QString());
    }
    setGuestToolsState(false, 0, QStringLiteral("已取消工具盘任务。"));
}

QString ConfigController::addNic(const QString &model, const QString &mac,
                                 const QString &network)
{
    const QString problem = vmconfiglogic::nicError(m_detail.nics.size(), model, mac);
    if (!problem.isEmpty())
        return problem;
    if (network.trimmed().isEmpty())
        return QStringLiteral("网络不能为空。");
    QVariantMap args;
    args.insert(QStringLiteral("model"), model);
    args.insert(QStringLiteral("mac"), mac);
    args.insert(QStringLiteral("network"), network);
    if (m_libvirt)
        m_libvirt->addNic(m_domain, model, mac, network);
    dispatch(QStringLiteral("addNic"), args);
    return QString();
}

QString ConfigController::removeNic(const QString &mac)
{
    if (mac.trimmed().isEmpty())
        return QStringLiteral("请先选择要移除的网卡。");
    QVariantMap args;
    args.insert(QStringLiteral("mac"), mac);
    if (m_libvirt)
        m_libvirt->removeNic(m_domain, mac);
    dispatch(QStringLiteral("removeNic"), args);
    return QString();
}

QString ConfigController::setNicNetwork(const QString &mac, const QString &network)
{
    if (mac.trimmed().isEmpty())
        return QStringLiteral("请先选择要修改的网卡。");
    if (network.trimmed().isEmpty())
        return QStringLiteral("请选择连接方式。");
    QVariantMap args;
    args.insert(QStringLiteral("mac"), mac);
    args.insert(QStringLiteral("network"), network);
    if (m_libvirt)
        m_libvirt->setNicNetwork(m_domain, mac, network);
    dispatch(QStringLiteral("setNicNetwork"), args);
    return QString();
}

void ConfigController::connectNat()
{
    if (m_libvirt)
        m_libvirt->connectNat(m_domain);
    dispatch(QStringLiteral("connectNat"), QVariantMap());
}

void ConfigController::connectHostOnly()
{
    if (m_libvirt)
        m_libvirt->connectHostOnly(m_domain);
    dispatch(QStringLiteral("connectHostOnly"), QVariantMap());
}

void ConfigController::probeSnapshot()
{
    if (!isShutoff()) {
        setStatus(QStringLiteral("请先关机再检测快照能力。"));
        return;
    }
    if (m_libvirt)
        m_libvirt->probeSnapshot(m_domain);
    dispatch(QStringLiteral("probeSnapshot"), QVariantMap());
}

QString ConfigController::cloneDomain(const QString &newName, const QString &targetPool,
                                      bool linked)
{
    if (!isShutoff())
        return QStringLiteral("请先关机再克隆。");
    const QString name = newName.trimmed();
    if (name.isEmpty())
        return QStringLiteral("请输入新虚拟机名称。");
    QString pool = targetPool.trimmed();
    if (pool.isEmpty()) {
        const qint64 required = domaincopy::requiredGiB(m_detail.disks);
        for (const libvirtdata::PoolDetail &item : m_pools) {
            if (item.availableGiB >= required) {
                pool = item.name;
                break;
            }
        }
        if (pool.isEmpty())
            return QStringLiteral("没有满足空间要求的目标池（需要约 %1 GiB）。").arg(required);
    }
    QVariantMap args;
    args.insert(QStringLiteral("newName"), name);
    args.insert(QStringLiteral("pool"), pool);
    args.insert(QStringLiteral("linked"), linked);
    if (m_libvirt) {
        if (linked)
            m_libvirt->cloneDomainLinked(m_domain, name, pool);
        else
            m_libvirt->cloneDomain(m_domain, name, pool);
    }
    dispatch(QStringLiteral("cloneDomain"), args);
    return QString();
}

void ConfigController::exportDisks(const QString &destDir)
{
    if (!isShutoff()) {
        setStatus(QStringLiteral("请先关机再备份导出。"));
        return;
    }
    if (destDir.trimmed().isEmpty()) {
        setStatus(QStringLiteral("请选择备份导出目录。"));
        return;
    }
    QVariantMap args;
    args.insert(QStringLiteral("destDir"), destDir);
    if (m_libvirt)
        m_libvirt->exportDomainDisks(m_domain, destDir);
    dispatch(QStringLiteral("exportDomainDisks"), args);
}

void ConfigController::sendCad()
{
    if (m_libvirt)
        m_libvirt->sendKey(m_domain, QStringLiteral("ctrl+alt+Delete"));
    dispatch(QStringLiteral("sendKey"), QVariantMap{{QStringLiteral("combo"),
                                                     QStringLiteral("ctrl+alt+Delete")}});
}

void ConfigController::setSpiceFolder(const QString &path)
{
    if (m_domain.isEmpty())
        return;
    if (sharelogic::setSpiceFolder(m_domain, path))
        emit shareChanged();
}

void ConfigController::setSmbFolder(const QString &path)
{
    if (m_domain.isEmpty())
        return;
    if (sharelogic::setSmbFolder(m_domain, path))
        emit shareChanged();
}

QString ConfigController::validateFolder(const QString &path) const
{
    return sharelogic::validateFolder(path, false);
}

void ConfigController::setProbeOverride(bool done, bool allowed, const QString &reason)
{
    m_probeDone = done;
    m_probeAllowed = allowed;
    m_probeReason = reason;
    emit detailChanged();
}

void ConfigController::onDomainDetailReady(const QString &name,
                                           const libvirtdata::DomainDetail &detail)
{
    if (name != m_domain || m_domain.isEmpty())
        return;
    m_detail = detail;
    m_loaded = true;
    resetTransactionFromDetail();
    emit detailChanged();
    emit shareChanged();
    emit transactionChanged();
}

void ConfigController::onSnapshotsReady(
    const QString &name, const QVector<libvirtdata::SnapshotInfo> &snapshots)
{
    if (name != m_domain || m_domain.isEmpty())
        return;
    m_snapshots = snapshots;
    emit snapshotsChanged();
}

void ConfigController::onPoolsReady(const QVector<libvirtdata::PoolDetail> &pools)
{
    m_pools = pools;
    emit poolsChanged();
}

void ConfigController::onOperationFinished(bool ok, const QString &message)
{
    setStatus(message);
    if (ok && m_loaded && m_libvirt)
        m_libvirt->requestDomainDetail(m_domain);
}

void ConfigController::onReadFailed(const QString &target, const QString &message)
{
    if (target == m_domain)
        setStatus(message);
}

void ConfigController::resetTransactionFromDetail()
{
    m_transaction.clear();
    m_transaction.setApplied(QStringLiteral("vcpu"), QStringLiteral("CPU 核心数"),
                             QString::number(qMax(1, m_detail.vcpu)));
    m_transaction.setApplied(QStringLiteral("memory"), QStringLiteral("内存"),
                             QString::number(qMax(256, m_detail.memoryMiB)));
    m_transaction.setApplied(QStringLiteral("video"), QStringLiteral("显卡"),
                             m_detail.videoModel.isEmpty() ? QStringLiteral("qxl")
                                                           : m_detail.videoModel);
    m_transaction.setApplied(QStringLiteral("note"), QStringLiteral("备注"), m_detail.note);
    m_transaction.setApplied(QStringLiteral("autostart"), QStringLiteral("开机自启"),
                             m_detail.autostart ? QStringLiteral("true")
                                                : QStringLiteral("false"));
    m_transaction.setApplied(QStringLiteral("boot"), QStringLiteral("引导顺序"),
                             m_detail.bootOrder.join(QLatin1Char(',')));
}

void ConfigController::emitTransactionChanged()
{
    emit transactionChanged();
}

void ConfigController::setStatus(const QString &message)
{
    if (m_statusMessage == message)
        return;
    m_statusMessage = message;
    emit statusMessageChanged();
}

void ConfigController::dispatch(const QString &action, const QVariantMap &args)
{
    emit actionDispatched(action, args);
}

const libvirtdata::SnapshotInfo *ConfigController::snapshotInfo(const QString &name) const
{
    for (const libvirtdata::SnapshotInfo &info : m_snapshots) {
        if (info.name == name)
            return &info;
    }
    return nullptr;
}
