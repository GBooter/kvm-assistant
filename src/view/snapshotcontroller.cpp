#include "snapshotcontroller.h"

#include "base/capabilitytable.h"
#include "base/domaincopy.h"
#include "base/libvirtservice.h"
#include "base/vmstate.h"
#include "view/vmlistmodel.h"

#include <QVariantMap>

namespace {

capability::PowerState gateState(vmstate::PowerState state)
{
    switch (state) {
    case vmstate::PowerState::Running: return capability::PowerState::Running;
    case vmstate::PowerState::Paused:  return capability::PowerState::Paused;
    default:                           return capability::PowerState::Shutoff;
    }
}

QString formatTime(const QDateTime &time)
{
    return time.isValid() ? time.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) : QString();
}

} // namespace

SnapshotController::SnapshotController(LibvirtService *libvirt, QObject *parent)
    : QObject(parent)
    , m_libvirt(libvirt)
{
    if (m_libvirt) {
        connect(m_libvirt, &LibvirtService::snapshotsReady,
                this, &SnapshotController::onSnapshotsReady);
        connect(m_libvirt, &LibvirtService::domainDetailReady,
                this, &SnapshotController::onDomainDetailReady);
        connect(m_libvirt, &LibvirtService::operationFinished,
                this, &SnapshotController::onOperationFinished);
        connect(m_libvirt, &LibvirtService::readFailed,
                this, &SnapshotController::onReadFailed);
    }
}

void SnapshotController::setSelectedName(const QString &name)
{
    if (m_selectedName == name)
        return;
    m_selectedName = name;
    emit selectedChanged();
}

void SnapshotController::select(const QString &name)
{
    setSelectedName(name);
}

QVariantMap SnapshotController::infoMap(const libvirtdata::SnapshotInfo &info) const
{
    QVariantMap map;
    map.insert(QStringLiteral("name"), info.name);
    map.insert(QStringLiteral("description"), info.description);
    map.insert(QStringLiteral("createdAt"), formatTime(info.createdAt));
    map.insert(QStringLiteral("current"), info.current);
    map.insert(QStringLiteral("includesMemory"), info.includesMemory);
    map.insert(QStringLiteral("parent"), info.parent);
    map.insert(QStringLiteral("childCount"), directChildCount(info.name));
    return map;
}

QVariantMap SnapshotController::selected() const
{
    if (const libvirtdata::SnapshotInfo *info = snapshotInfo(m_selectedName))
        return infoMap(*info);
    return QVariantMap();
}

QString SnapshotController::stateKey() const
{
    if (m_detail.state == vmstate::PowerState::Unknown && m_domain.isEmpty())
        return QStringLiteral("unknown");
    return VmListModel::stateKey(m_detail.state);
}

bool SnapshotController::active() const
{
    return m_detail.state == vmstate::PowerState::Running
        || m_detail.state == vmstate::PowerState::Paused;
}

bool SnapshotController::gateAllowed() const
{
    capability::SnapshotFacts facts;
    facts.firmware = m_detail.uefi ? capability::FirmwareKind::UefiPflash
                                   : capability::FirmwareKind::Bios;
    facts.state = gateState(m_detail.state);
    facts.hasRawDisk = m_detail.hasRawDisk;
    facts.hasHostdev = m_detail.hasHostdev;
    return capability::snapshotCapability(facts).allowed;
}

