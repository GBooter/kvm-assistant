#include "libvirtreader.h"

#include <libvirt/virterror.h>

#include <QXmlStreamReader>

#include <cstdlib>

namespace libvirtdata {

namespace {

QString firstIpFrom(virDomainPtr domain, int source)
{
    virDomainInterfacePtr *ifaces = nullptr;
    const int count = virDomainInterfaceAddresses(domain, &ifaces, source, 0);
    if (count <= 0)
        return QString();

    QString result;
    for (int i = 0; i < count && result.isEmpty(); ++i) {
        virDomainInterfacePtr iface = ifaces[i];
        if (!iface)
            continue;
        if (iface->name && qstrcmp(iface->name, "lo") == 0)
            continue;
        for (int j = 0; j < int(iface->naddrs); ++j) {
            const virDomainIPAddress &addr = iface->addrs[j];
            if (addr.type == VIR_IP_ADDR_TYPE_IPV4 && addr.addr) {
                result = QString::fromUtf8(addr.addr);
                break;
            }
        }
    }

    for (int i = 0; i < count; ++i) {
        if (ifaces[i])
            virDomainInterfaceFree(ifaces[i]);
    }
    free(ifaces);
    return result;
}

QString poolTargetPath(const QString &xml)
{
    QXmlStreamReader reader(xml);
    bool inTarget = false;
    while (!reader.atEnd()) {
        const QXmlStreamReader::TokenType token = reader.readNext();
        if (token == QXmlStreamReader::StartElement) {
            if (reader.name() == QLatin1String("target")) {
                inTarget = true;
            } else if (inTarget && reader.name() == QLatin1String("path")) {
                return reader.readElementText();
            }
        } else if (token == QXmlStreamReader::EndElement
                   && reader.name() == QLatin1String("target")) {
            inTarget = false;
        }
    }
    return QString();
}

QVector<DomainInfo> listDomains(virConnectPtr conn, QString *error)
{
    QVector<DomainInfo> result;
    virDomainPtr *domains = nullptr;
    const int count = virConnectListAllDomains(
        conn, &domains,
        VIR_CONNECT_LIST_DOMAINS_ACTIVE | VIR_CONNECT_LIST_DOMAINS_INACTIVE);
    if (count < 0) {
        *error = lastErrorText();
        return result;
    }

    result.reserve(count);
    for (int i = 0; i < count; ++i) {
        virDomainPtr domain = domains[i];
        if (!domain)
            continue;

        DomainInfo info;
        if (const char *name = virDomainGetName(domain))
            info.name = QString::fromUtf8(name);

        char uuid[VIR_UUID_STRING_BUFLEN] = {};
        if (virDomainGetUUIDString(domain, uuid) == 0)
            info.uuid = QString::fromLatin1(uuid);

        virDomainInfo domainInfo;
        if (virDomainGetInfo(domain, &domainInfo) == 0) {
            info.state = stateFromLibvirt(domainInfo.state);
            info.vcpu = domainInfo.nrVirtCpu;
            info.memoryMiB = int(domainInfo.maxMem / 1024);
        }

        int autostart = 0;
        if (virDomainGetAutostart(domain, &autostart) == 0)
            info.autostart = autostart != 0;

        if (char *note = virDomainGetMetadata(
                domain, VIR_DOMAIN_METADATA_DESCRIPTION, nullptr, 0)) {
            info.note = QString::fromUtf8(note);
            free(note);
        } else {
            virResetLastError();
        }

        // 周期刷新只用 NAT 租约，避免 guest agent 不可用时阻塞 UI 刷新。
        if (info.state == vmstate::PowerState::Running
            || info.state == vmstate::PowerState::Paused) {
            info.ip = firstIpFrom(domain, VIR_DOMAIN_INTERFACE_ADDRESSES_SRC_LEASE);
        }

        result.append(info);
        virDomainFree(domain);
    }
    free(domains);
    return result;
}

QVector<PoolInfo> listPools(virConnectPtr conn, QString *error)
{
    QVector<PoolInfo> result;
    virStoragePoolPtr *pools = nullptr;
    const int count = virConnectListAllStoragePools(
        conn, &pools,
        VIR_CONNECT_LIST_STORAGE_POOLS_ACTIVE | VIR_CONNECT_LIST_STORAGE_POOLS_INACTIVE);
    if (count < 0) {
        *error = lastErrorText();
        return result;
    }

    result.reserve(count);
    for (int i = 0; i < count; ++i) {
        virStoragePoolPtr pool = pools[i];
        if (!pool)
            continue;

        PoolInfo info;
        if (const char *name = virStoragePoolGetName(pool))
            info.name = QString::fromUtf8(name);
        info.active = virStoragePoolIsActive(pool) == 1;

        int autostart = 0;
        if (virStoragePoolGetAutostart(pool, &autostart) == 0)
            info.autostart = autostart != 0;

        virStoragePoolInfo poolInfo;
        if (virStoragePoolGetInfo(pool, &poolInfo) == 0) {
            constexpr qint64 GiB = 1024LL * 1024 * 1024;
            info.capacityGiB = qint64(poolInfo.capacity) / GiB;
            info.availableGiB = qint64(poolInfo.available) / GiB;
        }

        if (char *xml = virStoragePoolGetXMLDesc(pool, 0)) {
            info.path = poolTargetPath(QString::fromUtf8(xml));
            free(xml);
        } else {
            virResetLastError();
        }

        result.append(info);
        virStoragePoolFree(pool);
    }
    free(pools);
    return result;
}

QVector<NetworkInfo> listNetworks(virConnectPtr conn, QString *error)
{
    QVector<NetworkInfo> result;
    virNetworkPtr *networks = nullptr;
    const int count = virConnectListAllNetworks(
        conn, &networks,
        VIR_CONNECT_LIST_NETWORKS_ACTIVE | VIR_CONNECT_LIST_NETWORKS_INACTIVE);
    if (count < 0) {
        *error = lastErrorText();
        return result;
    }

    result.reserve(count);
    for (int i = 0; i < count; ++i) {
        virNetworkPtr network = networks[i];
        if (!network)
            continue;

        NetworkInfo info;
        if (const char *name = virNetworkGetName(network))
            info.name = QString::fromUtf8(name);
        info.active = virNetworkIsActive(network) == 1;

        int autostart = 0;
        if (virNetworkGetAutostart(network, &autostart) == 0)
            info.autostart = autostart != 0;

        result.append(info);
        virNetworkFree(network);
    }
    free(networks);
    return result;
}

} // namespace

QString lastErrorText()
{
    const virErrorPtr err = virGetLastError();
    if (err && err->message)
        return QString::fromUtf8(err->message);
    return QStringLiteral("libvirt 调用失败");
}

QString domainIp(virConnectPtr conn, virDomainPtr domain, bool allowAgent)
{
    Q_UNUSED(conn)
    QString ip = firstIpFrom(domain, VIR_DOMAIN_INTERFACE_ADDRESSES_SRC_LEASE);
    if (ip.isEmpty() && allowAgent)
        ip = firstIpFrom(domain, VIR_DOMAIN_INTERFACE_ADDRESSES_SRC_AGENT);
    return ip;
}

Snapshot readSnapshot(virConnectPtr conn, QString *error)
{
    Snapshot snapshot;
    if (!conn) {
        if (error)
            *error = QStringLiteral("libvirt 连接不可用");
        return snapshot;
    }

    QString stepError;
    snapshot.domains = listDomains(conn, &stepError);
    if (!stepError.isEmpty()) {
        if (error)
            *error = stepError;
        return snapshot;
    }
    snapshot.pools = listPools(conn, &stepError);
    if (!stepError.isEmpty()) {
        if (error)
            *error = stepError;
        return snapshot;
    }
    snapshot.networks = listNetworks(conn, &stepError);
    if (!stepError.isEmpty()) {
        if (error)
            *error = stepError;
        return Snapshot{};
    }

    if (error)
        error->clear();
    return snapshot;
}

} // namespace libvirtdata
