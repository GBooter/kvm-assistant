#include "vmcontroller.h"

#include "base/appconfig.h"
#include "base/domaincopy.h"
#include "base/helperclient.h"
#include "base/importlogic.h"
#include "base/libvirtservice.h"
#include "base/vmstate.h"
#include "shellstate.h"
#include "vmlistmodel.h"

#include <QDateTime>
#include <QDebug>
#include <QSet>
#include <QFileInfo>
#include <QSettings>
#include <QStringList>
#include <QVariantList>

#include <functional>

namespace {

vmstate::PowerState powerStateFromKey(const QString &key)
{
    if (key == QLatin1String("shutoff"))     return vmstate::PowerState::Shutoff;
    if (key == QLatin1String("running"))     return vmstate::PowerState::Running;
    if (key == QLatin1String("paused"))      return vmstate::PowerState::Paused;
    if (key == QLatin1String("pmsuspended")) return vmstate::PowerState::Pmsuspended;
    if (key == QLatin1String("crashed"))     return vmstate::PowerState::Crashed;
    return vmstate::PowerState::Unknown;
}

vmstate::PowerState powerStateFromInt(int state)
{
    switch (state) {
    case static_cast<int>(vmstate::PowerState::Shutoff):     return vmstate::PowerState::Shutoff;
    case static_cast<int>(vmstate::PowerState::Running):     return vmstate::PowerState::Running;
    case static_cast<int>(vmstate::PowerState::Paused):      return vmstate::PowerState::Paused;
    case static_cast<int>(vmstate::PowerState::Pmsuspended): return vmstate::PowerState::Pmsuspended;
    case static_cast<int>(vmstate::PowerState::Crashed):     return vmstate::PowerState::Crashed;
    default:                                                 return vmstate::PowerState::Unknown;
    }
}

} // namespace

VmController::VmController(ShellState *shell, LibvirtService *libvirt, QObject *parent)
    : QObject(parent)
    , m_shell(shell)
    , m_libvirt(libvirt)
    , m_model(new VmListModel(this))
{
    // 复用组织持久化（vmorg::Store 默认路径 AppDataLocation/vm-organization.json）。
    vmorg::Store store;
    m_model->setOrganization(store.load());

    if (m_shell) {
        connect(m_shell, &ShellState::selectedDomainChanged,
                this, &VmController::syncSelected);
    }
    if (m_libvirt) {
        connect(m_libvirt, &LibvirtService::snapshotReady,
                this, &VmController::onSnapshotReady);
        connect(m_libvirt, &LibvirtService::domainStateChanged,
                this, &VmController::onDomainStateChanged);
        connect(m_libvirt, &LibvirtService::connectionChanged,
                this, &VmController::onConnectionChanged);
        connect(m_libvirt, &LibvirtService::operationFinished,
                this, &VmController::onOperationFinished);
        connect(m_libvirt, &LibvirtService::importProgress,
                this, &VmController::onImportProgress);
        connect(m_libvirt, &LibvirtService::domainDetailReady,
                this, &VmController::onDomainDetailReady);
        connect(m_libvirt, &LibvirtService::domainCreated,
                this, &VmController::onDomainCreated);
        connect(m_libvirt, &LibvirtService::domainRenamed,
                this, &VmController::onDomainRenamed);
    }
    connect(m_model, &VmListModel::countChanged, this, &VmController::vmCountChanged);

    // 日志读取使用独立 HelperClient（pkexec read-vm-log），避免与 EnvController 的 helper 事务串扰。
    m_helper = new HelperClient(this);
    connect(m_helper, &HelperClient::finished, this,
            [this](HelperClient::Result result, const QString &output, const QString &error) {
                if (!m_logLoading)
                    return;
                m_logLoading = false;
                if (result == HelperClient::Result::Success) {
                    m_logText = output;
                } else if (result == HelperClient::Result::Cancelled) {
                    m_logError = QStringLiteral("已取消授权。");
                } else {
                    m_logError = error.isEmpty() ? output : error;
                    if (m_logError.isEmpty())
                        m_logError = QStringLiteral("读取日志失败。");
                }
                emit logChanged();
            });

    rebuildShellTree();
    syncSelected();
}

QObject *VmController::model() const { return m_model; }
int VmController::vmCount() const { return m_model->rowCount(); }
bool VmController::connected() const { return m_connected; }
QString VmController::connectionError() const { return m_connectionError; }
QString VmController::activeFolder() const { return m_activeFolder; }

void VmController::setActiveFolder(const QString &folder)
{
    if (m_activeFolder == folder)
        return;
    m_activeFolder = folder;
    m_model->setCurrentFolder(folder);
    rebuildShellTree();
    emit activeFolderChanged();
}

void VmController::applySnapshot(const libvirtdata::Snapshot &snapshot)
{
    m_model->setSnapshot(snapshot);
    // 快照刷新时同步元数据角色（osName 来自向导持久化；network/location/lastModified 来自详情缓存）。
    for (const libvirtdata::DomainInfo &domain : snapshot.domains)
        applyDomainMeta(domain.name);
    rebuildShellTree();
    syncSelected();
    syncTabs();
}

