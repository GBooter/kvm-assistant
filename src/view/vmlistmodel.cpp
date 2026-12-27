#include "vmlistmodel.h"

#include <algorithm>

const char *VmListModel::kAllFolders = "__all__";
const char *VmListModel::kUncategorized = "__uncategorized__";
const char *VmListModel::kFavorites = "__favorites__";

VmListModel::VmListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

QString VmListModel::stateKey(vmstate::PowerState state)
{
    switch (state) {
    case vmstate::PowerState::Shutoff:     return QStringLiteral("shutoff");
    case vmstate::PowerState::Running:     return QStringLiteral("running");
    case vmstate::PowerState::Paused:      return QStringLiteral("paused");
    case vmstate::PowerState::Pmsuspended: return QStringLiteral("pmsuspended");
    case vmstate::PowerState::Crashed:     return QStringLiteral("crashed");
    case vmstate::PowerState::Unknown:
    default:                               return QStringLiteral("unknown");
    }
}

int VmListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_domains.size();
}

QVariant VmListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_domains.size())
        return {};

    const libvirtdata::DomainInfo &domain = m_domains.at(index.row());
    const Meta meta = m_meta.value(domain.name);

    switch (role) {
    case NameRole:
        return domain.name;
    case UuidRole:
        return domain.uuid;
    case StateRole:
        return stateKey(domain.state);
    case StateTextRole:
        return vmstate::text(domain.state);
    case VcpuRole:
        return domain.vcpu;
    case VcpuTextRole:
        return vmstate::vcpuText(domain.vcpu);
    case MemoryRole:
        return domain.memoryMiB;
    case MemoryTextRole:
        return vmstate::memoryText(domain.memoryMiB);
    case IpRole:
        return domain.ip.isEmpty() ? QStringLiteral("—") : domain.ip;
    case NoteRole:
        return domain.note;
    case SummaryRole: {
        QStringList parts;
        if (domain.vcpu > 0)
            parts << vmstate::vcpuText(domain.vcpu);
        if (domain.memoryMiB > 0)
            parts << vmstate::memoryText(domain.memoryMiB);
        if (!domain.ip.isEmpty())
            parts << domain.ip;
        return parts.join(QStringLiteral(" · "));
    }
    case OsNameRole:
        return meta.osName.isEmpty() ? QStringLiteral("—") : meta.osName;
    case NetworkRole:
        return meta.network.isEmpty() ? QStringLiteral("—") : meta.network;
    case LocationRole:
        return meta.location.isEmpty() ? QStringLiteral("—") : meta.location;
    case LastModifiedRole:
        return meta.lastModified.isEmpty() ? QStringLiteral("—") : meta.lastModified;
    case AutostartRole:
        return domain.autostart;
    case HasSavedStateRole:
        return m_saved.value(domain.name, false);
    default:
        return {};
    }
}

QHash<int, QByteArray> VmListModel::roleNames() const
{
    return {
        {NameRole, "name"},
        {UuidRole, "uuid"},
        {StateRole, "stateKey"},
        {StateTextRole, "stateText"},
        {VcpuRole, "vcpu"},
        {VcpuTextRole, "vcpuText"},
        {MemoryRole, "memoryMiB"},
        {MemoryTextRole, "memoryText"},
        {IpRole, "ip"},
        {NoteRole, "note"},
        {SummaryRole, "summary"},
        {OsNameRole, "osName"},
        {NetworkRole, "network"},
        {LocationRole, "location"},
        {LastModifiedRole, "lastModified"},
        {AutostartRole, "autostart"},
        {HasSavedStateRole, "hasSavedState"},
    };
}

const libvirtdata::DomainInfo *VmListModel::domainAt(int row) const
{
    if (row < 0 || row >= m_domains.size())
        return nullptr;
    return &m_domains.at(row);
}

QStringList VmListModel::domainNames() const
{
    QStringList names;
    names.reserve(m_allDomains.size());
    for (const auto &d : m_allDomains)
        names << d.name;
    return names;
}

