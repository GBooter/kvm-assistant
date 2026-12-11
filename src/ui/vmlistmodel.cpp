#include "vmlistmodel.h"

#include <QMimeData>
#include <QMetaObject>

#include <algorithm>
#include <QList>

const char *VmListModel::kAllFolders = "__all__";
const char *VmListModel::kUncategorized = "__uncategorized__";
const char *VmListModel::kFavorites = "__favorites__";
const char *VmListModel::kVmNameMime = "application/x-kvm-vm-name";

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
    if (role == StateRole)
        return int(domain.state);
    if (role == SummaryRole && index.column() == Name) {
        // 摘要只保留“有值”的项，避免出现“0 vCPU · 0 MiB · —”这种噪声。
        QStringList parts;
        if (domain.vcpu > 0)
            parts << vmstate::vcpuText(domain.vcpu);
        if (domain.memoryMiB > 0)
            parts << vmstate::memoryText(domain.memoryMiB);
        if (!domain.ip.isEmpty())
            parts << domain.ip;
        return parts.join(QStringLiteral(" · "));
    }
    if (role == Qt::ToolTipRole) {
        // 名称列会被省略号截断，悬停必须能看到全名。
        if (index.column() == Name)
            return domain.uuid.isEmpty()
                ? domain.name
                : QStringLiteral("%1\nUUID: %2").arg(domain.name, domain.uuid);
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

bool VmListModel::domainInCurrentFolder(const libvirtdata::DomainInfo &domain) const
{
    if (m_currentFolder.isEmpty() || m_currentFolder == QLatin1String(kAllFolders))
        return true;
    // B6：常用是跨文件夹的收藏集合，与归属无关。
    if (m_currentFolder == QLatin1String(kFavorites))
        return m_org.favorites.contains(domain.name);
    const QString folder = m_org.assignments.value(domain.name);
    if (m_currentFolder == QLatin1String(kUncategorized))
        return folder.isEmpty();
    return folder == m_currentFolder;
}

void VmListModel::rebuildVisible()
{
    // 状态绝不参与排序：启动/关机只更新徽章，不移动行。
    // 排序键：用户顺序表里的位置 → 名称。
    m_domains.clear();
    for (const libvirtdata::DomainInfo &domain : m_allDomains) {
        if (domainInCurrentFolder(domain))
            m_domains.append(domain);
    }
    std::sort(m_domains.begin(), m_domains.end(),
              [this](const libvirtdata::DomainInfo &a, const libvirtdata::DomainInfo &b) {
                  if (!m_org.order.isEmpty()) {
                      const int ia = m_org.order.indexOf(a.name);
                      const int ib = m_org.order.indexOf(b.name);
                      if (ia != ib) {
                          if (ia < 0) return false; // 不在顺序表里 → 末尾
                          if (ib < 0) return true;
                          return ia < ib;
                      }
                  }
                  return a.name.localeAwareCompare(b.name) < 0;
              });
}

void VmListModel::setSnapshot(const libvirtdata::Snapshot &snapshot)
{
    beginResetModel();
    m_allDomains = snapshot.domains;
    rebuildVisible();
    endResetModel();
}

void VmListModel::setOrganization(const vmorg::Data &org)
{
    beginResetModel();
    m_org = org;
    rebuildVisible();
    endResetModel();
}

vmorg::Data VmListModel::organization() const
{
    return m_org;
}

void VmListModel::setCurrentFolder(const QString &folder)
{
    if (m_currentFolder == folder)
        return;
    beginResetModel();
    m_currentFolder = folder;
    rebuildVisible();
    endResetModel();
}

QString VmListModel::currentFolder() const
{
    return m_currentFolder;
}

void VmListModel::setCustomOrder(const QStringList &names)
{
    beginResetModel();
    m_org.order = names;
    rebuildVisible();
    endResetModel();
}

QStringList VmListModel::customOrder() const
{
    return m_org.order;
}

QStringList VmListModel::reorderedNames(int fromRow, int toRow) const
{
    QStringList order = m_org.order;
    if (order.isEmpty())
        for (const libvirtdata::DomainInfo &d : m_allDomains)
            order << d.name;

    // 以当前可见顺序为准确定被拖动的域名。
    if (fromRow < 0 || toRow < 0 || fromRow >= m_domains.size() || toRow >= m_domains.size())
        return order;
    const QString movedName = m_domains.at(fromRow).name;

    // 在可见列表里算出目标位置对应的“前一个/后一个域名”，在 order 中据此插入，
    // 保证跨文件夹拖拽时顺序稳定。
    QString beforeName;
    if (toRow > fromRow && toRow + 1 < m_domains.size())
        beforeName = m_domains.at(toRow + 1).name; // 向下拖：插到目标后面
    else if (toRow < fromRow)
        beforeName = m_domains.at(toRow).name;     // 向上拖：插到目标前面

    order.removeAll(movedName);
    if (beforeName.isEmpty()) {
        order.append(movedName);
    } else {
        const int insertAt = order.indexOf(beforeName);
        if (insertAt < 0)
            order.append(movedName);
        else
            order.insert(insertAt, movedName);
    }
    return order;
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
    for (const libvirtdata::DomainInfo &domain : m_allDomains)
        names << domain.name;
    return names;
}

QStringList VmListModel::mergeVisibleOrder(const QStringList &visibleOrder) const
{
    QStringList result = m_org.order;
    if (result.isEmpty())
        for (const libvirtdata::DomainInfo &d : m_allDomains)
            result << d.name;
    // 新出现的虚拟机先补进顺序表末尾，否则它会一直游离在顺序表之外。
    for (const QString &name : visibleOrder)
        if (!result.contains(name))
            result << name;
    // 找到 visibleOrder 中域名在 result 里占据的槽位，按 visibleOrder 重新填入。
    QList<int> slotRows;  // 注意：slots 是 Qt 关键字，不能作为变量名。
    for (const QString &name : visibleOrder) {
        const int idx = result.indexOf(name);
        if (idx >= 0)
            slotRows << idx;
    }
    std::sort(slotRows.begin(), slotRows.end());
    for (int i = 0; i < slotRows.size() && i < visibleOrder.size(); ++i)
        result[slotRows.at(i)] = visibleOrder.at(i);
    return result;
}

Qt::ItemFlags VmListModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::ItemIsDropEnabled;
    return QAbstractTableModel::flags(index) | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled;
}