void VmController::refresh()
{
    if (m_libvirt)
        m_libvirt->refresh();
}

void VmController::openVm(const QString &domain)
{
    if (!m_shell)
        return;
    // 打开标签时刷新域详情（磁盘/显示/固件/快照数/网卡），供 VM 标签摘要展示。
    if (m_libvirt && !domain.isEmpty())
        m_libvirt->requestDomainDetail(domain);
    m_shell->selectDomain(domain);
    m_shell->openVmTab(domain);
}

QVariantMap VmController::info(const QString &domain) const
{
    QVariantMap map = m_model->infoFor(domain);
    if (map.isEmpty())
        return map;
    const auto it = m_detailCache.constFind(domain);
    if (it == m_detailCache.constEnd()) {
        map.insert(QStringLiteral("hasDetail"), false);
        return map;
    }
    const libvirtdata::DomainDetail &detail = it.value();
    map.insert(QStringLiteral("hasDetail"), true);
    // 磁盘：仅统计 device=disk 的本地磁盘（排除光驱）。
    int diskCount = 0;
    qint64 diskTotal = 0;
    QString firstBus;
    for (const libvirtdata::DiskInfo &disk : detail.disks) {
        if (disk.device == QLatin1String("cdrom"))
            continue;
        if (diskCount == 0)
            firstBus = disk.bus;
        ++diskCount;
        diskTotal += disk.capacityGiB;
    }
    map.insert(QStringLiteral("diskCount"), diskCount);
    map.insert(QStringLiteral("diskCapacityGiB"), diskTotal);
    map.insert(QStringLiteral("diskBus"), firstBus);
    map.insert(QStringLiteral("videoModel"), detail.videoModel);
    map.insert(QStringLiteral("uefi"), detail.uefi);
    map.insert(QStringLiteral("snapshotCount"), detail.snapshotCount);
    map.insert(QStringLiteral("nicCount"), detail.nics.size());
    map.insert(QStringLiteral("nicSource"), detail.nics.isEmpty()
                                                ? QString()
                                                : detail.nics.first().source);
    return map;
}

void VmController::moveVmToFolder(const QString &domain, const QString &folder)
{
    vmorg::Data org = m_model->organization();
    if (folder.isEmpty() || folder == QLatin1String(VmListModel::kAllFolders)
        || folder == QLatin1String(VmListModel::kUncategorized)
        || folder == QLatin1String(VmListModel::kFavorites)) {
        org.assignments.remove(domain);
    } else {
        org.assignments.insert(domain, folder);
    }
    m_model->setOrganization(org);
    m_store.save(org);
    rebuildShellTree();
}

void VmController::toggleFavorite(const QString &domain)
{
    vmorg::Data org = m_model->organization();
    if (org.favorites.contains(domain))
        org.favorites.removeAll(domain);
    else
        org.favorites.append(domain);
    m_model->setOrganization(org);
    m_store.save(org);
    rebuildShellTree();
}

void VmController::setFolderFilter(const QString &folder)
{
    m_activeFolder = folder;
    m_model->setCurrentFolder(folder);
    rebuildShellTree();
    emit activeFolderChanged();
}

namespace {
QStringList existingDomainNames(const VmListModel *model)
{
    QStringList names;
    if (!model)
        return names;
    for (int i = 0; i < model->rowCount(); ++i) {
        if (const libvirtdata::DomainInfo *info = model->domainAt(i))
            names << info->name;
    }
    return names;
}

QString osNameMetaKey(const QString &domain)
{
    return QStringLiteral("vmMeta/osName/") + domain;
}

QString persistedOsName(const QString &domain)
{
    QSettings settings;
    return settings.value(osNameMetaKey(domain), QString()).toString();
}
} // namespace

void VmController::applyDomainMeta(const QString &domain)
{
    if (!m_model || domain.isEmpty())
        return;
    VmListModel::Meta meta;
    meta.osName = persistedOsName(domain);
    const auto it = m_detailCache.constFind(domain);
    if (it != m_detailCache.constEnd()) {
        const libvirtdata::DomainDetail &detail = it.value();
        if (!detail.nics.isEmpty())
            meta.network = detail.nics.first().source;
        for (const libvirtdata::DiskInfo &disk : detail.disks) {
            if (disk.device == QLatin1String("cdrom") || disk.path.isEmpty())
                continue;
            meta.location = QFileInfo(disk.path).absolutePath();
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            constexpr qint64 kLastModifiedTtlMs = 30 * 1000;
            const auto cached = m_lastModifiedCache.constFind(disk.path);
            if (cached != m_lastModifiedCache.constEnd()
                && now - cached->checkedAtMs < kLastModifiedTtlMs) {
                meta.lastModified = cached->text;
            } else {
                QString text;
                const QFileInfo info(disk.path);
                if (info.exists() && info.lastModified().isValid())
                    text = info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
                m_lastModifiedCache.insert(disk.path, LastModifiedCache{now, text});
                meta.lastModified = text;
            }
            break;
        }
    }
    m_model->setDomainMeta(domain, meta);
}

