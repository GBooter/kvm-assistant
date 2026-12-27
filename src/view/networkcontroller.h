#ifndef KVM_ASSISTANT_VIEW_NETWORKCONTROLLER_H
#define KVM_ASSISTANT_VIEW_NETWORKCONTROLLER_H

// 2.0.21 网络编辑器控制器（QML 侧 context property "NetworkCtl"）。
// 管理 NAT（default）/ 仅主机（hostonly0）/ 私有网络：读取列表、校验网段冲突、
// 修改网段、新建/删除私有网络。所有 libvirt 写操作仍由 LibvirtService 工作线程执行。

#include "base/libvirttypes.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

class LibvirtService;

class NetworkController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList networks READ networks NOTIFY networksChanged)
    Q_PROPERTY(QStringList hostCidrs READ hostCidrs NOTIFY hostCidrsChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY networksChanged)

public:
    explicit NetworkController(LibvirtService *libvirt, QObject *parent = nullptr);

    QVariantList networks() const;
    QStringList hostCidrs() const { return m_hostCidrs; }
    QString statusMessage() const { return m_statusMessage; }
    bool loaded() const { return m_loaded; }

    // 测试/演示注入。
    void applyNetworks(const QVector<libvirtdata::NetworkInfo> &networks);

    // ---- QML 可调用命令 ----
    Q_INVOKABLE void refresh();
    Q_INVOKABLE QString defaultNatSubnet() const;
    Q_INVOKABLE QString defaultHostOnlySubnet() const;
    Q_INVOKABLE QString suggestedNatSubnet() const;
    Q_INVOKABLE QString suggestedHostOnlySubnet() const;
    Q_INVOKABLE QString suggestedPrivateSubnet() const;
    Q_INVOKABLE QString validateSubnet(const QString &cidr, const QString &excludeName) const;
    Q_INVOKABLE QString validateNetworkName(const QString &name) const;
    Q_INVOKABLE QString createPrivateNetwork(const QString &name, const QString &cidr);
    Q_INVOKABLE QString updateNetworkSubnet(const QString &name, const QString &cidr);
    Q_INVOKABLE QString deleteNetwork(const QString &name);
    Q_INVOKABLE QString ensureDefaultNetwork();
    Q_INVOKABLE QString ensureHostOnlyNetwork();

signals:
    void networksChanged();
    void hostCidrsChanged();
    void statusMessageChanged();
    void actionDispatched(const QString &action, const QVariantMap &args);

private slots:
    void onSnapshotReady(const libvirtdata::Snapshot &snapshot);
    void onOperationFinished(bool ok, const QString &message);

private:
    void setStatus(const QString &message);
    void refreshHostCidrs();
    QString reject(const QString &message);
    const libvirtdata::NetworkInfo *findNetwork(const QString &name) const;

    LibvirtService *m_libvirt = nullptr;
    QVector<libvirtdata::NetworkInfo> m_networks;
    QStringList m_hostCidrs;
    QString m_statusMessage;
    bool m_loaded = false;
    bool m_pendingNetworkOp = false;
};

#endif // KVM_ASSISTANT_VIEW_NETWORKCONTROLLER_H
