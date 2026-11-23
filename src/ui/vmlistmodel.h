#ifndef VMLISTMODEL_H
#define VMLISTMODEL_H

// M2-B5/B6：虚拟机列表模型。只消费 LibvirtService 的快照，不直接调用 libvirt。

#include "base/libvirttypes.h"

#include <QAbstractTableModel>
#include <QStringList>

class VmListModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column {
        Name = 0,
        State,
        Vcpu,
        Memory,
        Ip,
        Note,
        ColumnCount,
    };

    explicit VmListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

    const libvirtdata::DomainInfo *domainAt(int row) const;
    QStringList domainNames() const;

public slots:
    void setSnapshot(const libvirtdata::Snapshot &snapshot);
    void clear();

private:
    QVector<libvirtdata::DomainInfo> m_domains;
};

#endif // VMLISTMODEL_H
