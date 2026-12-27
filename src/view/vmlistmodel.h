#ifndef KVM_ASSISTANT_VIEW_VMLISTMODEL_H
#define KVM_ASSISTANT_VIEW_VMLISTMODEL_H

// 2.0.0 P2：QML 侧虚拟机列表模型（由 src/ui/vmlistmodel 迁移并扩展）。
// 消费 LibvirtService 的 Snapshot 快照，不直接调用 libvirt；只做数据暴露与组织过滤。
// 【方案】§7.3 / 实施计划 P2：
//   - 新增 osName / network / location / lastModified 角色（主页 6 列）；
//   - Q2 状态归一：对外统一暴露 stateKey（shutoff/running/paused/pmsuspended/crashed/unknown），
//     避免 vmstate::PowerState 与列表 int 两套状态分叉；
//   - 复用原模型的文件夹过滤 / 自定义排序 / 文件夹组织（vmorg::Data）。

#include "base/libvirttypes.h"
#include "base/vmorganization.h"
#include "base/vmstate.h"

#include <QAbstractListModel>
#include <QHash>
#include <QStringList>
#include <QVariantMap>

class VmListModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Role {
        NameRole = Qt::UserRole + 1,
        UuidRole,
        StateRole,          // Q2：归一状态键（字符串）
        StateTextRole,      // 人类可读文案（vmstate::text）
        VcpuRole,
        VcpuTextRole,
        MemoryRole,
        MemoryTextRole,
        IpRole,
        NoteRole,
        SummaryRole,
        OsNameRole,
        NetworkRole,
        LocationRole,
        LastModifiedRole,
        AutostartRole,
        HasSavedStateRole,
    };
    Q_ENUM(Role)

    // 域详情补充字段（P3 从 DomainDetail 填充；未填充时回落占位 "—"）。
    struct Meta {
        QString osName;
        QString network;
        QString location;
        QString lastModified;
    };

    explicit VmListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Q2 状态归一映射：PowerState → 稳定字符串键（与 vmstate::text 的展示文案分离）。
    static QString stateKey(vmstate::PowerState state);

    const libvirtdata::DomainInfo *domainAt(int row) const;
    QStringList domainNames() const;      // 全部域名（跨文件夹），供新建查重。
    // 全部虚拟机（不受当前文件夹过滤影响），按自定义顺序/名称稳定排序；供库树分组渲染。
    QVector<libvirtdata::DomainInfo> orderedDomains() const;
    int rowOf(const QString &domain) const;
    QVariantMap infoFor(const QString &domain) const;

    // 文件夹与顺序组织（复用 src/ui/vmlistmodel 语义）。
    void setOrganization(const vmorg::Data &org);
    vmorg::Data organization() const;
    void setCurrentFolder(const QString &folder); // 空 / kAllFolders = 全部
    QString currentFolder() const;
    static const char *kAllFolders;
    static const char *kUncategorized;
    static const char *kFavorites;

    void setCustomOrder(const QStringList &names);
    QStringList customOrder() const;

    void setDomainMeta(const QString &domain, const Meta &meta);
    void setHasSavedState(const QString &domain, bool saved);
    bool hasSavedState(const QString &domain) const;

public slots:
    void setSnapshot(const libvirtdata::Snapshot &snapshot);
    void clear();
    void updateDomainState(const QString &domain, vmstate::PowerState state);
    void removeDomain(const QString &domain);

signals:
    void orderChanged();
    void countChanged();

private:
    void rebuildVisible();
    bool domainInCurrentFolder(const libvirtdata::DomainInfo &domain) const;
    QStringList mergeVisibleOrder(const QStringList &visibleNames) const;

    QVector<libvirtdata::DomainInfo> m_allDomains;   // 全部虚拟机
    QVector<libvirtdata::DomainInfo> m_domains;      // 当前文件夹可见（已排序）
    vmorg::Data m_org;
    QString m_currentFolder;
    QHash<QString, Meta> m_meta;
    QHash<QString, bool> m_saved;                    // domain -> 是否存在已保存状态快照
};

#endif // KVM_ASSISTANT_VIEW_VMLISTMODEL_H