QString SnapshotController::gateReason() const
{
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

bool SnapshotController::canIncludeMemory() const
{
    return m_detail.state == vmstate::PowerState::Running && !m_detail.uefi;
}

void SnapshotController::openSnapshots(const QString &domain)
{
    if (domain.isEmpty())
        return;
    m_domain = domain;
    m_loaded = false;
    m_selectedName.clear();
    m_statusMessage.clear();
    m_snapshots.clear();
    m_tree.clear();
    emit domainChanged();
    emit snapshotsChanged();
    emit selectedChanged();
    emit detailChanged();
    emit managerOpened(domain);
    if (m_libvirt) {
        m_libvirt->requestSnapshots(domain);
        m_libvirt->requestDomainDetail(domain);
    }
}

void SnapshotController::closeSnapshots()
{
    // 保留数据便于同 VM 再次秒开。
}

void SnapshotController::refresh()
{
    if (m_domain.isEmpty() || !m_libvirt)
        return;
    m_libvirt->requestSnapshots(m_domain);
    m_libvirt->requestDomainDetail(m_domain);
}

const libvirtdata::SnapshotInfo *SnapshotController::snapshotInfo(const QString &name) const
{
    for (const libvirtdata::SnapshotInfo &info : m_snapshots) {
        if (info.name == name)
            return &info;
    }
    return nullptr;
}

int SnapshotController::directChildCount(const QString &name) const
{
    int count = 0;
    for (const libvirtdata::SnapshotInfo &info : m_snapshots) {
        if (info.parent == name)
            ++count;
    }
    return count;
}

QVariantList SnapshotController::buildTreeNodes(const QVector<snapshotlogic::Node> &nodes) const
{
    QVariantList result;
    for (const snapshotlogic::Node &node : nodes) {
        QVariantMap map = infoMap(node.info);
        map.insert(QStringLiteral("children"), buildTreeNodes(node.children));
        result << map;
    }
    return result;
}

QString SnapshotController::nameError(const QString &name) const
{
    QStringList existing;
    for (const libvirtdata::SnapshotInfo &info : m_snapshots)
        existing << info.name;
    return snapshotlogic::nameError(name, existing);
}

QString SnapshotController::createSnapshot(const QString &name, const QString &description,
                                           bool includeMemory)
{
    const QString trimmed = name.trimmed();
    const QString problem = nameError(trimmed);
    if (!problem.isEmpty()) {
        setStatus(problem);
        emit createRejected(problem);
        return problem;
    }
    if (!gateAllowed()) {
        const QString reason = gateReason();
        setStatus(reason);
        emit createRejected(reason);
        return reason;
    }
    QVariantMap args;
    args.insert(QStringLiteral("name"), trimmed);
    args.insert(QStringLiteral("description"), description);
    args.insert(QStringLiteral("includeMemory"), includeMemory);
    if (m_libvirt)
        m_libvirt->createSnapshot(m_domain, trimmed, description, includeMemory);
    emit actionDispatched(QStringLiteral("createSnapshot"), args);
    return QString();
}

QString SnapshotController::revertWarning(const QString &name) const
{
    const libvirtdata::SnapshotInfo *info = snapshotInfo(name);
    if (!info)
        return QString();
    return snapshotlogic::revertWarning(info->includesMemory, active());
}

QString SnapshotController::deleteWarning(const QString &name) const
{
    const libvirtdata::SnapshotInfo *info = snapshotInfo(name);
    if (!info)
        return QString();
    return snapshotlogic::deleteWarning(*info, directChildCount(name));
}

void SnapshotController::revertSnapshot(const QString &name)
{
    if (!snapshotInfo(name))
        return;
    QVariantMap args;
    args.insert(QStringLiteral("name"), name);
    if (m_libvirt)
        m_libvirt->revertSnapshot(m_domain, name);
    emit actionDispatched(QStringLiteral("revertSnapshot"), args);
}

void SnapshotController::deleteSnapshot(const QString &name, bool deleteChildren)
{
    if (!snapshotInfo(name))
        return;
    QVariantMap args;
    args.insert(QStringLiteral("name"), name);
    args.insert(QStringLiteral("deleteChildren"), deleteChildren);
    if (m_libvirt)
        m_libvirt->deleteSnapshot(m_domain, name, deleteChildren);
    emit actionDispatched(QStringLiteral("deleteSnapshot"), args);
}

void SnapshotController::probeSnapshot()
{
    if (m_libvirt)
        m_libvirt->probeSnapshot(m_domain);
    QVariantMap args;
    emit actionDispatched(QStringLiteral("probeSnapshot"), args);
}

QString SnapshotController::cloneDomain(const QString &newName, const QString &targetPool,
                                        bool linked)
{
    if (m_domain.isEmpty())
        return QStringLiteral("未选择虚拟机");
    if (m_detail.state != vmstate::PowerState::Shutoff)
        return QStringLiteral("请先关机再克隆。");
    const QString name = newName.trimmed();
    if (name.isEmpty())
        return QStringLiteral("请输入新虚拟机名称。");
    const QString nameProblem = domaincopy::nameError(name, QStringList());
    if (!nameProblem.isEmpty())
        return nameProblem;
    const QString pool = targetPool.trimmed();
    if (pool.isEmpty())
        return QStringLiteral("请选择目标存储池。");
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
    setStatus(QStringLiteral("正在克隆虚拟机…"));
    emit actionDispatched(QStringLiteral("cloneDomain"), args);
    return QString();
}

void SnapshotController::onSnapshotsReady(
    const QString &name, const QVector<libvirtdata::SnapshotInfo> &snapshots)
{
    if (name != m_domain || m_domain.isEmpty())
        return;
    m_snapshots = snapshots;
    m_loaded = true;
    const QVector<snapshotlogic::Node> nodes = snapshotlogic::buildTree(m_snapshots);
    m_tree = buildTreeNodes(nodes);
    if (snapshotInfo(m_selectedName) == nullptr) {
        QString fallback;
        for (const libvirtdata::SnapshotInfo &info : m_snapshots) {
            if (info.current) {
                fallback = info.name;
                break;
            }
        }
        if (fallback.isEmpty() && !m_snapshots.isEmpty())
            fallback = m_snapshots.first().name;
        m_selectedName = fallback;
        emit selectedChanged();
    }
    emit snapshotsChanged();
}

void SnapshotController::onDomainDetailReady(const QString &name,
                                             const libvirtdata::DomainDetail &detail)
{
    if (name != m_domain || m_domain.isEmpty())
        return;
    m_detail = detail;
    emit detailChanged();
}

void SnapshotController::onOperationFinished(bool ok, const QString &message)
{
    setStatus(message);
    if (ok && !m_domain.isEmpty() && m_libvirt) {
        m_libvirt->requestSnapshots(m_domain);
        m_libvirt->requestDomainDetail(m_domain);
    }
}

void SnapshotController::onReadFailed(const QString &target, const QString &message)
{
    if (target == m_domain)
        setStatus(message);
}

void SnapshotController::setStatus(const QString &message)
{
    if (m_statusMessage == message)
        return;
    m_statusMessage = message;
    emit statusMessageChanged();
}