QVariantMap VmController::inspectBackup(const QString &dir) const
{
    QVariantMap out;
    const importlogic::BackupInfo info = importlogic::inspectBackupDir(dir.trimmed());
    out.insert(QStringLiteral("ok"), info.ok);
    out.insert(QStringLiteral("error"), info.error);
    if (info.ok) {
        out.insert(QStringLiteral("domainName"), info.domainName);
        out.insert(QStringLiteral("diskCount"), info.disks.size());
        out.insert(QStringLiteral("uefi"), info.uefi);
        out.insert(QStringLiteral("defaultName"),
                   importlogic::defaultRestoreName(info.domainName, existingDomainNames(m_model)));
    }
    return out;
}

QString VmController::importBackup(const QString &dir, const QString &name, const QString &pool)
{
    if (m_importing)
        return QStringLiteral("已有导入任务正在进行");
    const importlogic::BackupInfo info = importlogic::inspectBackupDir(dir.trimmed());
    if (!info.ok)
        return info.error;
    const QString newName = name.trimmed();
    if (newName.isEmpty())
        return QStringLiteral("请输入新名称");
    const QString nameProblem = domaincopy::nameError(newName, existingDomainNames(m_model));
    if (!nameProblem.isEmpty())
        return nameProblem;
    const QString poolName = pool.trimmed();
    if (poolName.isEmpty())
        return QStringLiteral("请选择目标存储池");
    if (!m_libvirt)
        return QStringLiteral("libvirt 服务不可用");

    m_importing = true;
    m_importPercent = 0;
    m_importError.clear();
    m_importMessage = QStringLiteral("正在导入恢复…");
    emit importChanged();
    m_libvirt->importDomainBackup(dir.trimmed(), newName, poolName);
    return QString();
}

void VmController::cancelImport()
{
    if (m_importing && m_libvirt)
        m_libvirt->cancelCopy();
}

void VmController::onImportProgress(int percent, const QString &message)
{
    if (!m_importing)
        return;
    m_importPercent = qBound(0, percent, 100);
    if (!message.isEmpty())
        m_importMessage = message;
    emit importChanged();
}

QString VmController::renameVm(const QString &domain, const QString &newName)
{
    if (!m_libvirt || domain.isEmpty())
        return QStringLiteral("未选择虚拟机");
    const QString name = newName.trimmed();
    if (name.isEmpty())
        return QStringLiteral("请输入新名称");
    const QString problem = domaincopy::nameError(name, existingDomainNames(m_model));
    if (!problem.isEmpty())
        return problem;
    m_pendingVmOp = QStringLiteral("rename");
    m_pendingVmDomain = domain;
    m_libvirt->renameDomain(domain, name);
    return QString();
}

QString VmController::setVmNote(const QString &domain, const QString &note)
{
    if (!m_libvirt || domain.isEmpty())
        return QStringLiteral("未选择虚拟机");
    m_pendingVmOp = QStringLiteral("note");
    m_pendingVmDomain = domain;
    m_libvirt->setNote(domain, note);
    return QString();
}

QString VmController::cloneVm(const QString &domain, const QString &newName,
                              const QString &pool, bool linked)
{
    if (!m_libvirt || domain.isEmpty())
        return QStringLiteral("未选择虚拟机");
    const QVariantMap info = m_model->infoFor(domain);
    if (info.value(QStringLiteral("stateKey")).toString() != QLatin1String("shutoff"))
        return QStringLiteral("请先关机再克隆。");
    const QString name = newName.trimmed();
    if (name.isEmpty())
        return QStringLiteral("请输入新虚拟机名称。");
    const QString problem = domaincopy::nameError(name, existingDomainNames(m_model));
    if (!problem.isEmpty())
        return problem;
    const QString poolName = pool.trimmed();
    if (poolName.isEmpty())
        return QStringLiteral("请选择目标存储池。");
    m_pendingVmOp = QStringLiteral("clone");
    m_pendingVmDomain = domain;
    if (linked)
        m_libvirt->cloneDomainLinked(domain, name, poolName);
    else
        m_libvirt->cloneDomain(domain, name, poolName);
    return QString();
}

QString VmController::exportVm(const QString &domain, const QString &destDir)
{
    if (!m_libvirt || domain.isEmpty())
        return QStringLiteral("未选择虚拟机");
    const QVariantMap info = m_model->infoFor(domain);
    if (info.value(QStringLiteral("stateKey")).toString() != QLatin1String("shutoff"))
        return QStringLiteral("请先关机再备份导出。");
    if (destDir.trimmed().isEmpty())
        return QStringLiteral("请选择备份导出目录。");
    m_pendingVmOp = QStringLiteral("export");
    m_pendingVmDomain = domain;
    m_libvirt->exportDomainDisks(domain, destDir.trimmed());
    return QString();
}

