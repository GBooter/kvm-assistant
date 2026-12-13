#ifndef VMLISTMODEL_H
#define VMLISTMODEL_H

// M2-B5/B6：虚拟机列表模型。只消费 LibvirtService 的快照，不直接调用 libvirt。

#include "base/libvirttypes.h"
#include "base/vmorganization.h"

#include <QAbstractTableModel>
#include <QStringList>

class QMimeData;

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

    // 拖拽支持：用自定义 MIME 携带域名，供视图内排序与拖入文件夹归类。
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QStringList mimeTypes() const override;
    QMimeData *mimeData(const QModelIndexList &indexes) const override;
    // 必须与 dropMimeData 成对覆盖：基类默认返回 false，只覆盖 dropMimeData 时
    // QAbstractItemView 会在 dragEnter 阶段判定"不可 drop"，光标变"禁止"、
    // drop 永不触发（单测直接调 dropMimeData 不会暴露此问题）。
    bool canDropMimeData(const QMimeData *data, Qt::DropAction action,
                         int row, int column, const QModelIndex &parent) const override;
    bool dropMimeData(const QMimeData *data, Qt::DropAction action,
                      int row, int column, const QModelIndex &parent) override;
    static const char *kVmNameMime;

    // 供委托读取原始状态（不解析中文文案）。
    enum Role {
        StateRole = Qt::UserRole + 1,
        // 名称列的副标题：CPU / 内存 / IP 的紧凑摘要，供卡片式行布局使用。
        SummaryRole,
    };

    const libvirtdata::DomainInfo *domainAt(int row) const;
    QStringList domainNames() const; // 全部域名（跨文件夹），供新建查重。

    // 文件夹与顺序组织数据。设置后按当前文件夹过滤显示、按 order 排序。
    void setOrganization(const vmorg::Data &org);
    vmorg::Data organization() const;
    void setCurrentFolder(const QString &folder); // 空=全部；kUncategorized=未分类；kFavorites=常用
    QString currentFolder() const;
    static const char *kAllFolders;
    static const char *kUncategorized;
    static const char *kFavorites; // B6：常用虚拟分组（跨文件夹的收藏集合）

    // 自定义顺序（域名列表）。未设置时按名称稳定排序，状态不参与排序。
    void setCustomOrder(const QStringList &names);
    QStringList customOrder() const;

    // 最近一次被拖动/归类的域名。视图在模型重置后据此恢复选中。
    QStringList lastDragNames() const { return m_lastDragNames; }

public slots:
    void setSnapshot(const libvirtdata::Snapshot &snapshot);
    void clear();

signals:
    // 拖拽重排后触发，视图层据此持久化 organization()。
    void orderChanged();

private:
    void rebuildVisible();
    bool domainInCurrentFolder(const libvirtdata::DomainInfo &domain) const;
    QStringList mergeVisibleOrder(const QStringList &visibleOrder) const;

    QVector<libvirtdata::DomainInfo> m_allDomains;      // 全部虚拟机
    QVector<libvirtdata::DomainInfo> m_domains;         // 当前文件夹可见
    vmorg::Data m_org;
    QString m_currentFolder;
    mutable QStringList m_lastDragNames;                // mimeData() 在 const 上下文里写入
};

#endif // VMLISTMODEL_H
