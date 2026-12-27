#include "libvirtreader.h"

#include "base/netlogic.h"
#include "libvirtwriter.h" // isUefiXml：重命名预置灰只需关机态判断

#include <libvirt/virterror.h>

#include <QXmlStreamReader>

#include <QDateTime>
#include <QHash>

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

// 运行中域：按网卡 MAC 收集 DHCP 租约 IPv4，供双网卡（NAT + 仅主机）分别展示。
QHash<QString, QString> leaseIpsByMac(virDomainPtr domain)
{
    QHash<QString, QString> result;
    virDomainInterfacePtr *ifaces = nullptr;
    const int count = virDomainInterfaceAddresses(
        domain, &ifaces, VIR_DOMAIN_INTERFACE_ADDRESSES_SRC_LEASE, 0);
    if (count <= 0)
        return result;

    for (int i = 0; i < count; ++i) {
        virDomainInterfacePtr iface = ifaces[i];
        if (!iface || !iface->hwaddr)
            continue;
        for (int j = 0; j < int(iface->naddrs); ++j) {
            const virDomainIPAddress &addr = iface->addrs[j];
            if (addr.type == VIR_IP_ADDR_TYPE_IPV4 && addr.addr) {
                result.insert(QString::fromUtf8(iface->hwaddr).toLower(),
                              QString::fromUtf8(addr.addr));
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

        // 仅关机态取固件类型：列表页据此预先置灰 UEFI 重命名（NVRAM 不同步）。
        if (info.state == vmstate::PowerState::Shutoff) {
            if (char *xml = virDomainGetXMLDesc(domain, VIR_DOMAIN_XML_INACTIVE)) {
                info.uefi = libvirtwrite::isUefiXml(QString::fromUtf8(xml));
                free(xml);
            } else {
                virResetLastError();
            }
        }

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

        if (char *xml = virNetworkGetXMLDesc(network, 0)) {
            const QString xmlText = QString::fromUtf8(xml);
            info.cidr = netlogic::networkIpv4CidrFromXml(xmlText);
            info.kind = netlogic::networkKindFromXml(info.name, xmlText);
            free(xml);
        } else {
            info.kind = netlogic::networkKindFromXml(info.name, QString());
        }

        result.append(info);
        virNetworkFree(network);
    }
    free(networks);
    return result;
}

qint64 bytesToGiB(unsigned long long bytes)
{
    constexpr qint64 GiB = 1024LL * 1024 * 1024;
    if (bytes == 0)
        return 0;
    return qint64((bytes + GiB - 1) / GiB);
}

QString volumeFormatFromXml(const QString &xml)
{
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        if (reader.readNext() != QXmlStreamReader::StartElement)
            continue;
        if (reader.name() == QLatin1String("format"))
            return reader.attributes().value(QLatin1String("type")).toString();
    }
    return QString();
}

// 解析域 XML（inactive）中的磁盘与固件信息。
void fillDomainDetail(virConnectPtr conn, DomainDetail &detail, const QString &xml)
{
    QXmlStreamReader reader(xml);
    bool inOs = false;
    bool inDevices = false;
    bool inDisk = false;
    bool inInterface = false;
    bool inVideo = false;
    bool inGraphics = false;
    DiskInfo disk;
    NicInfo nic;

    const auto memoryToMiB = [](const QString &text, const QString &unit) {
        bool ok = false;
        const qint64 value = text.toLongLong(&ok);
        if (!ok)
            return 0;
        if (unit == QLatin1String("KiB"))
            return int(value / 1024);
        if (unit == QLatin1String("GiB"))
            return int(value * 1024);
        if (unit == QLatin1String("bytes"))
            return int(value / (1024 * 1024));
        return int(value);   // 默认 MiB
    };

    while (!reader.atEnd()) {
        const QXmlStreamReader::TokenType token = reader.readNext();
        if (token == QXmlStreamReader::StartElement) {
            const QString name = reader.name().toString();
            const QXmlStreamAttributes attrs = reader.attributes();
            if (name == QLatin1String("os")) {
                inOs = true;
                if (attrs.value(QLatin1String("firmware")) == QLatin1String("efi"))
                    detail.uefi = true;
            } else if (name == QLatin1String("devices")) {
                inDevices = true;
            } else if (name == QLatin1String("vcpu")) {
                detail.vcpu = reader.readElementText().toInt();
            } else if (name == QLatin1String("memory")) {
                const QString unit = attrs.value(QLatin1String("unit")).toString();
                const int mib = memoryToMiB(reader.readElementText(), unit);
                if (mib > 0)
                    detail.memoryMiB = mib;
            } else if (inOs && name == QLatin1String("loader")) {
                if (attrs.value(QLatin1String("type")) == QLatin1String("pflash"))
                    detail.uefi = true;
            } else if (inOs && name == QLatin1String("firmware")) {
                // libvirt 9.10 的 <os firmware='efi'> 下会带 <feature> 子元素；
                // 此处不能 readElementText（遇子元素会置解析错误并吞掉后续 loader/boot）。
                detail.uefi = true;
            } else if (inOs && name == QLatin1String("boot")) {
                const QString dev = attrs.value(QLatin1String("dev")).toString();
                if (!dev.isEmpty())
                    detail.bootOrder << dev;
            } else if (inDevices && name == QLatin1String("disk")) {
                inDisk = true;
                disk = DiskInfo{};
                disk.device = attrs.value(QLatin1String("device")).toString();
            } else if (inDisk && name == QLatin1String("driver")) {
                disk.format = attrs.value(QLatin1String("type")).toString();
                disk.discard =
                    attrs.value(QLatin1String("discard")) == QLatin1String("unmap");
            } else if (inDisk && name == QLatin1String("source")) {
                disk.path = attrs.value(QLatin1String("file")).toString();
            } else if (inDisk && name == QLatin1String("target")) {
                disk.target = attrs.value(QLatin1String("dev")).toString();
                disk.bus = attrs.value(QLatin1String("bus")).toString();
            } else if (inDevices && name == QLatin1String("hostdev")) {
                detail.hasHostdev = true;
            } else if (inDevices && name == QLatin1String("interface")) {
                inInterface = true;
                nic = NicInfo{};
                nic.type = attrs.value(QLatin1String("type")).toString();
            } else if (inInterface && name == QLatin1String("mac")) {
                nic.mac = attrs.value(QLatin1String("address")).toString();
            } else if (inInterface && name == QLatin1String("model")) {
                nic.model = attrs.value(QLatin1String("type")).toString();
            } else if (inInterface && name == QLatin1String("source")) {
                nic.source = attrs.value(QLatin1String("network")).toString();
                if (nic.source.isEmpty())
                    nic.source = attrs.value(QLatin1String("bridge")).toString();
                if (nic.source.isEmpty())
                    nic.source = attrs.value(QLatin1String("dev")).toString();
            } else if (inDevices && name == QLatin1String("video")) {
                inVideo = true;
            } else if (inVideo && name == QLatin1String("model")) {
                detail.videoModel = attrs.value(QLatin1String("type")).toString();
            } else if (inDevices && name == QLatin1String("graphics")) {
                inGraphics = true;
                if (attrs.value(QLatin1String("type")) == QLatin1String("spice")) {
                    detail.spice = true;
                    detail.spiceListen = attrs.value(QLatin1String("listen")).toString();
                    detail.spicePort = attrs.value(QLatin1String("port")).toInt();
                }
            }
        } else if (token == QXmlStreamReader::EndElement) {
            const QString name = reader.name().toString();
            if (name == QLatin1String("os")) {
                inOs = false;
            } else if (name == QLatin1String("devices")) {
                inDevices = false;
            } else if (name == QLatin1String("interface") && inInterface) {
                inInterface = false;
                detail.nics << nic;
            } else if (name == QLatin1String("video") && inVideo) {
                inVideo = false;
            } else if (name == QLatin1String("graphics") && inGraphics) {
                inGraphics = false;
            } else if (name == QLatin1String("disk") && inDisk) {
                inDisk = false;
                if (disk.device == QLatin1String("disk")) {
                    if (disk.format == QLatin1String("raw"))
                        detail.hasRawDisk = true;
                    if (!disk.path.isEmpty()) {
                        virStorageVolPtr volume =
                            virStorageVolLookupByPath(conn, disk.path.toUtf8().constData());
                        if (volume) {
                            virStorageVolInfo info;
                            if (virStorageVolGetInfo(volume, &info) == 0) {
                                disk.capacityGiB = bytesToGiB(info.capacity);
                                disk.allocationGiB = bytesToGiB(info.allocation);
                            }
                            virStorageVolFree(volume);
                        } else {
                            virResetLastError();
                        }
                    }
                }
                detail.disks << disk;
            }
        }
    }
}

// 所有域的磁盘路径 → 域名，用于池卷引用反查（B16）。
QHash<QString, QStringList> domainDiskUsage(virConnectPtr conn)
{
    QHash<QString, QStringList> usage;
    virDomainPtr *domains = nullptr;
    const int count = virConnectListAllDomains(
        conn, &domains,
        VIR_CONNECT_LIST_DOMAINS_ACTIVE | VIR_CONNECT_LIST_DOMAINS_INACTIVE);
    if (count < 0) {
        virResetLastError();
        return usage;
    }

    for (int i = 0; i < count; ++i) {
        virDomainPtr domain = domains[i];
        if (!domain)
            continue;
        const QString domainName = QString::fromUtf8(virDomainGetName(domain));
        char *xml = virDomainGetXMLDesc(domain, VIR_DOMAIN_XML_INACTIVE);
        if (!xml) {
            virResetLastError();
            virDomainFree(domain);
            continue;
        }
        QXmlStreamReader reader(QString::fromUtf8(xml));
        free(xml);
        while (!reader.atEnd()) {
            if (reader.readNext() != QXmlStreamReader::StartElement)
                continue;
            if (reader.name() != QLatin1String("disk"))
                continue;
            const QXmlStreamAttributes attrs = reader.attributes();
            if (attrs.value(QLatin1String("device")) != QLatin1String("disk"))
                continue;
            if (attrs.value(QLatin1String("type")) != QLatin1String("file"))
                continue;
            // 读取该 disk 的 source file（不进入下一层 disk）。
            while (!reader.atEnd()) {
                const QXmlStreamReader::TokenType token = reader.readNext();
                if (token == QXmlStreamReader::EndElement
                    && reader.name() == QLatin1String("disk")) {
                    break;
                }
                if (token == QXmlStreamReader::StartElement
                    && reader.name() == QLatin1String("source")) {
                    const QString path =
                        reader.attributes().value(QLatin1String("file")).toString();
                    if (!path.isEmpty() && !usage.value(path).contains(domainName))
                        usage[path] << domainName;
                }
            }
        }
        virDomainFree(domain);
    }
    free(domains);
    return usage;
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

// 运行中域的 SPICE 端口由 libvirt/QEMU 动态分配（autoport='yes'）：inactive XML 不含 port，
// 必须从活动 XML 回填运行时图形端点，否则内嵌控制台会因端点 port=0 而无法连接。
void fillRuntimeSpiceEndpoint(const QString &xml, DomainDetail &detail)
{
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        if (reader.readNext() != QXmlStreamReader::StartElement)
            continue;
        if (reader.name() != QLatin1String("graphics")
            || reader.attributes().value(QLatin1String("type")) != QLatin1String("spice"))
            continue;
        detail.spice = true;
        const int port = reader.attributes().value(QLatin1String("port")).toInt();
        if (port > 0)
            detail.spicePort = port;
        const QString listen = reader.attributes().value(QLatin1String("listen")).toString();
        if (!listen.isEmpty())
            detail.spiceListen = listen;
        while (!reader.atEnd()) {
            const auto token = reader.readNext();
            if (token == QXmlStreamReader::EndElement
                && reader.name() == QLatin1String("graphics"))
                break;
            if (token == QXmlStreamReader::StartElement
                && reader.name() == QLatin1String("listen")) {
                const QString address =
                    reader.attributes().value(QLatin1String("address")).toString();
                if (!address.isEmpty())
                    detail.spiceListen = address;
            }
        }
        return;
    }
}

DomainDetail readDomainDetail(virConnectPtr conn, const QString &name, QString *error)
{
    DomainDetail detail;
    if (!conn) {
        if (error)
            *error = QStringLiteral("libvirt 连接不可用");
        return detail;
    }

    virResetLastError();
    virDomainPtr domain = virDomainLookupByName(conn, name.toUtf8().constData());
    if (!domain) {
        if (error)
            *error = lastErrorText();
        return detail;
    }

    detail.name = name;
    char uuid[VIR_UUID_STRING_BUFLEN] = {};
    if (virDomainGetUUIDString(domain, uuid) == 0)
        detail.uuid = QString::fromLatin1(uuid);

    virDomainInfo info;
    if (virDomainGetInfo(domain, &info) == 0) {
        detail.state = stateFromLibvirt(info.state);
        detail.vcpu = info.nrVirtCpu;
        detail.memoryMiB = int(info.maxMem / 1024);
    }

    int autostart = 0;
    if (virDomainGetAutostart(domain, &autostart) == 0)
        detail.autostart = autostart != 0;

    if (char *note = virDomainGetMetadata(
            domain, VIR_DOMAIN_METADATA_DESCRIPTION, nullptr, 0)) {
        detail.note = QString::fromUtf8(note);
        free(note);
    } else {
        virResetLastError();
    }

    detail.snapshotCount = qMax(0, virDomainSnapshotNum(domain, 0));
    detail.hasManagedSave = virDomainHasManagedSaveImage(domain, 0) == 1;

    if (char *xml = virDomainGetXMLDesc(domain, VIR_DOMAIN_XML_INACTIVE)) {
        fillDomainDetail(conn, detail, QString::fromUtf8(xml));
        free(xml);
    } else {
        if (error)
            *error = lastErrorText();
        virDomainFree(domain);
        return detail;
    }

    // autoport 的 SPICE 端口只在活动 XML 中可见：运行/暂停域回填运行时端点。
    if (detail.state == vmstate::PowerState::Running
        || detail.state == vmstate::PowerState::Paused) {
        if (char *activeXml = virDomainGetXMLDesc(domain, 0)) {
            fillRuntimeSpiceEndpoint(QString::fromUtf8(activeXml), detail);
            free(activeXml);
        } else {
            virResetLastError();
        }
    }

    // 运行中按 MAC 把租约地址回填到各网卡：NAT 与仅主机双网卡时分别展示。
    // detail.ip 供列表/概览使用，优先 NAT（default）地址，否则取首个非空。
    if (detail.state == vmstate::PowerState::Running
        || detail.state == vmstate::PowerState::Paused) {
        const QHash<QString, QString> leaseIps = leaseIpsByMac(domain);
        QString fallback;
        for (NicInfo &nic : detail.nics) {
            nic.ip = leaseIps.value(nic.mac.toLower());
            if (nic.ip.isEmpty())
                continue;
            if (fallback.isEmpty())
                fallback = nic.ip;
            if (detail.ip.isEmpty() && nic.source == QLatin1String("default"))
                detail.ip = nic.ip;
        }
        if (detail.ip.isEmpty())
            detail.ip = fallback;
        if (detail.ip.isEmpty())
            detail.ip = domainIp(conn, domain, false);
    }

    virDomainFree(domain);
    if (error)
        error->clear();
    return detail;
}

QVector<SnapshotInfo> readSnapshots(virConnectPtr conn, const QString &name, QString *error)
{
    QVector<SnapshotInfo> result;
    if (!conn) {
        if (error)
            *error = QStringLiteral("libvirt 连接不可用");
        return result;
    }

    virResetLastError();
    virDomainPtr domain = virDomainLookupByName(conn, name.toUtf8().constData());
    if (!domain) {
        if (error)
            *error = lastErrorText();
        return result;
    }

    virDomainSnapshotPtr *snapshots = nullptr;
    const int count = virDomainListAllSnapshots(domain, &snapshots, 0);
    if (count < 0) {
        if (error)
            *error = lastErrorText();
        virDomainFree(domain);
        return result;
    }

    result.reserve(count);
    for (int i = 0; i < count; ++i) {
        virDomainSnapshotPtr snapshot = snapshots[i];
        if (!snapshot)
            continue;

        SnapshotInfo info;
        if (const char *snapshotName = virDomainSnapshotGetName(snapshot))
            info.name = QString::fromUtf8(snapshotName);
        info.current = virDomainSnapshotIsCurrent(snapshot, 0) == 1;

        if (virDomainSnapshotPtr parent = virDomainSnapshotGetParent(snapshot, 0)) {
            if (const char *parentName = virDomainSnapshotGetName(parent))
                info.parent = QString::fromUtf8(parentName);
            virDomainSnapshotFree(parent);
        } else {
            virResetLastError();
        }

        if (char *xml = virDomainSnapshotGetXMLDesc(snapshot, 0)) {
            QXmlStreamReader reader(QString::fromUtf8(xml));
            free(xml);
            int depth = 0;
            while (!reader.atEnd()) {
                const QXmlStreamReader::TokenType token = reader.readNext();
                if (token == QXmlStreamReader::StartElement) {
                    ++depth;
                    if (depth != 2)
                        continue;
                    if (reader.name() == QLatin1String("description")) {
                        info.description = reader.readElementText();
                        --depth;   // readElementText 已消费结束标签
                    } else if (reader.name() == QLatin1String("creationTime")) {
                        const qint64 seconds = reader.readElementText().toLongLong();
                        info.createdAt = QDateTime::fromSecsSinceEpoch(seconds);
                        --depth;
                    } else if (reader.name() == QLatin1String("memory")) {
                        info.includesMemory =
                            reader.attributes().value(QLatin1String("snapshot"))
                            == QLatin1String("internal");
                    }
                } else if (token == QXmlStreamReader::EndElement) {
                    --depth;
                }
            }
        } else {
            virResetLastError();
        }

        result.append(info);
        virDomainSnapshotFree(snapshot);
    }
    free(snapshots);
    virDomainFree(domain);

    if (error)
        error->clear();
    return result;
}

QVector<PoolDetail> readPools(virConnectPtr conn, QString *error)
{
    QVector<PoolDetail> result;
    if (!conn) {
        if (error)
            *error = QStringLiteral("libvirt 连接不可用");
        return result;
    }

    const QHash<QString, QStringList> usage = domainDiskUsage(conn);

    virStoragePoolPtr *pools = nullptr;
    const int count = virConnectListAllStoragePools(
        conn, &pools,
        VIR_CONNECT_LIST_STORAGE_POOLS_ACTIVE | VIR_CONNECT_LIST_STORAGE_POOLS_INACTIVE);
    if (count < 0) {
        if (error)
            *error = lastErrorText();
        return result;
    }

    result.reserve(count);
    for (int i = 0; i < count; ++i) {
        virStoragePoolPtr pool = pools[i];
        if (!pool)
            continue;

        PoolDetail detail;
        if (const char *poolName = virStoragePoolGetName(pool))
            detail.name = QString::fromUtf8(poolName);
        detail.active = virStoragePoolIsActive(pool) == 1;

        int autostart = 0;
        if (virStoragePoolGetAutostart(pool, &autostart) == 0)
            detail.autostart = autostart != 0;

        virStoragePoolInfo poolInfo;
        if (virStoragePoolGetInfo(pool, &poolInfo) == 0) {
            detail.capacityGiB = bytesToGiB(poolInfo.capacity);
            detail.availableGiB = bytesToGiB(poolInfo.available);
        }

        if (char *xml = virStoragePoolGetXMLDesc(pool, 0)) {
            detail.path = poolTargetPath(QString::fromUtf8(xml));
            free(xml);
        } else {
            virResetLastError();
        }

        virStorageVolPtr *volumes = nullptr;
        const int volumeCount = virStoragePoolListAllVolumes(pool, &volumes, 0);
        if (volumeCount < 0) {
            virResetLastError();
        } else {
            detail.volumes.reserve(volumeCount);
            for (int j = 0; j < volumeCount; ++j) {
                virStorageVolPtr volume = volumes[j];
                if (!volume)
                    continue;

                PoolVolumeInfo volumeInfo;
                if (const char *volumeName = virStorageVolGetName(volume))
                    volumeInfo.name = QString::fromUtf8(volumeName);

                if (char *path = virStorageVolGetPath(volume)) {
                    volumeInfo.path = QString::fromUtf8(path);
                    free(path);
                }

                virStorageVolInfo info;
                if (virStorageVolGetInfo(volume, &info) == 0) {
                    volumeInfo.capacityGiB = bytesToGiB(info.capacity);
                    volumeInfo.allocationGiB = bytesToGiB(info.allocation);
                }

                if (char *xml = virStorageVolGetXMLDesc(volume, 0)) {
                    volumeInfo.format = volumeFormatFromXml(QString::fromUtf8(xml));
                    free(xml);
                } else {
                    virResetLastError();
                }

                volumeInfo.usedBy = usage.value(volumeInfo.path);
                detail.volumes.append(volumeInfo);
                virStorageVolFree(volume);
            }
            free(volumes);
        }

        result.append(detail);
        virStoragePoolFree(pool);
    }
    free(pools);

    if (error)
        error->clear();
    return result;
}

} // namespace libvirtdata
