#include "networkcontroller.h"

#include "base/libvirtservice.h"
#include "base/libvirtwriter.h"
#include "base/netlogic.h"

#include <QVariantMap>

NetworkController::NetworkController(LibvirtService *libvirt, QObject *parent)
    : QObject(parent)
    , m_libvirt(libvirt)
{
    refreshHostCidrs();
    if (m_libvirt) {
        connect(m_libvirt, &LibvirtService::snapshotReady,
                this, &NetworkController::onSnapshotReady);
        connect(m_libvirt, &LibvirtService::operationFinished,
                this, &NetworkController::onOperationFinished);
        if (m_libvirt->hasSnapshot())
            onSnapshotReady(m_libvirt->snapshot());
    }
}

QVariantList NetworkController::networks() const
{
    QVariantList list;
    for (const libvirtdata::NetworkInfo &net : m_networks) {
        QVariantMap map;
        map.insert(QStringLiteral("name"), net.name);
        map.insert(QStringLiteral("kind"), net.kind);
        map.insert(QStringLiteral("cidr"), net.cidr);
        map.insert(QStringLiteral("active"), net.active);
        map.insert(QStringLiteral("autostart"), net.autostart);
        map.insert(QStringLiteral("builtin"),
                   net.name == QLatin1String("default")
                       || net.name == QLatin1String("hostonly0"));
        list.append(map);
    }
    return list;
}

void NetworkController::applyNetworks(const QVector<libvirtdata::NetworkInfo> &networks)
{
    m_networks = networks;
    m_loaded = true;
    emit networksChanged();
}

void NetworkController::onSnapshotReady(const libvirtdata::Snapshot &snapshot)
{
    m_networks = snapshot.networks;
    m_loaded = true;
    refreshHostCidrs();
    emit networksChanged();
}

void NetworkController::onOperationFinished(bool ok, const QString &message)
{
    if (!m_pendingNetworkOp)
        return;
    m_pendingNetworkOp = false;
    Q_UNUSED(ok)
    setStatus(message);
}

void NetworkController::refreshHostCidrs()
{
    const QStringList cidrs = libvirtwrite::hostNetworkCidrs();
    if (cidrs != m_hostCidrs) {
        m_hostCidrs = cidrs;
        emit hostCidrsChanged();
    }
}

void NetworkController::refresh()
{
    refreshHostCidrs();
    if (m_libvirt)
        m_libvirt->refresh();
}

void NetworkController::setStatus(const QString &message)
{
    if (m_statusMessage == message)
        return;
    m_statusMessage = message;
    emit statusMessageChanged();
}

QString NetworkController::reject(const QString &message)
{
    setStatus(message);
    return message;
}

const libvirtdata::NetworkInfo *NetworkController::findNetwork(const QString &name) const
{
    for (const libvirtdata::NetworkInfo &net : m_networks) {
        if (net.name == name)
            return &net;
    }
    return nullptr;
}

QString NetworkController::defaultNatSubnet() const
{
    return netlogic::defaultNatSubnet();
}

QString NetworkController::defaultHostOnlySubnet() const
{
    return netlogic::defaultHostOnlySubnet();
}

QString NetworkController::suggestedNatSubnet() const
{
    QStringList used = m_hostCidrs;
    for (const libvirtdata::NetworkInfo &net : m_networks) {
        if (net.name != QLatin1String("default") && !net.cidr.isEmpty())
            used << net.cidr;
    }
    return netlogic::pickSubnetAvoiding(netlogic::natSubnetCandidates(), used,
                                        netlogic::pickNatSubnet(m_hostCidrs));
}

QString NetworkController::suggestedHostOnlySubnet() const
{
    QStringList used = m_hostCidrs;
    for (const libvirtdata::NetworkInfo &net : m_networks) {
        if (net.name != QLatin1String("hostonly0") && !net.cidr.isEmpty())
            used << net.cidr;
    }
    return netlogic::pickSubnetAvoiding(netlogic::hostOnlySubnetCandidates(), used,
                                        netlogic::pickHostOnlySubnet(m_hostCidrs));
}

QString NetworkController::suggestedPrivateSubnet() const
{
    QStringList used = m_hostCidrs;
    for (const libvirtdata::NetworkInfo &net : m_networks) {
        if (!net.cidr.isEmpty())
            used << net.cidr;
    }
    return netlogic::pickPrivateSubnet(used);
}

QString NetworkController::validateSubnet(const QString &cidr, const QString &excludeName) const
{
    QStringList others;
    for (const libvirtdata::NetworkInfo &net : m_networks) {
        if (net.name == excludeName || net.cidr.isEmpty())
            continue;
        others << net.cidr;
    }
    return netlogic::subnetValidationError(cidr, m_hostCidrs, others);
}

