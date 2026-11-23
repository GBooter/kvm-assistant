#include "vmlistmodel.h"

#include "base/vmstate.h"

#include <algorithm>

VmListModel::VmListModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int VmListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_domains.size();
}

int VmListModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant VmListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_domains.size())
        return QVariant();

    const libvirtdata::DomainInfo &domain = m_domains.at(index.row());
    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case Name:   return domain.name;
        case State:  return vmstate::text(domain.state);
        case Vcpu:   return vmstate::vcpuText(domain.vcpu);
        case Memory: return vmstate::memoryText(domain.memoryMiB);
        case Ip:     return domain.ip.isEmpty() ? QStringLiteral("—") : domain.ip;
        case Note:   return domain.note;
        default:     return QVariant();
        }
    }
    if (role == Qt::TextAlignmentRole) {
        if (index.column() == State || index.column() == Vcpu
            || index.column() == Memory || index.column() == Ip) {
            return int(Qt::AlignCenter);
        }
        return QVariant();
    }
    if (role == Qt::ToolTipRole) {
        if (index.column() == Name && !domain.uuid.isEmpty())
            return QStringLiteral("UUID: %1").arg(domain.uuid);
        if (index.column() == Ip && !domain.ip.isEmpty())
            return QStringLiteral("NAT 租约地址");
    }
    return QVariant();
}

QVariant VmListModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole || orientation != Qt::Horizontal)
        return QVariant();

    switch (section) {
    case Name:   return QStringLiteral("名称");
    case State:  return QStringLiteral("状态");
    case Vcpu:   return QStringLiteral("CPU");
    case Memory: return QStringLiteral("内存");
    case Ip:     return QStringLiteral("IP");
    case Note:   return QStringLiteral("备注");
    default:     return QVariant();
    }
}

void VmListModel::setSnapshot(const libvirtdata::Snapshot &snapshot)
{
    beginResetModel();
    m_domains = snapshot.domains;
    std::sort(m_domains.begin(), m_domains.end(),
              [](const libvirtdata::DomainInfo &a, const libvirtdata::DomainInfo &b) {
                  const int rankA = vmstate::sortRank(a.state);
                  const int rankB = vmstate::sortRank(b.state);
                  if (rankA != rankB)
                      return rankA < rankB;
                  return a.name.localeAwareCompare(b.name) < 0;
              });
    endResetModel();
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
    for (const libvirtdata::DomainInfo &domain : m_domains)
        names << domain.name;
    return names;
}

void VmListModel::clear()
{
    beginResetModel();
    m_domains.clear();
    endResetModel();
}