QString VmController::removeVm(const QString &domain, bool removeDisks)
{
    if (!m_libvirt || domain.isEmpty())
        return QStringLiteral("未选择虚拟机");
    m_pendingVmOp = QStringLiteral("remove");
    m_pendingVmDomain = domain;
    m_libvirt->removeDomain(domain, removeDisks);
    return QString();
}

QString VmController::createFolder(const QString &name)
{
    return createFolderIn(name, QString());
}

QString VmController::createFolderIn(const QString &name, const QString &parent)
{
    const QString cleaned = name.trimmed();
    const QString parentId = parent.trimmed();
    vmorg::Data data = m_model->organization();

    auto folderById = [&data](const QString &id) -> const vmorg::Folder * {
        if (id.isEmpty())
            return nullptr;
        for (const vmorg::Folder &folder : data.folders) {
            if (vmorg::folderId(folder) == id)
                return &folder;
        }
        return nullptr;
    };
    if (!parentId.isEmpty() && !folderById(parentId))
        return QStringLiteral("父文件夹不存在");

    // 仅校验同一父级下是否重名：不同分支允许同名文件夹。
    const QString problem = vmorg::validateFolderName(cleaned, data.folders, parentId);
    if (!problem.isEmpty())
        return problem;

    // 优先沿用可读名称作为 id（兼容历史 objectName/数据），冲突时追加序号。
    QString baseId = cleaned;
    if (baseId == QLatin1String("__all__") || baseId == QLatin1String("__uncategorized__")
        || baseId == QLatin1String("__machine__")) {
        baseId += QLatin1String("#");
    }
    auto idInUse = [&data](const QString &id) {
        for (const vmorg::Folder &folder : data.folders) {
            if (vmorg::folderId(folder) == id)
                return true;
        }
        return false;
    };
    QString newId = baseId;
    int suffix = 2;
    while (idInUse(newId))
        newId = baseId + QLatin1Char('#') + QString::number(suffix++);

    vmorg::Folder folder;
    folder.name = cleaned;
    folder.parent = parentId;
    folder.id = newId;
    data.folders.append(folder);

    // 新建后展开自身与所有祖先，确保新文件夹立即可见。
    QString cur = newId;
    QSet<QString> seen;
    while (!cur.isEmpty() && !seen.contains(cur)) {
        seen.insert(cur);
        m_folderExpanded.insert(cur, true);
        const vmorg::Folder *found = folderById(cur);
        if (!found)
            break;
        cur = found->parent;
    }

    m_model->setOrganization(data);
    m_store.save(data);
    rebuildShellTree();
    return QString();
}

QString VmController::removeFolder(const QString &folder)
{
    const QString key = folder.trimmed();
    if (key.isEmpty())
        return QStringLiteral("文件夹名不能为空");
    vmorg::Data data = m_model->organization();

    auto findTargetId = [&data](const QString &needle) -> QString {
        for (const vmorg::Folder &f : data.folders) {
            if (vmorg::folderId(f) == needle)
                return needle;
        }
        // 兼容旧调用/测试：按显示名唯一匹配。
        for (const vmorg::Folder &f : data.folders) {
            if (f.name == needle)
                return vmorg::folderId(f);
        }
        return QString();
    };
    const QString targetId = findTargetId(key);
    if (targetId.isEmpty())
        return QStringLiteral("文件夹不存在");

    // 递归收集该文件夹及其所有后代文件夹（parent 存父级 id）。
    QSet<QString> removed;
    removed.insert(targetId);
    bool changed = true;
    while (changed) {
        changed = false;
        for (const vmorg::Folder &f : data.folders) {
            const QString id = vmorg::folderId(f);
            if (!removed.contains(id) && removed.contains(f.parent)) {
                removed.insert(id);
                changed = true;
            }
        }
    }

    QVector<vmorg::Folder> kept;
    kept.reserve(data.folders.size());
    for (const vmorg::Folder &f : data.folders) {
        if (!removed.contains(vmorg::folderId(f)))
            kept.append(f);
    }
    data.folders = kept;

    // 仅删除分组：被删文件夹（含子文件夹）内的虚拟机移出所有文件夹（不再归属任何文件夹），不触碰虚拟机本身。
    for (auto it = data.assignments.begin(); it != data.assignments.end();) {
        if (removed.contains(it.value()))
            it = data.assignments.erase(it);
        else
            ++it;
    }
    for (const QString &id : removed)
        m_folderExpanded.remove(id);

    const bool wasActive = removed.contains(m_activeFolder);
    if (wasActive) {
        m_activeFolder.clear();
        m_model->setCurrentFolder(QString());
    }
    m_model->setOrganization(data);
    m_store.save(data);
    rebuildShellTree();
    if (wasActive)
        emit activeFolderChanged();
    return QString();
}