QVector<libvirtdata::DomainInfo> VmListModel::orderedDomains() const
{
    QStringList names;
    names.reserve(m_allDomains.size());
    for (const auto &d : m_allDomains)
        names << d.name;
    const QStringList ordered = mergeVisibleOrder(names);
    QVector<libvirtdata::DomainInfo> result;
    result.reserve(m_allDomains.size());
    for (const QString &name : ordered) {
        for (const auto &d : m_allDomains) {
            if (d.name == name) {
                result.append(d);
                break;
            }
        }
    }
    return result;
}

int VmListModel::rowOf(const QString &domain) const
{
    for (int i = 0; i < m_domains.size(); ++i) {
        if (m_domains.at(i).name == domain)
            return i;
    }
    return -1;
}

QVariantMap VmListModel::infoFor(const QString &domain) const
{
    QVariantMap map;
    const libvirtdata::DomainInfo *found = nullptr;
    for (const auto &d : m_allDomains) {
        if (d.name == domain) {
            found = &d;
            break;
        }
    }
    if (!found)
        return map;
    const Meta meta = m_meta.value(domain);
    map.insert(QStringLiteral("name"), found->name);
    map.insert(QStringLiteral("uuid"), found->uuid);
    map.insert(QStringLiteral("stateKey"), stateKey(found->state));
    map.insert(QStringLiteral("stateText"), vmstate::text(found->state));
    map.insert(QStringLiteral("vcpu"), found->vcpu);
    map.insert(QStringLiteral("vcpuText"), vmstate::vcpuText(found->vcpu));
    map.insert(QStringLiteral("memoryMiB"), found->memoryMiB);
    map.insert(QStringLiteral("memoryText"), vmstate::memoryText(found->memoryMiB));
    map.insert(QStringLiteral("ip"), found->ip.isEmpty() ? QStringLiteral("—") : found->ip);
    map.insert(QStringLiteral("note"), found->note);
    map.insert(QStringLiteral("autostart"), found->autostart);
    map.insert(QStringLiteral("hasSavedState"), m_saved.value(domain, false));
    map.insert(QStringLiteral("osName"), meta.osName.isEmpty() ? QStringLiteral("—") : meta.osName);
    map.insert(QStringLiteral("network"), meta.network.isEmpty() ? QStringLiteral("—") : meta.network);
    map.insert(QStringLiteral("location"), meta.location.isEmpty() ? QStringLiteral("—") : meta.location);
    map.insert(QStringLiteral("lastModified"),
               meta.lastModified.isEmpty() ? QStringLiteral("—") : meta.lastModified);
    return map;
}

void VmListModel::setOrganization(const vmorg::Data &org)
{
    m_org = org;
    rebuildVisible();
}

vmorg::Data VmListModel::organization() const
{
    return m_org;
}

void VmListModel::setCurrentFolder(const QString &folder)
{
    const QString normalized = (folder.isEmpty() || folder == QLatin1String(kAllFolders))
        ? QString() : folder;
    if (m_currentFolder == normalized)
        return;
    m_currentFolder = normalized;
    rebuildVisible();
}

QString VmListModel::currentFolder() const
{
    return m_currentFolder;
}

void VmListModel::setCustomOrder(const QStringList &names)
{
    m_org.order = names;
    rebuildVisible();
    emit orderChanged();
}

QStringList VmListModel::customOrder() const
{
    return m_org.order;
}

void VmListModel::setDomainMeta(const QString &domain, const Meta &meta)
{
    m_meta.insert(domain, meta);
    const int row = rowOf(domain);
    if (row >= 0) {
        const QModelIndex idx = index(row, 0);
        emit dataChanged(idx, idx, {OsNameRole, NetworkRole, LocationRole, LastModifiedRole});
    }
}

void VmListModel::setHasSavedState(const QString &domain, bool saved)
{
    if (m_saved.value(domain, false) == saved)
        return;
    m_saved.insert(domain, saved);
    const int row = rowOf(domain);
    if (row >= 0) {
        const QModelIndex idx = index(row, 0);
        emit dataChanged(idx, idx, {HasSavedStateRole});
    }
}