QStringList VmListModel::mimeTypes() const
{
    return QStringList{QString::fromUtf8(kVmNameMime)};
}

QMimeData *VmListModel::mimeData(const QModelIndexList &indexes) const
{
    QStringList names;
    for (const QModelIndex &index : indexes) {
        if (index.row() >= 0 && index.row() < m_domains.size()) {
            const QString name = m_domains.at(index.row()).name;
            if (!names.contains(name))
                names << name;
        }
    }
    if (names.isEmpty())
        return nullptr;
    m_lastDragNames = names;
    auto *mime = new QMimeData;
    mime->setData(QString::fromUtf8(kVmNameMime), names.join(QLatin1Char('\n')).toUtf8());
    return mime;
}

bool VmListModel::dropMimeData(const QMimeData *data, Qt::DropAction action,
                               int row, int column, const QModelIndex &parent)
{
    Q_UNUSED(column)
    Q_UNUSED(parent)
    if (action == Qt::IgnoreAction || !data || !data->hasFormat(QString::fromUtf8(kVmNameMime)))
        return false;

    // 多选拖动时 MIME 里是以换行分隔的域名列表。
    QStringList dragged = QString::fromUtf8(data->data(QString::fromUtf8(kVmNameMime)))
                              .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    dragged.removeDuplicates();
    if (dragged.isEmpty())
        return false;

    QStringList visibleOrder;
    for (const libvirtdata::DomainInfo &d : m_domains)
        visibleOrder << d.name;

    // 只处理落在当前可见区的名字，保证块内相对顺序与原顺序一致。
    QStringList moving;
    for (const QString &name : visibleOrder)
        if (dragged.contains(name))
            moving << name;
    if (moving.isEmpty())
        return false;

    // row 的语义是“插入到该行之前”；-1 或越界表示落到末尾。
    int target = row;
    if (target < 0 || target > m_domains.size())
        target = m_domains.size();
    // 落点若压在自身块上，就顺延到块之后的第一台虚拟机之前。
    QString anchor;
    for (int i = target; i < m_domains.size(); ++i) {
        const QString candidate = m_domains.at(i).name;
        if (!moving.contains(candidate)) {
            anchor = candidate;
            break;
        }
    }

    QStringList remaining;
    for (const QString &name : visibleOrder)
        if (!moving.contains(name))
            remaining << name;
    int insertAt = remaining.indexOf(anchor);
    if (insertAt < 0)
        insertAt = remaining.size();
    for (int i = 0; i < moving.size(); ++i)
        remaining.insert(insertAt + i, moving.at(i));

    const QStringList newOrder = mergeVisibleOrder(remaining);
    if (newOrder == m_org.order)
        return true;

    // 拖拽循环仍在视图内部，模型重置要等这一轮事件处理完再执行。
    QMetaObject::invokeMethod(this, [this, newOrder] {
        setCustomOrder(newOrder);
        emit orderChanged();
    }, Qt::QueuedConnection);
    return true;
}

void VmListModel::clear()
{
    beginResetModel();
    m_allDomains.clear();
    m_domains.clear();
    endResetModel();
}