QString VmController::folderDisplayName(const QString &folderId) const
{
    const QString id = folderId.trimmed();
    if (id.isEmpty())
        return QString();
    const vmorg::Data org = m_model->organization();
    for (const vmorg::Folder &f : org.folders) {
        if (vmorg::folderId(f) == id)
            return f.name;
    }
    return id;
}

void VmController::toggleFolderExpanded(const QString &key)
{
    if (key.isEmpty())
        return;
    m_folderExpanded.insert(key, !isFolderExpanded(key));
    rebuildShellTree();
}

bool VmController::isFolderExpanded(const QString &key) const
{
    const auto it = m_folderExpanded.constFind(key);
    if (it != m_folderExpanded.constEnd())
        return it.value();
    // 默认展开根节点与“全部虚拟机”，其余分组默认收起，避免初始列表重复显示。
    return key == QLatin1String("__machine__")
        || key == QLatin1String(VmListModel::kAllFolders);
}

QStringList VmController::runningVmNames() const
{
    QStringList names;
    if (!m_model)
        return names;
    for (int i = 0; i < m_model->rowCount(); ++i) {
        if (const libvirtdata::DomainInfo *info = m_model->domainAt(i)) {
            if (info->state == vmstate::PowerState::Running
                || info->state == vmstate::PowerState::Paused)
                names << info->name;
        }
    }
    return names;
}

void VmController::readVmLog(const QString &domain)
{
    if (domain.trimmed().isEmpty()) {
        m_logError = QStringLiteral("未选择虚拟机");
        emit logChanged();
        return;
    }
    m_logDomain = domain.trimmed();
    m_logText.clear();
    m_logError.clear();
    m_logLoading = true;
    emit logChanged();
    if (!m_helper || !m_helper->readVmLog(m_logDomain)) {
        m_logLoading = false;
        m_logError = QStringLiteral("已有系统操作正在进行，请稍后重试。");
        emit logChanged();
    }
}

void VmController::start(const QString &domain)     { if (m_libvirt) m_libvirt->startDomain(domain); }
void VmController::shutdown(const QString &domain)  { if (m_libvirt) m_libvirt->shutdownDomain(domain); }
void VmController::forceOff(const QString &domain)  { if (m_libvirt) m_libvirt->forceOffDomain(domain); }
void VmController::forceReboot(const QString &domain) { if (m_libvirt) m_libvirt->forceRebootDomain(domain); }
void VmController::pause(const QString &domain)     { if (m_libvirt) m_libvirt->pauseDomain(domain); }
void VmController::resume(const QString &domain)    { if (m_libvirt) m_libvirt->resumeDomain(domain); }
void VmController::reboot(const QString &domain)    { if (m_libvirt) m_libvirt->rebootDomain(domain); }
void VmController::saveState(const QString &domain) { if (m_libvirt) m_libvirt->saveState(domain); }
void VmController::restoreState(const QString &domain) { if (m_libvirt) m_libvirt->restoreState(domain); }
void VmController::discardSavedState(const QString &domain) { if (m_libvirt) m_libvirt->discardSavedState(domain); }
void VmController::sendKey(const QString &domain, const QString &combo)
{
    if (m_libvirt)
        m_libvirt->sendKey(domain, combo);
}

void VmController::syncSelected()
{
    if (!m_shell)
        return;
    const QString domain = m_shell->selectedDomain();
    if (domain.isEmpty()) {
        m_shell->setActiveVmPowerState(QStringLiteral("none"));
        m_shell->refreshPower(vmstate::PowerState::Unknown, false);
        m_shell->setCurrentDeviceStatus({});
        return;
    }
    const QVariantMap info = m_model->infoFor(domain);
    if (info.isEmpty()) {
        m_shell->setActiveVmPowerState(QStringLiteral("unknown"));
        m_shell->refreshPower(vmstate::PowerState::Unknown, false);
        return;
    }
    // 选中 VM 尚无详情缓存时按需读取（VM 标签摘要的磁盘/显示/固件/快照数/网卡）。
    if (m_libvirt && !m_detailCache.contains(domain))
        m_libvirt->requestDomainDetail(domain);
    const QString key = info.value(QStringLiteral("stateKey")).toString();
    const bool saved = info.value(QStringLiteral("hasSavedState")).toBool();
    // Q2 归一：已保存态（domstate=Shutoff + saved snapshot）对外表现为 "saved"。
    m_shell->setActiveVmPowerState(key == QLatin1String("shutoff") && saved
                                       ? QStringLiteral("saved") : key);
    m_shell->refreshPower(powerStateFromKey(key), saved);

    // 状态栏动态值：磁盘/光驱/网络/USB/显示来自域详情缓存；无详情时退回元数据占位。
    QVariantMap status;
    status.insert(QStringLiteral("network"), info.value(QStringLiteral("network")));
    status.insert(QStringLiteral("cdrom"), QString());
    status.insert(QStringLiteral("hasDetail"), false);
    const auto dit = m_detailCache.constFind(domain);
    if (dit != m_detailCache.constEnd()) {
        const libvirtdata::DomainDetail &detail = dit.value();
        bool hasDisk = false;
        QString cdrom;
        for (const libvirtdata::DiskInfo &disk : detail.disks) {
            if (disk.device == QLatin1String("cdrom")) {
                if (!disk.path.isEmpty())
                    cdrom = QFileInfo(disk.path).fileName();
            } else {
                hasDisk = true;
            }
        }
        status.insert(QStringLiteral("hasDetail"), true);
        status.insert(QStringLiteral("diskOk"), hasDisk);
        status.insert(QStringLiteral("cdrom"), cdrom);
        status.insert(QStringLiteral("network"),
                      detail.nics.isEmpty() ? info.value(QStringLiteral("network"))
                                            : detail.nics.first().source);
        status.insert(QStringLiteral("usb"), detail.hasHostdev);
        status.insert(QStringLiteral("display"), detail.videoModel);
    }
    m_shell->setCurrentDeviceStatus(status);
}

