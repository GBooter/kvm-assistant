#ifndef KVM_ASSISTANT_VIEW_SNAPSHOTCONTROLLER_H
#define KVM_ASSISTANT_VIEW_SNAPSHOTCONTROLLER_H

// 2.0.0 P3：快照管理器控制器（QML 侧 context property "SnapshotCtl"）。
// 复用 snapshotlogic（树构建/名称校验/回滚与删除确认文案）与 capabilitytable（门控）；
// 所有写操作仍经 LibvirtService 转到工作线程。
// 依据：实施计划 P3、【方案】§7.3 第 7 项、【分配】§3.6。

#include "base/libvirttypes.h"
#include "base/snapshotlogic.h"

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

class LibvirtService;

class SnapshotController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString domain READ domain NOTIFY domainChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY snapshotsChanged)
    Q_PROPERTY(QVariantList tree READ tree NOTIFY snapshotsChanged)
    Q_PROPERTY(int count READ count NOTIFY snapshotsChanged)
    Q_PROPERTY(QString selectedName READ selectedName WRITE setSelectedName NOTIFY selectedChanged)
    Q_PROPERTY(QVariantMap selected READ selected NOTIFY selectedChanged)
    Q_PROPERTY(QString stateKey READ stateKey NOTIFY detailChanged)
    Q_PROPERTY(bool active READ active NOTIFY detailChanged)
    Q_PROPERTY(bool gateAllowed READ gateAllowed NOTIFY detailChanged)
    Q_PROPERTY(QString gateReason READ gateReason NOTIFY detailChanged)
    Q_PROPERTY(bool canIncludeMemory READ canIncludeMemory NOTIFY detailChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)

public:
    explicit SnapshotController(LibvirtService *libvirt, QObject *parent = nullptr);

    QString domain() const { return m_domain; }
    bool loaded() const { return m_loaded; }
    QVariantList tree() const { return m_tree; }
    int count() const { return m_snapshots.size(); }
    QString selectedName() const { return m_selectedName; }
    void setSelectedName(const QString &name);
    QVariantMap selected() const;
    QString stateKey() const;
    bool active() const;
    bool gateAllowed() const;
    QString gateReason() const;
    bool canIncludeMemory() const;
    QString statusMessage() const { return m_statusMessage; }

    Q_INVOKABLE void openSnapshots(const QString &domain);
    Q_INVOKABLE void closeSnapshots();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void select(const QString &name);
    Q_INVOKABLE QString nameError(const QString &name) const;
    Q_INVOKABLE QString createSnapshot(const QString &name, const QString &description,
                                       bool includeMemory);
    Q_INVOKABLE QString revertWarning(const QString &name) const;
    Q_INVOKABLE QString deleteWarning(const QString &name) const;
    Q_INVOKABLE void revertSnapshot(const QString &name);
    Q_INVOKABLE void deleteSnapshot(const QString &name, bool deleteChildren = false);
    Q_INVOKABLE void probeSnapshot();
    // 快照管理器 › 克隆…：从当前虚拟机克隆（完整/链接），要求已关机；返回空串表示已下发。
    Q_INVOKABLE QString cloneDomain(const QString &newName, const QString &targetPool, bool linked);

public slots:
    void onSnapshotsReady(const QString &name,
                          const QVector<libvirtdata::SnapshotInfo> &snapshots);
    void onDomainDetailReady(const QString &name, const libvirtdata::DomainDetail &detail);
    void onOperationFinished(bool ok, const QString &message);
    void onReadFailed(const QString &target, const QString &message);

signals:
    void domainChanged();
    void snapshotsChanged();
    void selectedChanged();
    void detailChanged();
    void statusMessageChanged();
    void actionDispatched(const QString &action, const QVariantMap &args);
    void createRejected(const QString &message);
    void managerOpened(const QString &domain);

private:
    const libvirtdata::SnapshotInfo *snapshotInfo(const QString &name) const;
    int directChildCount(const QString &name) const;
    QVariantMap infoMap(const libvirtdata::SnapshotInfo &info) const;
    QVariantList buildTreeNodes(const QVector<snapshotlogic::Node> &nodes) const;
    void setStatus(const QString &message);

    LibvirtService *m_libvirt = nullptr;
    QString m_domain;
    bool m_loaded = false;
    libvirtdata::DomainDetail m_detail;
    QVector<libvirtdata::SnapshotInfo> m_snapshots;
    QVariantList m_tree;
    QString m_selectedName;
    QString m_statusMessage;
};

#endif // KVM_ASSISTANT_VIEW_SNAPSHOTCONTROLLER_H