bool VmListModel::hasSavedState(const QString &domain) const
{
    return m_saved.value(domain, false);
}

void VmListModel::setSnapshot(const libvirtdata::Snapshot &snapshot)
{
    m_allDomains = snapshot.domains;
    rebuildVisible();
    emit countChanged();
}

void VmListModel::clear()
{
    if (m_allDomains.isEmpty() && m_domains.isEmpty())
        return;
    beginResetModel();
    m_allDomains.clear();
    m_domains.clear();
    endResetModel();
    emit countChanged();
}

void VmListModel::updateDomainState(const QString &domain, vmstate::PowerState state)
{
    bool changed = false;
    for (auto &d : m_allDomains) {
        if (d.name == domain && d.state != state) {
            d.state = state;
            changed = true;
        }
    }
    for (auto &d : m_domains) {
        if (d.name == domain && d.state != state) {
            d.state = state;
            changed = true;
        }
    }
    if (!changed)
        return;
    const int row = rowOf(domain);
    if (row >= 0) {
        const QModelIndex idx = index(row, 0);
        emit dataChanged(idx, idx, {StateRole, StateTextRole});
    }
}

void VmListModel::removeDomain(const QString &domain)
{
    bool removed = false;
    for (int i = m_allDomains.size() - 1; i >= 0; --i) {
        if (m_allDomains.at(i).name == domain) {
            m_allDomains.removeAt(i);
            removed = true;
        }
    }
    if (!removed)
        return;
    rebuildVisible();
    emit countChanged();
}

bool VmListModel::domainInCurrentFolder(const libvirtdata::DomainInfo &domain) const
{
    if (m_currentFolder.isEmpty())
        return true;
    if (m_currentFolder == QLatin1String(kUncategorized)) {
        const QString assigned = m_org.assignments.value(domain.name);
        return assigned.isEmpty();
    }
    if (m_currentFolder == QLatin1String(kFavorites))
        return m_org.favorites.contains(domain.name);
    return m_org.assignments.value(domain.name) == m_currentFolder;
}

QStringList VmListModel::mergeVisibleOrder(const QStringList &visibleNames) const
{
    // 自定义顺序优先（仅保留可见项），其余按名称稳定排序追加。
    QStringList ordered;
    for (const QString &name : m_org.order) {
        if (visibleNames.contains(name) && !ordered.contains(name))
            ordered << name;
    }
    QStringList rest;
    for (const QString &name : visibleNames) {
        if (!ordered.contains(name))
            rest << name;
    }
    rest.sort(Qt::CaseInsensitive);
    ordered.append(rest);
    return ordered;
}

void VmListModel::rebuildVisible()
{
    QVector<libvirtdata::DomainInfo> visible;
    QStringList names;
    visible.reserve(m_allDomains.size());
    for (const auto &d : m_allDomains) {
        if (domainInCurrentFolder(d)) {
            visible.append(d);
            names << d.name;
        }
    }
    const QStringList ordered = mergeVisibleOrder(names);
    QVector<libvirtdata::DomainInfo> sorted;
    sorted.reserve(visible.size());
    for (const QString &name : ordered) {
        for (const auto &d : visible) {
            if (d.name == name) {
                sorted.append(d);
                break;
            }
        }
    }

    QStringList previousNames;
    previousNames.reserve(m_domains.size());
    for (const libvirtdata::DomainInfo &d : m_domains)
        previousNames << d.name;

    if (previousNames != ordered) {
        // 只有结构/顺序变化才重置模型；周期快照的状态/IP 变化走差量 dataChanged。
        beginResetModel();
        m_domains = sorted;
        endResetModel();
        return;
    }

    const QVector<libvirtdata::DomainInfo> previous = m_domains;
    m_domains = sorted;
    for (int i = 0; i < m_domains.size(); ++i) {
        if (!libvirtdata::sameDomainInfo(previous.at(i), m_domains.at(i))) {
            const QModelIndex idx = index(i, 0);
            emit dataChanged(idx, idx);
        }
    }
}