QString NetworkController::validateNetworkName(const QString &name) const
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return QStringLiteral("请填写私有网络名称。");
    if (!netlogic::isValidNetworkName(trimmed))
        return QStringLiteral("网络名称只能包含字母、数字、下划线、短横线和点，"
                              "以字母或数字开头，最长 32 个字符。");
    if (trimmed == QLatin1String("default") || trimmed == QLatin1String("hostonly0"))
        return QStringLiteral("「%1」是内置网络名称，请换一个名称。").arg(trimmed);
    if (findNetwork(trimmed))
        return QStringLiteral("网络「%1」已存在，请换一个名称。").arg(trimmed);
    return QString();
}

QString NetworkController::createPrivateNetwork(const QString &name, const QString &cidr)
{
    const QString nameError = validateNetworkName(name);
    if (!nameError.isEmpty())
        return reject(nameError);
    const QString subnetError = validateSubnet(cidr, QString());
    if (!subnetError.isEmpty())
        return reject(subnetError);
    if (!m_libvirt)
        return reject(QStringLiteral("libvirt 服务不可用。"));
    m_pendingNetworkOp = true;
    setStatus(QStringLiteral("正在创建私有网络…"));
    m_libvirt->createPrivateNetwork(name.trimmed(), netlogic::normalizeCidr(cidr));
    QVariantMap args;
    args.insert(QStringLiteral("name"), name.trimmed());
    args.insert(QStringLiteral("cidr"), netlogic::normalizeCidr(cidr));
    emit actionDispatched(QStringLiteral("createPrivateNetwork"), args);
    return QString();
}

QString NetworkController::updateNetworkSubnet(const QString &name, const QString &cidr)
{
    const libvirtdata::NetworkInfo *net = findNetwork(name);
    if (!net)
        return reject(QStringLiteral("网络「%1」不存在。").arg(name));
    if (net->kind == QLatin1String("other"))
        return reject(QStringLiteral("网络「%1」不是 NAT / 仅主机 / 私有网络，暂不支持修改网段。")
                          .arg(name));
    const QString normalized = netlogic::normalizeCidr(cidr);
    if (normalized.isEmpty())
        return reject(QStringLiteral("网段格式不正确，请按「192.168.10.0/24」的格式填写。"));
    if (normalized == net->cidr)
        return QString();
    const QString subnetError = validateSubnet(normalized, name);
    if (!subnetError.isEmpty())
        return reject(subnetError);
    if (!m_libvirt)
        return reject(QStringLiteral("libvirt 服务不可用。"));
    m_pendingNetworkOp = true;
    setStatus(QStringLiteral("正在修改网络「%1」的网段…").arg(name));
    m_libvirt->updateNetworkSubnet(name, normalized);
    QVariantMap args;
    args.insert(QStringLiteral("name"), name);
    args.insert(QStringLiteral("cidr"), normalized);
    emit actionDispatched(QStringLiteral("updateNetworkSubnet"), args);
    return QString();
}

QString NetworkController::deleteNetwork(const QString &name)
{
    const libvirtdata::NetworkInfo *net = findNetwork(name);
    if (!net)
        return reject(QStringLiteral("网络「%1」不存在。").arg(name));
    if (net->kind != QLatin1String("private"))
        return reject(QStringLiteral("只能删除私有网络；内置网络「%1」不可删除。").arg(name));
    if (!m_libvirt)
        return reject(QStringLiteral("libvirt 服务不可用。"));
    m_pendingNetworkOp = true;
    setStatus(QStringLiteral("正在删除私有网络「%1」…").arg(name));
    m_libvirt->deleteNetwork(name);
    QVariantMap args;
    args.insert(QStringLiteral("name"), name);
    emit actionDispatched(QStringLiteral("deleteNetwork"), args);
    return QString();
}

QString NetworkController::ensureDefaultNetwork()
{
    if (!m_libvirt)
        return reject(QStringLiteral("libvirt 服务不可用。"));
    m_pendingNetworkOp = true;
    setStatus(QStringLiteral("正在创建/启动 NAT 网络…"));
    m_libvirt->ensureDefaultNetwork();
    emit actionDispatched(QStringLiteral("ensureDefaultNetwork"), QVariantMap());
    return QString();
}

QString NetworkController::ensureHostOnlyNetwork()
{
    if (!m_libvirt)
        return reject(QStringLiteral("libvirt 服务不可用。"));
    m_pendingNetworkOp = true;
    setStatus(QStringLiteral("正在创建/启动仅主机网络…"));
    m_libvirt->ensureHostOnlyNetwork();
    emit actionDispatched(QStringLiteral("ensureHostOnlyNetwork"), QVariantMap());
    return QString();
}