void VmController::onSnapshotReady(const libvirtdata::Snapshot &snapshot)
{
    applySnapshot(snapshot);
    // 2.0.3：旧版本默认把光驱排在硬盘之前；升级后首次发现此类虚拟机时改为硬盘优先，
    // 防止系统安装完成后重启又回到 ISO 安装器。每台域仅迁移一次，之后尊重用户在“引导选项”中的排序。
    if (m_connected && m_libvirt) {
        QSettings settings;
        for (const libvirtdata::DomainInfo &domain : snapshot.domains) {
            if (domain.name.isEmpty())
                continue;
            const QString key = QStringLiteral("vmMeta/bootOrderDiskFirstV1/") + domain.name;
            if (!settings.value(key, false).toBool())
                m_libvirt->requestDomainDetail(domain.name);
        }
    }
}

void VmController::onDomainStateChanged(const QString &name, int state)
{
    m_model->updateDomainState(name, powerStateFromInt(state));
    if (m_shell && m_shell->selectedDomain() == name)
        syncSelected();
    syncTabs();
}

void VmController::onConnectionChanged(bool connected, const QString &message)
{
    m_connected = connected;
    m_connectionError = connected ? QString() : message;
    if (m_shell)
        m_shell->setConnectionError(m_connectionError);
    emit connectionChanged();
}

void VmController::onOperationFinished(bool ok, const QString &message)
{
    if (!ok)
        qWarning() << "[VmController] operation failed:" << message;
    if (!m_pendingVmOp.isEmpty()) {
        const QString op = m_pendingVmOp;
        const QString domain = m_pendingVmDomain;
        m_pendingVmOp.clear();
        m_pendingVmDomain.clear();
        if (ok && op == QLatin1String("remove")) {
            m_detailCache.remove(domain);
            QSettings settings;
            settings.remove(osNameMetaKey(domain));
            if (m_shell) {
                // 删除成功：清空选中并关闭对应 VM 标签（分配 §2.4）。
                if (m_shell->selectedDomain() == domain)
                    m_shell->selectDomain(QString());
                m_shell->closeTab(QStringLiteral("vm:") + domain);
            }
        }
        // 写操作成功后刷新当前选中 VM 的域详情（状态栏/摘要）。
        if (ok && m_libvirt && m_shell && !m_shell->selectedDomain().isEmpty())
            m_libvirt->requestDomainDetail(m_shell->selectedDomain());
        emit vmOperationFinished(ok, message);
    }
    if (m_importing) {
        m_importing = false;
        if (ok)
            m_importPercent = 100;
        else
            m_importError = message;
        m_importMessage = message;
        emit importChanged();
        emit importFinished(ok, message);
    }
}

void VmController::onDomainCreated(bool ok, const QString &, const QString &domainName)
{
    if (ok && !domainName.isEmpty() && m_shell) {
        // 创建成功：选中并打开该 VM 标签（【分配】§3.7 步骤 6）；autoOpenViewer 关闭时只选中不自动打开。
        if (!m_config || m_config->autoOpenViewer())
            openVm(domainName);
        else
            m_shell->selectDomain(domainName);
    }
}

void VmController::onDomainDetailReady(const QString &name,
                                       const libvirtdata::DomainDetail &detail)
{
    if (name.isEmpty())
        return;
    libvirtdata::DomainDetail effective = detail;
    if (m_connected && m_libvirt) {
        QSettings settings;
        const QString key = QStringLiteral("vmMeta/bootOrderDiskFirstV1/") + name;
        if (!settings.value(key, false).toBool()) {
            settings.setValue(key, true);
            if (effective.bootOrder.size() >= 2
                && effective.bootOrder.at(0) == QLatin1String("cdrom")
                && effective.bootOrder.at(1) == QLatin1String("hd")) {
                QStringList fixed = effective.bootOrder;
                fixed.swapItemsAt(0, 1);
                m_libvirt->setBootOrder(name, fixed);
                effective.bootOrder = fixed;
            }
        }
    }
    m_detailCache.insert(name, effective);
    applyDomainMeta(name);
    ++m_detailRevision;
    emit detailChanged();
    // 选中 VM 的详情更新后同步状态栏设备值（光驱 ISO/网络/显示等）。
    if (m_shell && m_shell->selectedDomain() == name)
        syncSelected();
}

void VmController::onDomainRenamed(const QString &oldName, const QString &newName)
{
    if (oldName.isEmpty() || newName.isEmpty())
        return;
    vmorg::Data org = m_model->organization();
    vmorg::renameDomain(&org, oldName, newName);
    m_model->setOrganization(org);
    m_store.save(org);
    // 迁移详情缓存与持久化的客户机系统名到新域名。
    if (m_detailCache.contains(oldName))
        m_detailCache.insert(newName, m_detailCache.take(oldName));
    const QString osName = persistedOsName(oldName);
    if (!osName.isEmpty()) {
        QSettings settings;
        settings.setValue(osNameMetaKey(newName), osName);
        settings.remove(osNameMetaKey(oldName));
    }
    applyDomainMeta(newName);
    if (m_shell && m_shell->selectedDomain() == oldName)
        m_shell->selectDomain(newName);
    rebuildShellTree();
}

void VmController::rebuildShellTree()
{
    if (!m_shell)
        return;
    QVariantList rows;
    const vmorg::Data org = m_model->organization();
    const QVector<libvirtdata::DomainInfo> all = m_model->orderedDomains();

    // 文件夹以唯一 id 组织；不同父级下允许同名。对旧数据/异常数据中的缺失父级或环做兜底。
    QSet<QString> knownFolders;
    QHash<QString, QString> rawParent;
    QHash<QString, QString> folderNames;
    QStringList folderOrder;
    for (const auto &folder : org.folders) {
        const QString id = vmorg::folderId(folder);
        if (id.isEmpty() || knownFolders.contains(id))
            continue;
        knownFolders.insert(id);
        rawParent.insert(id, folder.parent);
        folderNames.insert(id, folder.name);
        folderOrder.append(id);
    }
    auto effectiveParent = [&knownFolders, &rawParent](const QString &id) -> QString {
        QString cur = rawParent.value(id);
        if (cur.isEmpty() || !knownFolders.contains(cur))
            return QString();
        QSet<QString> seen;
        seen.insert(id);
        QString walk = cur;
        while (!walk.isEmpty() && knownFolders.contains(walk)) {
            if (seen.contains(walk))
                return QString();
            seen.insert(walk);
            walk = rawParent.value(walk);
        }
        return cur;
    };
    QHash<QString, QStringList> childFolders;
    QStringList rootFolders;
    for (const QString &id : folderOrder) {
        const QString parent = effectiveParent(id);
        if (parent.isEmpty())
            rootFolders.append(id);
        else
            childFolders[parent].append(id);
    }

    auto assignedFolder = [&org, &knownFolders](const QString &domain) -> QString {
        const QString assigned = org.assignments.value(domain);
        if (assigned.isEmpty() || !knownFolders.contains(assigned))
            return QString::fromLatin1(VmListModel::kUncategorized);
        return assigned;
    };
    QHash<QString, QVector<libvirtdata::DomainInfo>> directMembers;
    for (const auto &d : all)
        directMembers[assignedFolder(d.name)].append(d);

    auto stateKeyFor = [this](const libvirtdata::DomainInfo &d) {
        const QString key = VmListModel::stateKey(d.state);
        const bool saved = m_model->hasSavedState(d.name);
        return (key == QLatin1String("shutoff") && saved) ? QStringLiteral("saved") : key;
    };
    auto appendVmRows = [&rows, &stateKeyFor](const QString &parentKey, int depth,
                                              const QVector<libvirtdata::DomainInfo> &domains) {
        if (domains.isEmpty()) {
            rows.append(QVariantMap{
                {QStringLiteral("kind"), QStringLiteral("placeholder")},
                {QStringLiteral("isGroup"), true},
                {QStringLiteral("depth"), depth},
                {QStringLiteral("parentFolder"), parentKey},
                {QStringLiteral("folder"), parentKey},
                {QStringLiteral("label"), QString()},
            });
            return;
        }
        for (const auto &d : domains) {
            rows.append(QVariantMap{
                {QStringLiteral("kind"), QStringLiteral("vm")},
                {QStringLiteral("isGroup"), false},
                {QStringLiteral("depth"), depth},
                {QStringLiteral("domain"), d.name},
                {QStringLiteral("label"), d.name},
                {QStringLiteral("parentFolder"), parentKey},
                {QStringLiteral("stateKey"), stateKeyFor(d)},
            });
        }
    };
    auto appendFolderRow = [this, &rows](const QString &label,
                                        const QString &special,
                                        const QString &folderKey,
                                        const QString &expandKey,
                                        bool canDelete,
                                        int depth,
                                        int directCount,
                                        int subfolderCount,
                                        int subtreeVmCount) {
        rows.append(QVariantMap{
            {QStringLiteral("kind"), QStringLiteral("folder")},
            {QStringLiteral("isGroup"), true},
            {QStringLiteral("depth"), depth},
            {QStringLiteral("special"), special},
            {QStringLiteral("folder"), folderKey},
            {QStringLiteral("label"), label},
            {QStringLiteral("expandKey"), expandKey},
            {QStringLiteral("expanded"), isFolderExpanded(expandKey)},
            {QStringLiteral("canDelete"), canDelete},
            {QStringLiteral("count"), directCount},
            {QStringLiteral("subfolderCount"), subfolderCount},
            {QStringLiteral("subtreeVmCount"), subtreeVmCount},
        });
    };

    QHash<QString, int> subtreeFolderCount;
    QHash<QString, int> subtreeVmCount;
    std::function<void(const QString &)> computeSubtree = [&](const QString &id) {
        int folders = 0;
        int vms = directMembers.value(id).size();
        for (const QString &child : childFolders.value(id)) {
            computeSubtree(child);
            folders += 1 + subtreeFolderCount.value(child);
            vms += subtreeVmCount.value(child);
        }
        subtreeFolderCount.insert(id, folders);
        subtreeVmCount.insert(id, vms);
    };
    for (const QString &root : rootFolders)
        computeSubtree(root);

    std::function<void(const QString &, int)> appendUserFolder = [&](const QString &id, int depth) {
        const auto members = directMembers.value(id);
        const QString label = folderNames.value(id, id);
        appendFolderRow(label, QString(), id, id, true, depth, members.size(),
                        subtreeFolderCount.value(id), subtreeVmCount.value(id));
        if (!isFolderExpanded(id))
            return;
        const QStringList children = childFolders.value(id);
        if (children.isEmpty() && members.isEmpty()) {
            appendVmRows(id, depth + 1, members);
            return;
        }
        for (const QString &child : children)
            appendUserFolder(child, depth + 1);
        if (!members.isEmpty())
            appendVmRows(id, depth + 1, members);
    };

    const bool machineExpanded = isFolderExpanded(QStringLiteral("__machine__"));
    rows.append(QVariantMap{
        {QStringLiteral("kind"), QStringLiteral("machine")},
        {QStringLiteral("isGroup"), true},
        {QStringLiteral("depth"), 0},
        {QStringLiteral("special"), QStringLiteral("all")},
        {QStringLiteral("folder"), QString::fromLatin1(VmListModel::kAllFolders)},
        {QStringLiteral("expandKey"), QStringLiteral("__machine__")},
        {QStringLiteral("expanded"), machineExpanded},
        {QStringLiteral("canDelete"), false},
        {QStringLiteral("count"), all.size()},
        {QStringLiteral("label"), QString()},
    });
    if (!machineExpanded) {
        m_shell->setVmGroups(rows);
        return;
    }

    // 智能分组：全部虚拟机。
    const QString allKey = QString::fromLatin1(VmListModel::kAllFolders);
    appendFolderRow(QString(), QStringLiteral("all"), allKey, allKey, false, 1,
                    all.size(), 0, all.size());
    if (isFolderExpanded(allKey))
        appendVmRows(allKey, 2, all);

    // 用户文件夹（支持嵌套与不同分支同名；各自独立展开/收起）。
    for (const QString &root : rootFolders)
        appendUserFolder(root, 1);

    // “未分类”节点已彻底移除（2.0.18）：未归属虚拟机统一在“全部虚拟机”中展示，
    // 库树不再单列该分组，避免与“全部虚拟机”内容重复造成理解成本。
    // 拖拽移出文件夹：拖到“全部虚拟机”节点上即清除归属（moveVmToFolder 原有逻辑）。

    m_shell->setVmGroups(rows);
}

void VmController::syncTabs()
{
    if (!m_shell)
        return;
    QVariantList tabs = m_shell->tabs();
    bool changed = false;
    for (int i = 0; i < tabs.size(); ++i) {
        QVariantMap tab = tabs.at(i).toMap();
        if (tab.value(QStringLiteral("kind")).toString() != QLatin1String("vm"))
            continue;
        const QString domain = tab.value(QStringLiteral("domain")).toString();
        const QVariantMap info = m_model->infoFor(domain);
        if (info.isEmpty())
            continue;
        const QString key = info.value(QStringLiteral("stateKey")).toString();
        const bool saved = info.value(QStringLiteral("hasSavedState")).toBool();
        const QString display = (key == QLatin1String("shutoff") && saved)
            ? QStringLiteral("saved") : key;
        if (tab.value(QStringLiteral("stateKey")).toString() != display) {
            tab.insert(QStringLiteral("stateKey"), display);
            tabs[i] = tab;
            changed = true;
        }
    }
    if (changed)
        m_shell->setTabs(tabs);
}
