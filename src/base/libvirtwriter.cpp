#include "libvirtwriter.h"

#include "base/clonelogic.h"
#include "base/libvirtreader.h"
#include "base/domaincopy.h"
#include "base/exportlogic.h"
#include "base/importlogic.h"
#include "base/isolibrary.h"
#include "base/snapshotlogic.h"
#include "base/vmconfiglogic.h"
#include "base/xmlbuilder.h"
#include "base/netlogic.h"

#include <libvirt/libvirt.h>
#include <libvirt/virterror.h>

#include <QDateTime>
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRandomGenerator>
#include <QStorageInfo>
#include <QTemporaryFile>
#include <QTextStream>
#include <QVector>

#include <cstdlib>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <unistd.h>

namespace libvirtwrite {

namespace {

// 主机上已占用的 IPv4 网段（排除回环与 libvirt 自建的 virbr*）。
QStringList hostIpv4Cidrs()
{
    QStringList cidrs;
    struct ifaddrs *list = nullptr;
    if (getifaddrs(&list) != 0)
        return cidrs;
    for (struct ifaddrs *it = list; it; it = it->ifa_next) {
        if (!it->ifa_addr || it->ifa_addr->sa_family != AF_INET)
            continue;
        if (!it->ifa_name || !it->ifa_netmask)
            continue;
        const QString name = QString::fromUtf8(it->ifa_name);
        if (name == QLatin1String("lo") || name.startsWith(QLatin1String("virbr")))
            continue;
        const quint32 addr = ntohl(reinterpret_cast<struct sockaddr_in *>(it->ifa_addr)->sin_addr.s_addr);
        const quint32 mask = ntohl(reinterpret_cast<struct sockaddr_in *>(it->ifa_netmask)->sin_addr.s_addr);
        int prefix = 0;
        for (quint32 m = mask; m; m <<= 1)
            ++prefix;
        cidrs << QStringLiteral("%1/%2").arg(netlogic::uintToIpv4(addr & mask)).arg(prefix);
    }
    freeifaddrs(list);
    return cidrs;
}

struct ConnectionGuard {
    virConnectPtr conn = nullptr;
    ~ConnectionGuard()
    {
        if (conn)
            virConnectClose(conn);
    }
};

struct DomainGuard {
    virDomainPtr domain = nullptr;
    ~DomainGuard()
    {
        if (domain)
            virDomainFree(domain);
    }
};

struct PoolGuard {
    virStoragePoolPtr pool = nullptr;
    ~PoolGuard()
    {
        if (pool)
            virStoragePoolFree(pool);
    }
};

struct VolGuard {
    virStorageVolPtr vol = nullptr;
    ~VolGuard()
    {
        if (vol)
            virStorageVolFree(vol);
    }
};

QString escapeXml(const QString &value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    escaped.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    escaped.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    escaped.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
    return escaped;
}

bool openRw(ConnectionGuard &guard, QString *error)
{
    virResetLastError();
    guard.conn = virConnectOpen(RW_URI);
    if (!guard.conn) {
        if (error)
            *error = libvirtdata::lastErrorText();
        return false;
    }
    return true;
}

virDomainPtr lookup(virConnectPtr conn, const QString &name, QString *error)
{
    virResetLastError();
    virDomainPtr domain = virDomainLookupByName(conn, name.toUtf8().constData());
    if (!domain && error)
        *error = libvirtdata::lastErrorText();
    return domain;
}

virDomainSnapshotPtr lookupSnapshot(virDomainPtr domain, const QString &name, QString *error)
{
    virResetLastError();
    virDomainSnapshotPtr snapshot =
        virDomainSnapshotLookupByName(domain, name.toUtf8().constData(), 0);
    if (!snapshot && error)
        *error = QStringLiteral("快照不存在：%1").arg(name);
    return snapshot;
}

bool fail(QString *error, const QString &message)
{
    if (error)
        *error = message;
    return false;
}

bool callDomainAction(const QString &name, QString *error,
                      const char *operation,
                      int (*action)(virDomainPtr))
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;
    virResetLastError();
    if (action(domain.domain) < 0)
        return fail(error, QStringLiteral("%1失败：%2").arg(QString::fromUtf8(operation),
                                                             libvirtdata::lastErrorText()));
    return true;
}

QString domainXml(virDomainPtr domain, unsigned int flags)
{
    char *xml = virDomainGetXMLDesc(domain, flags);
    if (!xml)
        return QString();
    const QString result = QString::fromUtf8(xml);
    free(xml);
    return result;
}

virStoragePoolPtr ensurePool(virConnectPtr conn, const CreatePlan &plan, QString *error)
{
    const QByteArray name = plan.poolName.toUtf8();
    virStoragePoolPtr pool = virStoragePoolLookupByName(conn, name.constData());
    if (pool) {
        if (virStoragePoolIsActive(pool) != 1 && virStoragePoolCreate(pool, 0) < 0) {
            *error = libvirtdata::lastErrorText();
            virStoragePoolFree(pool);
            return nullptr;
        }
        virStoragePoolRefresh(pool, 0);
        return pool;
    }

    if (plan.newPoolPath.isEmpty()) {
        *error = QStringLiteral("存储池不存在：%1").arg(plan.poolName);
        return nullptr;
    }
    if (!QDir::isAbsolutePath(plan.newPoolPath)) {
        *error = QStringLiteral("存储位置必须是绝对路径");
        return nullptr;
    }

    QDir().mkpath(plan.newPoolPath);
    QFile::setPermissions(plan.newPoolPath,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner
                              | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                              | QFileDevice::ExeGroup | QFileDevice::ReadOther
                              | QFileDevice::ExeOther);

    const QString xml = QStringLiteral(
        "<pool type='dir'><name>%1</name><target><path>%2</path></target>"
        "<permissions><mode>0755</mode><owner>%3</owner><group>%4</group></permissions></pool>")
        .arg(escapeXml(plan.poolName), escapeXml(plan.newPoolPath))
        .arg(getuid())
        .arg(getgid());
    pool = virStoragePoolDefineXML(conn, xml.toUtf8().constData(), 0);
    if (!pool) {
        *error = libvirtdata::lastErrorText();
        return nullptr;
    }
    virStoragePoolBuild(pool, 0);   // 目录已存在时可能报错，继续 Create
    if (virStoragePoolCreate(pool, 0) < 0) {
        *error = libvirtdata::lastErrorText();
        virStoragePoolFree(pool);
        return nullptr;
    }
    virStoragePoolSetAutostart(pool, 1);
    virStoragePoolRefresh(pool, 0);
    return pool;
}

virStorageVolPtr createVolume(virStoragePoolPtr pool, const QString &name,
                              qint64 capacity, const char *unit,
                              const char *format, QString *error)
{
    virStorageVolPtr existing = virStorageVolLookupByName(pool, name.toUtf8().constData());
    if (existing) {
        virStorageVolFree(existing);
        *error = QStringLiteral("卷已存在：%1").arg(name);
        return nullptr;
    }

    const QString xml = QStringLiteral(
        "<volume><name>%1</name><capacity unit='%2'>%3</capacity>"
        "<target><format type='%4'/></target>"
        "<permissions><mode>0660</mode><owner>64055</owner><group>64055</group></permissions>"
        "</volume>")
        .arg(escapeXml(name), QString::fromLatin1(unit))
        .arg(capacity)
        .arg(QString::fromLatin1(format));
    virStorageVolPtr volume = virStorageVolCreateXML(pool, xml.toUtf8().constData(), 0);
    if (!volume)
        *error = libvirtdata::lastErrorText();
    return volume;
}

bool uploadIso(virConnectPtr conn, virStorageVolPtr volume, const QString &path,
               qint64 totalBytes, const ProgressCallback &progress,
               const CancelCheck &cancelled, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("无法读取 ISO：%1").arg(path);
        return false;
    }
    if (totalBytes <= 0) {
        *error = QStringLiteral("ISO 文件为空：%1").arg(path);
        return false;
    }

    virStreamPtr stream = virStreamNew(conn, 0);
    if (!stream) {
        *error = libvirtdata::lastErrorText();
        return false;
    }
    if (virStorageVolUpload(volume, stream, 0, totalBytes, 0) < 0) {
        *error = libvirtdata::lastErrorText();
        virStreamFree(stream);
        return false;
    }

    qint64 done = 0;
    int lastPercent = -1;
    while (!file.atEnd()) {
        if (cancelled && cancelled()) {
            *error = QStringLiteral("已取消");
            virStreamAbort(stream);
            virStreamFree(stream);
            return false;
        }
        const QByteArray chunk = file.read(4 * 1024 * 1024);
        if (chunk.isEmpty())
            break;
        if (virStreamSend(stream, chunk.constData(), size_t(chunk.size())) < 0) {
            *error = libvirtdata::lastErrorText();
            virStreamAbort(stream);
            virStreamFree(stream);
            return false;
        }
        done += chunk.size();
        const int percent = 20 + int(60 * done / totalBytes);
        if (percent != lastPercent) {
            lastPercent = percent;
            if (progress)
                progress(qMin(percent, 80), QStringLiteral("正在导入安装镜像…"));
        }
    }
    if (virStreamFinish(stream) < 0) {
        *error = libvirtdata::lastErrorText();
        virStreamFree(stream);
        return false;
    }
    virStreamFree(stream);
    return true;
}

struct SourceDisk {
    QString path;
    QString dev;
};

QVector<SourceDisk> fileDisks(const QString &xml)
{
    QVector<SourceDisk> disks;
    QDomDocument doc;
    if (!doc.setContent(xml))
        return disks;

    const QDomNodeList nodes = doc.elementsByTagName(QStringLiteral("disk"));
    for (int i = 0; i < nodes.size(); ++i) {
        const QDomElement disk = nodes.at(i).toElement();
        if (disk.attribute(QStringLiteral("device")) != QLatin1String("disk"))
            continue;
        if (disk.attribute(QStringLiteral("type")) != QLatin1String("file"))
            continue;
        const QDomElement source = disk.firstChildElement(QStringLiteral("source"));
        const QString path = source.attribute(QStringLiteral("file"));
        if (path.isEmpty())
            continue;
        SourceDisk item;
        item.path = path;
        item.dev = disk.firstChildElement(QStringLiteral("target"))
                       .attribute(QStringLiteral("dev"));
        disks.append(item);
    }
    return disks;
}

QString volumeFormat(virStorageVolPtr volume)
{
    char *xml = virStorageVolGetXMLDesc(volume, 0);
    if (!xml)
        return QStringLiteral("qcow2");
    const QString text = QString::fromUtf8(xml);
    free(xml);

    QDomDocument doc;
    if (doc.setContent(text)) {
        const QDomNodeList formats = doc.elementsByTagName(QStringLiteral("format"));
        if (!formats.isEmpty()) {
            const QString type = formats.at(0).toElement().attribute(QStringLiteral("type"));
            if (!type.isEmpty())
                return type;
        }
    }
    return QStringLiteral("qcow2");
}

bool poolHasSpace(virConnectPtr conn, virStoragePoolPtr pool,
                  const QVector<SourceDisk> &disks, QString *error)
{
    virStoragePoolInfo poolInfo;
    if (virStoragePoolGetInfo(pool, &poolInfo) < 0)
        return true;   // 取不到容量时不阻断，交由实际复制报错

    unsigned long long required = 0;
    for (const SourceDisk &disk : disks) {
        virStorageVolPtr volume = virStorageVolLookupByPath(conn, disk.path.toUtf8().constData());
        if (!volume)
            continue;
        virStorageVolInfo info;
        if (virStorageVolGetInfo(volume, &info) == 0)
            required += info.allocation;
        virStorageVolFree(volume);
    }
    if (poolInfo.available > 0 && required > poolInfo.available) {
        constexpr unsigned long long GiB = 1024ULL * 1024 * 1024;
        return fail(error, QStringLiteral("目标池空间不足：需要约 %1 GiB，可用 %2 GiB")
                               .arg((required + GiB - 1) / GiB)
                               .arg(poolInfo.available / GiB));
    }
    return true;
}

bool copyVolumeToPool(virConnectPtr conn, const QString &sourcePath, virStoragePoolPtr dstPool,
                      const QString &dstName, const ProgressCallback &progress,
                      const CancelCheck &cancelled, QString *dstPath, QString *error)
{
    VolGuard source{virStorageVolLookupByPath(conn, sourcePath.toUtf8().constData())};
    if (!source.vol)
        return fail(error, QStringLiteral("找不到源卷：%1").arg(sourcePath));

    virStorageVolInfo sourceInfo;
    if (virStorageVolGetInfo(source.vol, &sourceInfo) < 0)
        return fail(error, libvirtdata::lastErrorText());

    {
        VolGuard existing{virStorageVolLookupByName(dstPool, dstName.toUtf8().constData())};
        if (existing.vol)
            return fail(error, QStringLiteral("目标卷已存在：%1").arg(dstName));
        virResetLastError();
    }

    const QString xml = QStringLiteral(
        "<volume><name>%1</name><capacity unit='bytes'>%2</capacity>"
        "<target><format type='%3'/></target>"
        "<permissions><mode>0660</mode><owner>64055</owner><group>64055</group></permissions>"
        "</volume>")
        .arg(escapeXml(dstName))
        .arg(sourceInfo.capacity)
        .arg(volumeFormat(source.vol));
    VolGuard destination{virStorageVolCreateXML(dstPool, xml.toUtf8().constData(), 0)};
    if (!destination.vol)
        return fail(error, QStringLiteral("创建目标卷失败：%1").arg(libvirtdata::lastErrorText()));

    const auto discardDestination = [&destination] {
        if (destination.vol) {
            virStorageVolDelete(destination.vol, 0);
            virStorageVolFree(destination.vol);
            destination.vol = nullptr;
        }
    };
    const auto cancelledNow = [&cancelled] { return cancelled && cancelled(); };

    QTemporaryFile temp(QDir::tempPath() + QStringLiteral("/kvm-assistant-copy-XXXXXX"));
    if (!temp.open()) {
        discardDestination();
        return fail(error, QStringLiteral("无法创建复制临时文件"));
    }

    const qint64 estimate = qMax<qint64>(1, qint64(sourceInfo.allocation));
    QByteArray buffer(4 * 1024 * 1024, 0);

    virStreamPtr download = virStreamNew(conn, 0);
    if (!download) {
        discardDestination();
        return fail(error, libvirtdata::lastErrorText());
    }
    if (virStorageVolDownload(source.vol, download, 0, 0, 0) < 0) {
        const QString detail = libvirtdata::lastErrorText();
        virStreamFree(download);
        discardDestination();
        return fail(error, QStringLiteral("读取源卷失败：%1").arg(detail));
    }

    qint64 downloaded = 0;
    for (;;) {
        if (cancelledNow()) {
            virStreamAbort(download);
            virStreamFree(download);
            discardDestination();
            return fail(error, QStringLiteral("已取消"));
        }
        const int got = virStreamRecv(download, buffer.data(), size_t(buffer.size()));
        if (got < 0) {
            const QString detail = libvirtdata::lastErrorText();
            virStreamAbort(download);
            virStreamFree(download);
            discardDestination();
            return fail(error, QStringLiteral("读取源卷失败：%1").arg(detail));
        }
        if (got == 0)
            break;
        if (temp.write(buffer.constData(), got) != got) {
            virStreamAbort(download);
            virStreamFree(download);
            discardDestination();
            return fail(error, QStringLiteral("写入临时文件失败"));
        }
        downloaded += got;
        if (progress) {
            progress(int(qMin<qint64>(49, 50 * downloaded / estimate)),
                     QStringLiteral("正在复制磁盘…"));
        }
    }
    if (virStreamFinish(download) < 0) {
        const QString detail = libvirtdata::lastErrorText();
        virStreamFree(download);
        discardDestination();
        return fail(error, QStringLiteral("结束读取流失败：%1").arg(detail));
    }
    virStreamFree(download);

    if (downloaded <= 0) {
        discardDestination();
        return fail(error, QStringLiteral("源卷为空：%1").arg(sourcePath));
    }
    temp.flush();
    temp.seek(0);

    virStreamPtr upload = virStreamNew(conn, 0);
    if (!upload) {
        discardDestination();
        return fail(error, libvirtdata::lastErrorText());
    }
    if (virStorageVolUpload(destination.vol, upload, 0,
                            static_cast<unsigned long long>(downloaded), 0) < 0) {
        const QString detail = libvirtdata::lastErrorText();
        virStreamFree(upload);
        discardDestination();
        return fail(error, QStringLiteral("写入目标卷失败：%1").arg(detail));
    }

    qint64 sent = 0;
    while (!temp.atEnd()) {
        if (cancelledNow()) {
            virStreamAbort(upload);
            virStreamFree(upload);
            discardDestination();
            return fail(error, QStringLiteral("已取消"));
        }
        const QByteArray chunk = temp.read(4 * 1024 * 1024);
        if (chunk.isEmpty())
            break;
        if (virStreamSend(upload, chunk.constData(), size_t(chunk.size())) < 0) {
            const QString detail = libvirtdata::lastErrorText();
            virStreamAbort(upload);
            virStreamFree(upload);
            discardDestination();
            return fail(error, QStringLiteral("写入目标卷失败：%1").arg(detail));
        }
        sent += chunk.size();
        if (progress) {
            progress(50 + int(50 * sent / qMax<qint64>(1, downloaded)),
                     QStringLiteral("正在写入目标卷…"));
        }
    }
    if (virStreamFinish(upload) < 0) {
        const QString detail = libvirtdata::lastErrorText();
        virStreamFree(upload);
        discardDestination();
        return fail(error, QStringLiteral("结束写入流失败：%1").arg(detail));
    }
    virStreamFree(upload);

    char *path = virStorageVolGetPath(destination.vol);
    if (!path) {
        discardDestination();
        return fail(error, libvirtdata::lastErrorText());
    }
    *dstPath = QString::fromUtf8(path);
    free(path);
    if (progress)
        progress(100, QStringLiteral("复制完成"));
    virStorageVolFree(destination.vol);
    destination.vol = nullptr;
    return true;
}

void deleteVolumeByPath(virConnectPtr conn, const QString &path, QStringList *failures)
{
    virResetLastError();
    virStorageVolPtr volume = virStorageVolLookupByPath(conn, path.toUtf8().constData());
    if (!volume) {
        virResetLastError();
        return;
    }
    if (virStorageVolDelete(volume, 0) < 0 && failures)
        *failures << QStringLiteral("%1（%2）").arg(path, libvirtdata::lastErrorText());
    virStorageVolFree(volume);
}

struct SnapshotMeta {
    QString name;
    QString parent;
    QString xml;
    bool current = false;
};

// 字节复制保留 qcow2 内部快照记录，但 libvirt 的快照元数据按域名存放；
// 克隆后用 REDEFINE 重新登记，父快照先于子快照。
bool redefineSnapshots(virDomainPtr source, virDomainPtr clone, const QString &newName,
                       const QString &newUuid, const QHash<QString, QString> &diskPathMap,
                       QString *error)
{
    virDomainSnapshotPtr *snapshots = nullptr;
    const int count = virDomainListAllSnapshots(source, &snapshots, 0);
    if (count < 0)
        return fail(error, QStringLiteral("读取源快照失败：%1").arg(libvirtdata::lastErrorText()));
    if (count == 0) {
        free(snapshots);
        return true;
    }

    QVector<SnapshotMeta> metas;
    for (int i = 0; i < count; ++i) {
        virDomainSnapshotPtr snapshot = snapshots[i];
        if (!snapshot)
            continue;
        SnapshotMeta meta;
        if (const char *name = virDomainSnapshotGetName(snapshot))
            meta.name = QString::fromUtf8(name);
        meta.current = virDomainSnapshotIsCurrent(snapshot, 0) == 1;
        if (virDomainSnapshotPtr parent = virDomainSnapshotGetParent(snapshot, 0)) {
            if (const char *parentName = virDomainSnapshotGetName(parent))
                meta.parent = QString::fromUtf8(parentName);
            virDomainSnapshotFree(parent);
        } else {
            virResetLastError();
        }
        if (char *xml = virDomainSnapshotGetXMLDesc(snapshot, 0)) {
            meta.xml = QString::fromUtf8(xml);
            free(xml);
        } else {
            virResetLastError();
        }
        metas.append(meta);
        virDomainSnapshotFree(snapshot);
    }
    free(snapshots);

    QStringList done;
    int remaining = metas.size();
    while (remaining > 0) {
        bool progressed = false;
        for (const SnapshotMeta &meta : metas) {
            if (done.contains(meta.name))
                continue;
            if (!meta.parent.isEmpty() && !done.contains(meta.parent))
                continue;

            QString rewriteError;
            const QString xml = domaincopy::rewriteSnapshotForClone(
                meta.xml, newName, newUuid, diskPathMap, &rewriteError);
            if (xml.isEmpty())
                return fail(error, rewriteError);

            unsigned int flags = VIR_DOMAIN_SNAPSHOT_CREATE_REDEFINE;
            if (meta.current)
                flags |= VIR_DOMAIN_SNAPSHOT_CREATE_CURRENT;
            virResetLastError();
            virDomainSnapshotPtr redefined =
                virDomainSnapshotCreateXML(clone, xml.toUtf8().constData(), flags);
            if (!redefined) {
                return fail(error, QStringLiteral("登记克隆快照失败：%1")
                                       .arg(libvirtdata::lastErrorText()));
            }
            virDomainSnapshotFree(redefined);
            done << meta.name;
            --remaining;
            progressed = true;
        }
        if (!progressed)
            return fail(error, QStringLiteral("快照父子关系无法排序，克隆中止"));
    }
    return true;
}

// 热插网卡：q35 域的热插槽由 libvirt 启动时按设备数自动生成，追加第二块网卡时
// 可能已无空闲 PCIe 插槽（qemu 不支持热插 pcie-root-port）。此时降级为只写配置，
// 并通过 note 告知用户关机重启后生效，避免功能直接失败。
bool attachNicDevice(virDomainPtr domain, const QString &deviceXml, const QString &label,
                     QString *error, QString *note)
{
    const unsigned int liveFlags =
        VIR_DOMAIN_DEVICE_MODIFY_LIVE | VIR_DOMAIN_DEVICE_MODIFY_CONFIG;
    const bool active = virDomainIsActive(domain) == 1;
    virResetLastError();
    if (active && virDomainAttachDeviceFlags(domain, deviceXml.toUtf8().constData(),
                                             liveFlags) == 0) {
        return true;
    }
    if (!active) {
        virResetLastError();
        if (virDomainAttachDeviceFlags(domain, deviceXml.toUtf8().constData(),
                                       VIR_DOMAIN_DEVICE_MODIFY_CONFIG) < 0) {
            return fail(error, label.arg(libvirtdata::lastErrorText()));
        }
        return true;
    }

    const QString liveError = libvirtdata::lastErrorText();
    const bool slotShortage =
        liveError.contains(QStringLiteral("PCI"), Qt::CaseInsensitive)
        || liveError.contains(QStringLiteral("插槽"))
        || liveError.contains(QStringLiteral("slot"), Qt::CaseInsensitive);
    if (!slotShortage)
        return fail(error, label.arg(liveError));

    virResetLastError();
    if (virDomainAttachDeviceFlags(domain, deviceXml.toUtf8().constData(),
                                   VIR_DOMAIN_DEVICE_MODIFY_CONFIG) < 0) {
        return fail(error, label.arg(liveError + QStringLiteral("；写入配置也失败：")
                                               + libvirtdata::lastErrorText()));
    }
    if (note) {
        *note = QStringLiteral("虚拟机正在运行且 PCI 插槽已用尽：网卡已写入配置，"
                               "关机重启后生效。");
    }
    return true;
}

QString networkIpv4Cidr(virNetworkPtr network);
QStringList otherNetworkCidrs(virConnectPtr conn, const QString &excludeName);
bool migrateNetworkSubnetOn(virConnectPtr conn, const QString &networkName,
                            const QString &newCidr, const QString &kind, QString *error,
                            QString *note);

// 在给定连接上确保 hostonly0 存在、活动并自启。
// 新创建时使用默认建议网段 192.168.10.0/24（与主机冲突则自动换候选）；
// 既有 hostonly0 若仍是旧默认网段 192.168.150.0/24，会迁移到新的默认建议网段。
bool ensureHostOnlyNetworkOn(virConnectPtr conn, QString *error, QString *note)
{
    const QString name = QStringLiteral("hostonly0");
    const QStringList hostCidrs = hostIpv4Cidrs();
    const QStringList otherNetworks = otherNetworkCidrs(conn, name);
    QStringList usedCidrs = hostCidrs;
    usedCidrs += otherNetworks;
    const QString preferred = netlogic::pickSubnetAvoiding(
        netlogic::hostOnlySubnetCandidates(), usedCidrs, netlogic::pickHostOnlySubnet(hostCidrs));
    virResetLastError();
    virNetworkPtr network = virNetworkLookupByName(conn, name.toUtf8().constData());
    if (!network) {
        const QString cidr = preferred;
        const QString xml = netlogic::hostOnlyNetworkXml(name, cidr);
        network = virNetworkDefineXML(conn, xml.toUtf8().constData());
        if (!network)
            return fail(error, QStringLiteral("定义仅主机网络 %1 失败：%2")
                                   .arg(name, libvirtdata::lastErrorText()));
        if (note) {
            *note = QStringLiteral("已创建仅主机网络 %1（%2，仅本机互通，不能上外网）。")
                        .arg(name, cidr);
        }
    } else {
        const QString currentCidr = networkIpv4Cidr(network);
        if (currentCidr == netlogic::legacyHostOnlySubnet() && preferred != currentCidr) {
            const QString validation = netlogic::subnetValidationError(
                preferred, hostCidrs, otherNetworks);
            if (validation.isEmpty()) {
                virNetworkFree(network);
                network = nullptr;
                QString migrateNote;
                QString migrateError;
                if (migrateNetworkSubnetOn(conn, name, preferred, QStringLiteral("hostonly"),
                                           &migrateError, &migrateNote)) {
                    if (note)
                        *note = migrateNote;
                    virResetLastError();
                    network = virNetworkLookupByName(conn, name.toUtf8().constData());
                    if (!network)
                        return fail(error, QStringLiteral("迁移后查找仅主机网络失败：%1")
                                               .arg(libvirtdata::lastErrorText()));
                } else {
                    // 迁移失败且已回滚：保留旧网段，避免阻断虚拟机启动
                    virResetLastError();
                    network = virNetworkLookupByName(conn, name.toUtf8().constData());
                    if (!network)
                        return fail(error, QStringLiteral("仅主机网络迁移失败且无法恢复：%1")
                                               .arg(migrateError));
                    if (error)
                        error->clear();
                    if (note) {
                        *note = QStringLiteral("仅主机网络迁移到 %1 失败，已保留原网段 %2：%3")
                                    .arg(preferred, currentCidr, migrateError);
                    }
                }
            }
        }
    }
    if (virNetworkIsActive(network) != 1) {
        virResetLastError();
        if (virNetworkCreate(network) < 0) {
            const QString detail = libvirtdata::lastErrorText();
            virNetworkFree(network);
            return fail(error, QStringLiteral("启动仅主机网络失败：%1").arg(detail));
        }
    }
    virNetworkSetAutostart(network, 1);
    virNetworkFree(network);
    return true;
}

QString networkIpv4Cidr(virNetworkPtr network)
{
    if (!network)
        return QString();
    char *xml = virNetworkGetXMLDesc(network, 0);
    if (!xml)
        return QString();
    const QString result = netlogic::networkIpv4CidrFromXml(QString::fromUtf8(xml));
    free(xml);
    return result;
}

// 收集除 excludeName 外所有已定义 libvirt 网络的 IPv4 网段，用于冲突校验。
QStringList otherNetworkCidrs(virConnectPtr conn, const QString &excludeName)
{
    QStringList cidrs;
    virNetworkPtr *networks = nullptr;
    const int count = virConnectListAllNetworks(
        conn, &networks,
        VIR_CONNECT_LIST_NETWORKS_ACTIVE | VIR_CONNECT_LIST_NETWORKS_INACTIVE);
    if (count < 0) {
        virResetLastError();
        return cidrs;
    }
    for (int i = 0; i < count; ++i) {
        virNetworkPtr network = networks[i];
        if (!network)
            continue;
        const char *rawName = virNetworkGetName(network);
        const QString name = rawName ? QString::fromUtf8(rawName) : QString();
        if (name != excludeName) {
            const QString cidr = networkIpv4Cidr(network);
            if (!cidr.isEmpty())
                cidrs << cidr;
        }
        virNetworkFree(network);
    }
    free(networks);
    return cidrs;
}

// 校验网段是否可用于指定网络（排除自身）；返回空串表示可用。
QString validateNetworkSubnetOn(virConnectPtr conn, const QString &networkName,
                                const QString &cidr)
{
    return netlogic::subnetValidationError(cidr, hostIpv4Cidrs(),
                                           otherNetworkCidrs(conn, networkName));
}

struct DetachedNic {
    QString domainName;
    QString mac;
    QString deviceXml;
};

QString elementXml(const QDomElement &element)
{
    QString xml;
    QTextStream stream(&xml);
    element.save(stream, 4);
    return xml;
}

bool waitDomainNicGone(virDomainPtr domain, const QString &mac, int timeoutMs)
{
    if (mac.isEmpty())
        return true;
    for (int waited = 0; waited <= timeoutMs; waited += 100) {
        const QString liveXml = domainXml(domain, 0);
        if (liveXml.isEmpty() || !liveXml.contains(mac, Qt::CaseInsensitive))
            return true;
        usleep(100000);
    }
    return false;
}

void restoreNetwork(virConnectPtr conn, const QString &name, const QString &xml)
{
    virResetLastError();
    virNetworkPtr network = virNetworkLookupByName(conn, name.toUtf8().constData());
    if (!network)
        network = virNetworkDefineXML(conn, xml.toUtf8().constData());
    if (!network)
        return;
    if (virNetworkIsActive(network) != 1)
        virNetworkCreate(network);
    virNetworkSetAutostart(network, 1);
    virNetworkFree(network);
}

void reattachDetachedNics(virConnectPtr conn, const QVector<DetachedNic> &detached,
                          QStringList *failures)
{
    for (const DetachedNic &nic : detached) {
        QString lookupError;
        DomainGuard domain{lookup(conn, nic.domainName, &lookupError)};
        if (!domain.domain) {
            if (failures) {
                *failures << QStringLiteral("%1（查找虚拟机失败：%2）")
                                 .arg(nic.domainName, lookupError);
            }
            continue;
        }
        virResetLastError();
        if (virDomainAttachDeviceFlags(domain.domain, nic.deviceXml.toUtf8().constData(),
                                       VIR_DOMAIN_DEVICE_MODIFY_LIVE) < 0) {
            if (failures) {
                *failures << QStringLiteral("%1（%2）")
                                 .arg(nic.domainName, libvirtdata::lastErrorText());
            }
        }
    }
}

// 将已有网络迁移到新网段（NAT / 仅主机 / 私有网络通用）。
// 运行中的虚拟机先热摘除使用该网络的网卡，重建网络后再热挂回，避免网络被占用而迁移失败；
// 任一步失败都会尽量恢复旧网络与原网卡。
bool migrateNetworkSubnetOn(virConnectPtr conn, const QString &networkName,
                            const QString &newCidr, const QString &kind, QString *error,
                            QString *note)
{
    // 1. 收集并热摘除所有运行中虚拟机上使用该网络的网卡
    virResetLastError();
    virDomainPtr *domains = nullptr;
    const int domainCount =
        virConnectListAllDomains(conn, &domains, VIR_CONNECT_LIST_DOMAINS_ACTIVE);
    if (domainCount < 0) {
        return fail(error, QStringLiteral("读取运行中虚拟机失败：%1")
                               .arg(libvirtdata::lastErrorText()));
    }

    QVector<DetachedNic> detached;
    QString detachError;
    for (int i = 0; i < domainCount && detachError.isEmpty(); ++i) {
        virDomainPtr domain = domains[i];
        if (!domain)
            continue;
        const QString name = QString::fromUtf8(virDomainGetName(domain));
        const QString xml = domainXml(domain, VIR_DOMAIN_XML_INACTIVE);
        QDomDocument doc;
        if (xml.isEmpty() || !doc.setContent(xml)) {
            detachError = QStringLiteral("读取虚拟机「%1」配置失败").arg(name);
            break;
        }
        const QDomNodeList interfaces = doc.elementsByTagName(QStringLiteral("interface"));
        for (int j = 0; j < interfaces.size(); ++j) {
            const QDomElement interface = interfaces.at(j).toElement();
            if (interface.attribute(QStringLiteral("type")) != QLatin1String("network"))
                continue;
            const QDomElement source = interface.firstChildElement(QStringLiteral("source"));
            if (source.attribute(QStringLiteral("network")) != networkName)
                continue;
            const QString mac = interface.firstChildElement(QStringLiteral("mac"))
                                    .attribute(QStringLiteral("address")).trimmed();
            const QString deviceXml = elementXml(interface);
            virResetLastError();
            if (virDomainDetachDeviceFlags(domain, deviceXml.toUtf8().constData(),
                                           VIR_DOMAIN_DEVICE_MODIFY_LIVE) < 0) {
                detachError = QStringLiteral("迁移网络「%1」前摘除虚拟机「%2」的网卡失败：%3")
                                  .arg(networkName, name, libvirtdata::lastErrorText());
                break;
            }
            detached.append({name, mac, deviceXml});
            if (!waitDomainNicGone(domain, mac, 3000)) {
                detachError = QStringLiteral("等待虚拟机「%1」网卡摘除超时").arg(name);
                break;
            }
        }
    }
    if (domains) {
        for (int i = 0; i < domainCount; ++i) {
            if (domains[i])
                virDomainFree(domains[i]);
        }
        free(domains);
    }
    if (!detachError.isEmpty()) {
        QStringList failures;
        reattachDetachedNics(conn, detached, &failures);
        if (!failures.isEmpty()) {
            detachError += QStringLiteral("；恢复网卡失败：%1")
                               .arg(failures.join(QStringLiteral("；")));
        }
        return fail(error, detachError);
    }

    // 2. 保存旧网络 XML，销毁并删除旧网络，按新网段重建
    virResetLastError();
    virNetworkPtr oldNetwork = virNetworkLookupByName(conn, networkName.toUtf8().constData());
    if (!oldNetwork) {
        const QString detail = libvirtdata::lastErrorText();
        QStringList failures;
        reattachDetachedNics(conn, detached, &failures);
        return fail(error, QStringLiteral("读取网络「%1」失败：%2").arg(networkName, detail));
    }
    const bool wasActive = virNetworkIsActive(oldNetwork) == 1;
    char *oldXmlRaw = virNetworkGetXMLDesc(oldNetwork, wasActive ? VIR_NETWORK_XML_INACTIVE : 0);
    const QString oldXml = oldXmlRaw ? QString::fromUtf8(oldXmlRaw) : QString();
    free(oldXmlRaw);
    if (oldXml.isEmpty()) {
        const QString detail = libvirtdata::lastErrorText();
        virNetworkFree(oldNetwork);
        QStringList failures;
        reattachDetachedNics(conn, detached, &failures);
        return fail(error, QStringLiteral("读取网络「%1」配置失败：%2").arg(networkName, detail));
    }
    const QString oldCidr = netlogic::networkIpv4CidrFromXml(oldXml);

    if (wasActive) {
        virResetLastError();
        if (virNetworkDestroy(oldNetwork) < 0) {
            const QString detail = libvirtdata::lastErrorText();
            virNetworkFree(oldNetwork);
            QStringList failures;
            reattachDetachedNics(conn, detached, &failures);
            return fail(error, QStringLiteral("停止旧网络「%1」失败：%2").arg(networkName, detail));
        }
    }
    virResetLastError();
    if (virNetworkUndefine(oldNetwork) < 0) {
        const QString detail = libvirtdata::lastErrorText();
        virNetworkFree(oldNetwork);
        restoreNetwork(conn, networkName, oldXml);
        QStringList failures;
        reattachDetachedNics(conn, detached, &failures);
        return fail(error, QStringLiteral("删除旧网络「%1」配置失败：%2").arg(networkName, detail));
    }
    virNetworkFree(oldNetwork);

    const QString newXml = netlogic::networkXml(networkName, newCidr, kind);
    virNetworkPtr newNetwork = virNetworkDefineXML(conn, newXml.toUtf8().constData());
    bool started = false;
    if (newNetwork) {
        virResetLastError();
        started = virNetworkCreate(newNetwork) == 0;
    }
    if (!newNetwork || !started) {
        const QString detail = libvirtdata::lastErrorText();
        if (newNetwork) {
            virNetworkUndefine(newNetwork);
            virNetworkFree(newNetwork);
        }
        restoreNetwork(conn, networkName, oldXml);
        QStringList failures;
        reattachDetachedNics(conn, detached, &failures);
        return fail(error, QStringLiteral("按新网段重建网络「%1」失败：%2").arg(networkName, detail));
    }
    virNetworkSetAutostart(newNetwork, 1);
    virNetworkFree(newNetwork);

    // 3. 热挂回原网卡
    QStringList failures;
    reattachDetachedNics(conn, detached, &failures);
    if (note) {
        if (networkName == QLatin1String("default") && kind == QLatin1String("nat")) {
            *note = QStringLiteral("default 网络已从 %1 切换到 %2，避免与虚拟机内部 libvirt 默认网络冲突。")
                        .arg(netlogic::libvirtDefaultNatSubnet(), newCidr);
        } else {
            *note = QStringLiteral("网络「%1」的网段已从 %2 切换到 %3。")
                        .arg(networkName, oldCidr.isEmpty() ? QStringLiteral("未知") : oldCidr,
                             newCidr);
        }
        if (!failures.isEmpty()) {
            *note += QStringLiteral("部分网卡未能热挂回（%1），重启对应虚拟机后恢复。")
                         .arg(failures.join(QStringLiteral("；")));
        }
    }
    return true;
}

// 在给定连接上确保 default NAT 网络存在、活动并自启。
// 干净系统可能未预置 default（libvirt-daemon-config-network 未装）；若主机已占用
// 192.168.122.0/24 则选第一个不冲突的备用网段，避免虚拟机无法联网。
// 既有 default 若仍使用 libvirt 默认网段 192.168.122.0/24，也会迁移到安全网段：
// 虚拟机内部若嵌套安装 libvirt / KVM 助手，其默认网络同样占用该网段，会抢走 NAT 网关与 DNS 路由。
bool ensureNatNetworkOn(virConnectPtr conn, QString *error, QString *note)
{
    const QStringList hostCidrs = hostIpv4Cidrs();
    const QString standard = netlogic::libvirtDefaultNatSubnet();
    bool standardConflict = false;
    for (const QString &host : hostCidrs) {
        if (netlogic::cidrOverlaps(standard, host)) {
            standardConflict = true;
            break;
        }
    }
    const QStringList otherNetworks = otherNetworkCidrs(conn, QStringLiteral("default"));
    QStringList usedCidrs = hostCidrs;
    usedCidrs += otherNetworks;
    const QString preferred = netlogic::pickSubnetAvoiding(
        netlogic::natSubnetCandidates(), usedCidrs, netlogic::pickNatSubnet(hostCidrs));
    const bool preferredConflict =
        !netlogic::subnetValidationError(preferred, hostCidrs, otherNetworks).isEmpty();

    virResetLastError();
    virNetworkPtr network = virNetworkLookupByName(conn, "default");
    if (!network) {
        const QString cidr = preferred;
        const QString xml = netlogic::natNetworkXml(QStringLiteral("default"), cidr);
        network = virNetworkDefineXML(conn, xml.toUtf8().constData());
        if (!network)
            return fail(error, QStringLiteral("定义默认网络 default 失败：%1")
                                   .arg(libvirtdata::lastErrorText()));
        if (note) {
            if (cidr == standard)
                *note = QStringLiteral("已自动创建默认 NAT 网络 default（%1）。").arg(cidr);
            else if (preferredConflict)
                *note = QStringLiteral("默认建议网段 %1 与主机网段冲突，已自动创建默认 NAT 网络 default（%2）。")
                            .arg(netlogic::defaultNatSubnet(), cidr);
            else
                *note = QStringLiteral("已自动创建默认 NAT 网络 default（%1，避开 libvirt 默认网段 %2）。")
                            .arg(cidr, standard);
        }
    } else {
        const QString currentCidr = networkIpv4Cidr(network);
        bool migrated = false;
        if (currentCidr == standard && preferred != standard && !preferredConflict) {
            virNetworkFree(network);
            network = nullptr;
            QString migrateNote;
            QString migrateError;
            if (migrateNetworkSubnetOn(conn, QStringLiteral("default"), preferred,
                                       QStringLiteral("nat"), &migrateError, &migrateNote)) {
                migrated = true;
                if (note)
                    *note = migrateNote;
                virResetLastError();
                network = virNetworkLookupByName(conn, "default");
                if (!network) {
                    return fail(error, QStringLiteral("迁移后查找 default 网络失败：%1")
                                           .arg(libvirtdata::lastErrorText()));
                }
            } else {
                // 迁移失败且已回滚：继续使用旧网络，避免直接阻断虚拟机启动
                virResetLastError();
                network = virNetworkLookupByName(conn, "default");
                if (!network)
                    return fail(error, QStringLiteral("默认网络迁移失败且无法恢复：%1")
                                           .arg(migrateError));
                if (error)
                    error->clear();
                if (note) {
                    *note = QStringLiteral("default 网络迁移到新网段失败，已保留原配置：%1")
                                .arg(migrateError);
                }
            }
        }
        if (!migrated && note && standardConflict) {
            *note = QStringLiteral("default 网络使用 192.168.122.0/24，与主机网段冲突："
                                   "虚拟机可能无法联网；可删除并按备用网段重建 default 网络。");
        }
    }
    if (virNetworkIsActive(network) != 1) {
        virResetLastError();
        if (virNetworkCreate(network) < 0) {
            const QString detail = libvirtdata::lastErrorText();
            virNetworkFree(network);
            return fail(error, QStringLiteral("启动默认网络失败：%1").arg(detail));
        }
    }
    virNetworkSetAutostart(network, 1);
    virNetworkFree(network);
    return true;
}

// 确保指定虚拟网络存在、活动并自启：default/hostonly0 按场景自动创建，其余要求已定义。
bool ensureNetworkReadyOn(virConnectPtr conn, const QString &name, QString *error, QString *note)
{
    if (name == QLatin1String("default"))
        return ensureNatNetworkOn(conn, error, note);
    if (name == QLatin1String("hostonly0"))
        return ensureHostOnlyNetworkOn(conn, error, note);

    virResetLastError();
    virNetworkPtr network = virNetworkLookupByName(conn, name.toUtf8().constData());
    if (!network)
        return fail(error, QStringLiteral("虚拟机引用的虚拟网络「%1」不存在：请先在"
                                          "「编辑 › 网络编辑器」中创建该网络，"
                                          "或在 设置 › 网络适配器 中改用 NAT / 仅主机。")
                               .arg(name));
    if (virNetworkIsActive(network) != 1) {
        virResetLastError();
        if (virNetworkCreate(network) < 0) {
            const QString detail = libvirtdata::lastErrorText();
            virNetworkFree(network);
            return fail(error, QStringLiteral("启动虚拟网络「%1」失败：%2").arg(name, detail));
        }
    }
    virNetworkSetAutostart(network, 1);
    virNetworkFree(network);
    return true;
}

// 启动/重启虚拟机前，确保其引用的所有 type='network' 虚拟网络已定义、活动并自启。
// 这是「虚拟机刚启动时网络无法访问」的根因修复：此前仅在环境安装/修复编排中调用
// ensureDefaultNetwork，宿主机重启后或干净系统未预置 default 时，VM 启动后网卡无网络。
bool ensureDomainNetworksOn(virConnectPtr conn, virDomainPtr domain, QString *error, QString *note)
{
    const QString xml = domainXml(domain, VIR_DOMAIN_XML_INACTIVE);
    if (xml.isEmpty())
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));
    QDomDocument doc;
    if (!doc.setContent(xml))
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));

    QStringList ensured;
    QStringList notes;
    const QDomNodeList interfaces = doc.elementsByTagName(QStringLiteral("interface"));
    for (int i = 0; i < interfaces.size(); ++i) {
        const QDomElement interface = interfaces.at(i).toElement();
        if (interface.attribute(QStringLiteral("type")) != QLatin1String("network"))
            continue;
        const QDomElement source = interface.firstChildElement(QStringLiteral("source"));
        const QString network = source.attribute(QStringLiteral("network")).trimmed();
        if (network.isEmpty() || ensured.contains(network))
            continue;
        QString oneNote;
        if (!ensureNetworkReadyOn(conn, network, error, &oneNote))
            return false;
        if (!oneNote.isEmpty())
            notes << oneNote;
        ensured << network;
    }
    if (note && !notes.isEmpty())
        *note = notes.join(QStringLiteral("；"));
    return true;
}

// 从域 XML 推断新加网卡应使用的型号：沿用已有网卡的型号（与 guest OS 匹配），否则 virtio。
QString nicModelForDomain(const QDomDocument &doc)
{
    const QDomNodeList interfaces = doc.elementsByTagName(QStringLiteral("interface"));
    for (int i = 0; i < interfaces.size(); ++i) {
        const QDomElement interface = interfaces.at(i).toElement();
        const QDomElement model = interface.firstChildElement(QStringLiteral("model"));
        const QString type = model.attribute(QStringLiteral("type")).trimmed();
        if (vmconfiglogic::nicModels().contains(type))
            return type;
    }
    return QStringLiteral("virtio");
}

} // namespace

QStringList hostNetworkCidrs()
{
    return hostIpv4Cidrs();
}

bool updateNetworkSubnet(const QString &name, const QString &cidr, QString *error, QString *note)
{
    const QString networkName = name.trimmed();
    if (networkName.isEmpty())
        return fail(error, QStringLiteral("网络名称不能为空。"));
    const QString normalized = netlogic::normalizeCidr(cidr);
    if (normalized.isEmpty())
        return fail(error, QStringLiteral("网段格式不正确，请按「192.168.10.0/24」的格式填写。"));

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    virResetLastError();
    virNetworkPtr network = virNetworkLookupByName(conn.conn, networkName.toUtf8().constData());
    if (!network)
        return fail(error, QStringLiteral("网络「%1」不存在：%2")
                               .arg(networkName, libvirtdata::lastErrorText()));
    char *xmlRaw = virNetworkGetXMLDesc(network, VIR_NETWORK_XML_INACTIVE);
    if (!xmlRaw) {
        virResetLastError();
        xmlRaw = virNetworkGetXMLDesc(network, 0);
    }
    const QString xml = xmlRaw ? QString::fromUtf8(xmlRaw) : QString();
    free(xmlRaw);
    virNetworkFree(network);
    if (xml.isEmpty())
        return fail(error, QStringLiteral("读取网络「%1」配置失败：%2")
                               .arg(networkName, libvirtdata::lastErrorText()));

    const QString kind = netlogic::networkKindFromXml(networkName, xml);
    if (kind == QLatin1String("other"))
        return fail(error, QStringLiteral("网络「%1」不是 NAT / 仅主机 / 私有网络，暂不支持修改网段。")
                               .arg(networkName));
    const QString currentCidr = netlogic::networkIpv4CidrFromXml(xml);
    if (currentCidr == normalized)
        return true; // 幂等：网段未变化

    const QString validation = validateNetworkSubnetOn(conn.conn, networkName, normalized);
    if (!validation.isEmpty())
        return fail(error, validation);
    return migrateNetworkSubnetOn(conn.conn, networkName, normalized, kind, error, note);
}

bool createPrivateNetwork(const QString &name, const QString &cidr, QString *error, QString *note)
{
    const QString networkName = name.trimmed();
    if (!netlogic::isValidNetworkName(networkName))
        return fail(error, QStringLiteral("网络名称只能包含字母、数字、下划线、短横线和点，"
                                          "以字母或数字开头，最长 32 个字符。"));
    if (networkName == QLatin1String("default") || networkName == QLatin1String("hostonly0"))
        return fail(error, QStringLiteral("「%1」是内置网络名称，请换一个名称。").arg(networkName));
    const QString normalized = netlogic::normalizeCidr(cidr);
    if (normalized.isEmpty())
        return fail(error, QStringLiteral("网段格式不正确，请按「192.168.20.0/24」的格式填写。"));

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    virResetLastError();
    virNetworkPtr existing = virNetworkLookupByName(conn.conn, networkName.toUtf8().constData());
    if (existing) {
        virNetworkFree(existing);
        return fail(error, QStringLiteral("网络「%1」已存在，请换一个名称。").arg(networkName));
    }
    virResetLastError();
    const QString validation = validateNetworkSubnetOn(conn.conn, QString(), normalized);
    if (!validation.isEmpty())
        return fail(error, validation);

    const QString xml = netlogic::isolatedNetworkXml(networkName, normalized);
    if (xml.isEmpty())
        return fail(error, QStringLiteral("生成网络配置失败，请检查网段。"));
    virResetLastError();
    virNetworkPtr network = virNetworkDefineXML(conn.conn, xml.toUtf8().constData());
    if (!network)
        return fail(error, QStringLiteral("创建私有网络「%1」失败：%2")
                               .arg(networkName, libvirtdata::lastErrorText()));
    virResetLastError();
    if (virNetworkCreate(network) < 0) {
        const QString detail = libvirtdata::lastErrorText();
        virNetworkUndefine(network);
        virNetworkFree(network);
        return fail(error, QStringLiteral("启动私有网络「%1」失败：%2").arg(networkName, detail));
    }
    virNetworkSetAutostart(network, 1);
    virNetworkFree(network);
    if (note) {
        *note = QStringLiteral("已创建私有网络「%1」（%2）：接入该网络的虚拟机之间可互相通信，"
                               "不能访问外部网络。")
                    .arg(networkName, normalized);
    }
    return true;
}

bool deleteNetwork(const QString &name, QString *error, QString *note)
{
    const QString networkName = name.trimmed();
    if (networkName == QLatin1String("default") || networkName == QLatin1String("hostonly0"))
        return fail(error, QStringLiteral("内置网络「%1」不能删除，只能修改网段。").arg(networkName));
    if (networkName.isEmpty())
        return fail(error, QStringLiteral("网络名称不能为空。"));

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    virResetLastError();
    virNetworkPtr network = virNetworkLookupByName(conn.conn, networkName.toUtf8().constData());
    if (!network)
        return fail(error, QStringLiteral("网络「%1」不存在：%2")
                               .arg(networkName, libvirtdata::lastErrorText()));
    char *xmlRaw = virNetworkGetXMLDesc(network, 0);
    const QString xml = xmlRaw ? QString::fromUtf8(xmlRaw) : QString();
    free(xmlRaw);
    if (netlogic::networkKindFromXml(networkName, xml) != QLatin1String("private")) {
        virNetworkFree(network);
        return fail(error, QStringLiteral("只能删除私有网络；网络「%1」不是可删除的私有网络。")
                               .arg(networkName));
    }

    // 被任何虚拟机引用时拒绝删除，避免虚拟机下次启动无网络。
    QStringList users;
    virDomainPtr *domains = nullptr;
    const int domainCount = virConnectListAllDomains(
        conn.conn, &domains,
        VIR_CONNECT_LIST_DOMAINS_ACTIVE | VIR_CONNECT_LIST_DOMAINS_INACTIVE);
    if (domainCount < 0) {
        const QString detail = libvirtdata::lastErrorText();
        virNetworkFree(network);
        return fail(error, QStringLiteral("读取虚拟机列表失败：%1").arg(detail));
    }
    for (int i = 0; i < domainCount; ++i) {
        virDomainPtr domain = domains[i];
        if (!domain)
            continue;
        const QString domainName = QString::fromUtf8(virDomainGetName(domain));
        const QString domainXmlText = domainXml(domain, VIR_DOMAIN_XML_INACTIVE);
        QDomDocument doc;
        if (doc.setContent(domainXmlText)) {
            const QDomNodeList interfaces = doc.elementsByTagName(QStringLiteral("interface"));
            for (int j = 0; j < interfaces.size(); ++j) {
                const QDomElement interface = interfaces.at(j).toElement();
                if (interface.attribute(QStringLiteral("type")) != QLatin1String("network"))
                    continue;
                if (interface.firstChildElement(QStringLiteral("source"))
                        .attribute(QStringLiteral("network")) == networkName) {
                    users << domainName;
                    break;
                }
            }
        }
        virDomainFree(domain);
    }
    free(domains);
    if (!users.isEmpty()) {
        virNetworkFree(network);
        return fail(error, QStringLiteral("网络「%1」正在被虚拟机 %2 使用，请先在这些虚拟机的"
                                          "网络设置中切换连接方式后再删除。")
                               .arg(networkName, users.join(QStringLiteral("、"))));
    }

    if (virNetworkIsActive(network) == 1) {
        virResetLastError();
        if (virNetworkDestroy(network) < 0) {
            const QString detail = libvirtdata::lastErrorText();
            virNetworkFree(network);
            return fail(error, QStringLiteral("停止私有网络「%1」失败：%2").arg(networkName, detail));
        }
    }
    virResetLastError();
    if (virNetworkUndefine(network) < 0) {
        const QString detail = libvirtdata::lastErrorText();
        virNetworkFree(network);
        return fail(error, QStringLiteral("删除私有网络「%1」失败：%2").arg(networkName, detail));
    }
    virNetworkFree(network);
    if (note)
        *note = QStringLiteral("已删除私有网络「%1」。").arg(networkName);
    return true;
}

QVector<uint> keyCodesFor(const QString &combo, QString *error)
{
    // Linux input-event-codes（keycodes，不是 X11 keycode）
    static const QHash<QString, uint> codes{
        {QStringLiteral("ctrl"), 29},      // KEY_LEFTCTRL
        {QStringLiteral("control"), 29},
        {QStringLiteral("alt"), 56},       // KEY_LEFTALT
        {QStringLiteral("shift"), 42},     // KEY_LEFTSHIFT
        {QStringLiteral("del"), 111},      // KEY_DELETE
        {QStringLiteral("delete"), 111},
        {QStringLiteral("backspace"), 14},
        {QStringLiteral("bksp"), 14},
        {QStringLiteral("print"), 99},
        {QStringLiteral("prtsc"), 99},
        {QStringLiteral("printscreen"), 99},
        {QStringLiteral("sysrq"), 99},
        {QStringLiteral("esc"), 1},        // KEY_ESC
        {QStringLiteral("escape"), 1},
        {QStringLiteral("tab"), 15},       // KEY_TAB
        {QStringLiteral("enter"), 28},     // KEY_ENTER
        {QStringLiteral("return"), 28},
        {QStringLiteral("space"), 57},
        {QStringLiteral("insert"), 110},
        {QStringLiteral("home"), 102},
        {QStringLiteral("end"), 107},
        {QStringLiteral("pageup"), 104},
        {QStringLiteral("pagedown"), 109},
        {QStringLiteral("left"), 105},
        {QStringLiteral("right"), 106},
        {QStringLiteral("up"), 103},
        {QStringLiteral("down"), 108},
        {QStringLiteral("f1"), 59},
        {QStringLiteral("f2"), 60},
        {QStringLiteral("f3"), 61},
        {QStringLiteral("f4"), 62},
        {QStringLiteral("f5"), 63},
        {QStringLiteral("f6"), 64},
        {QStringLiteral("f7"), 65},
        {QStringLiteral("f8"), 66},
        {QStringLiteral("f9"), 67},
        {QStringLiteral("f10"), 68},
        {QStringLiteral("f11"), 87},
        {QStringLiteral("f12"), 88},
    };

    QVector<uint> result;
    const QStringList parts = combo.split(QLatin1Char('+'), Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        if (error)
            *error = QStringLiteral("按键组合不能为空");
        return result;
    }
    for (const QString &part : parts) {
        const QString key = part.trimmed().toLower();
        auto it = codes.constFind(key);
        if (it == codes.constEnd()) {
            if (error)
                *error = QStringLiteral("不支持的按键：%1").arg(part.trimmed());
            return QVector<uint>();
        }
        result << it.value();
    }
    return result;
}

QStringList diskPathsFromXml(const QString &xml)
{
    QStringList paths;
    QDomDocument doc;
    if (!doc.setContent(xml))
        return paths;

    const QDomNodeList disks = doc.elementsByTagName(QStringLiteral("disk"));
    for (int i = 0; i < disks.size(); ++i) {
        const QDomElement disk = disks.at(i).toElement();
        if (disk.attribute(QStringLiteral("device")) != QLatin1String("disk"))
            continue;
        if (disk.attribute(QStringLiteral("type")) != QLatin1String("file"))
            continue;
        const QDomElement source = disk.firstChildElement(QStringLiteral("source"));
        if (source.isNull())
            continue;
        const QString file = source.attribute(QStringLiteral("file"));
        if (!file.isEmpty())
            paths << file;
    }
    return paths;
}

bool canRename(bool uefi, bool active, QString *reason)
{
    if (active) {
        if (reason)
            *reason = QStringLiteral("请先关机再重命名");
        return false;
    }
    if (uefi) {
        // T-21/D5：nvram 同步性未实测前，一期禁用 UEFI 重命名。
        if (reason)
            *reason = QStringLiteral("UEFI 虚拟机重命名待 nvram 同步实测，暂不支持");
        return false;
    }
    return true;
}

bool startDomain(const QString &name, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;
    // 启动前确保 VM 引用的虚拟网络已定义、活动并自启，避免「启动后无网络」。
    if (!ensureDomainNetworksOn(conn.conn, domain.domain, error, nullptr))
        return false;
    virResetLastError();
    if (virDomainCreate(domain.domain) < 0)
        return fail(error, QStringLiteral("启动失败：%1").arg(libvirtdata::lastErrorText()));
    return true;
}

bool shutdownDomain(const QString &name, QString *error)
{
    return callDomainAction(name, error, "关机", [](virDomainPtr d) {
        return virDomainShutdown(d);
    });
}

bool forceOffDomain(const QString &name, QString *error)
{
    return callDomainAction(name, error, "强制断电", [](virDomainPtr d) {
        return virDomainDestroy(d);
    });
}

bool forceRebootDomain(const QString &name, QString *error)
{
    // 强制重启 = destroy + create。与正常 reboot(virDomainReboot) 区别：
    // 客户机系统卡死时无法响应正常重启请求，只能在宿主机层面断电再开机。
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;
    virResetLastError();
    if (virDomainDestroy(domain.domain) < 0)
        return fail(error, QStringLiteral("强制重启失败（断电）：%1").arg(
                               libvirtdata::lastErrorText()));
    // 重新开机前同样确保虚拟网络就绪，避免重启后网络不可用。
    if (!ensureDomainNetworksOn(conn.conn, domain.domain, error, nullptr))
        return false;
    virResetLastError();
    if (virDomainCreate(domain.domain) < 0)
        return fail(error, QStringLiteral("强制重启失败（开机）：%1").arg(
                               libvirtdata::lastErrorText()));
    return true;
}

bool pauseDomain(const QString &name, QString *error)
{
    return callDomainAction(name, error, "暂停", [](virDomainPtr d) {
        return virDomainSuspend(d);
    });
}

bool resumeDomain(const QString &name, QString *error)
{
    return callDomainAction(name, error, "恢复运行", [](virDomainPtr d) {
        return virDomainResume(d);
    });
}

bool rebootDomain(const QString &name, QString *error)
{
    return callDomainAction(name, error, "重启", [](virDomainPtr d) {
        return virDomainReboot(d, 0);
    });
}

bool saveState(const QString &name, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;
    if (virDomainIsActive(domain.domain) != 1)
        return fail(error, QStringLiteral("只有运行中的虚拟机可以保存状态"));
    virResetLastError();
    if (virDomainManagedSave(domain.domain, 0) < 0)
        return fail(error, QStringLiteral("保存状态失败：%1").arg(libvirtdata::lastErrorText()));
    return true;
}

bool restoreState(const QString &name, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;
    if (virDomainIsActive(domain.domain) == 1)
        return fail(error, QStringLiteral("虚拟机已在运行"));
    if (virDomainHasManagedSaveImage(domain.domain, 0) != 1)
        return fail(error, QStringLiteral("没有可恢复的保存状态"));
    // 恢复前同样确保虚拟网络就绪，避免恢复后网络不可用。
    if (!ensureDomainNetworksOn(conn.conn, domain.domain, error, nullptr))
        return false;
    virResetLastError();
    if (virDomainCreate(domain.domain) < 0)
        return fail(error, QStringLiteral("恢复状态失败：%1").arg(libvirtdata::lastErrorText()));
    return true;
}

bool discardSavedState(const QString &name, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;
    if (virDomainIsActive(domain.domain) == 1)
        return fail(error, QStringLiteral("请先关机再放弃保存状态"));
    if (virDomainHasManagedSaveImage(domain.domain, 0) != 1)
        return fail(error, QStringLiteral("没有可放弃的保存状态"));
    virResetLastError();
    if (virDomainManagedSaveRemove(domain.domain, 0) < 0)
        return fail(error, QStringLiteral("放弃保存状态失败：%1").arg(libvirtdata::lastErrorText()));
    return true;
}

bool hasManagedSave(const QString &name, bool *has, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;
    const int result = virDomainHasManagedSaveImage(domain.domain, 0);
    if (result < 0)
        return fail(error, libvirtdata::lastErrorText());
    if (has)
        *has = result == 1;
    return true;
}

bool renameDomain(const QString &oldName, const QString &newName, QString *error)
{
    const QString nameProblem = xmlbuilder::nameError(newName);
    if (!nameProblem.isEmpty())
        return fail(error, nameProblem);

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    virDomainPtr domain = lookup(conn.conn, oldName, error);
    if (!domain)
        return false;

    virDomainInfo info;
    if (virDomainGetInfo(domain, &info) < 0) {
        const QString message = libvirtdata::lastErrorText();
        virDomainFree(domain);
        return fail(error, message);
    }

    const QString xml = domainXml(domain, VIR_DOMAIN_XML_INACTIVE);
    QString reason;
    if (!canRename(isUefiXml(xml), info.state != VIR_DOMAIN_SHUTOFF, &reason)) {
        virDomainFree(domain);
        return fail(error, reason);
    }

    virResetLastError();
    // 本机 libvirt 9.10 的 virDomainRename 返回 int（0 成功），不返回新对象。
    if (virDomainRename(domain, newName.toUtf8().constData(), 0) < 0) {
        const QString message = libvirtdata::lastErrorText();
        virDomainFree(domain);
        return fail(error, message);
    }
    virDomainFree(domain);
    return true;
}

bool setNote(const QString &name, const QString &note, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;

    const QByteArray utf8 = note.toUtf8();
    virResetLastError();
    if (virDomainSetMetadata(domain.domain, VIR_DOMAIN_METADATA_DESCRIPTION,
                             note.isEmpty() ? nullptr : utf8.constData(),
                             nullptr, nullptr, 0) < 0) {
        return fail(error, QStringLiteral("保存备注失败：%1").arg(libvirtdata::lastErrorText()));
    }
    return true;
}

bool removeDomain(const QString &name, bool removeDisks, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;

    if (virDomainIsActive(domain.domain) == 1)
        return fail(error, QStringLiteral("请先关机再删除"));

    // 先删全部快照（含子快照），否则 undefine 会被拒绝。
    virDomainSnapshotPtr *snapshots = nullptr;
    const int snapshotCount = virDomainListAllSnapshots(domain.domain, &snapshots, 0);
    if (snapshotCount < 0)
        return fail(error, QStringLiteral("读取快照失败：%1").arg(libvirtdata::lastErrorText()));
    for (int i = 0; i < snapshotCount; ++i) {
        if (!snapshots[i])
            continue;
        virResetLastError();
        const int rc = virDomainSnapshotDelete(snapshots[i], VIR_DOMAIN_SNAPSHOT_DELETE_CHILDREN);
        virDomainSnapshotFree(snapshots[i]);
        if (rc < 0) {
            free(snapshots);
            return fail(error, QStringLiteral("删除快照失败：%1").arg(libvirtdata::lastErrorText()));
        }
    }
    free(snapshots);

    const QString xml = domainXml(domain.domain, VIR_DOMAIN_XML_INACTIVE);
    const QStringList diskPaths = diskPathsFromXml(xml);

    unsigned int flags = 0;
    if (isUefiXml(xml))
        flags |= VIR_DOMAIN_UNDEFINE_NVRAM;
    if (virDomainHasManagedSaveImage(domain.domain, 0) == 1)
        flags |= VIR_DOMAIN_UNDEFINE_MANAGED_SAVE;

    virResetLastError();
    if (virDomainUndefineFlags(domain.domain, flags) < 0)
        return fail(error, QStringLiteral("删除虚拟机失败：%1").arg(libvirtdata::lastErrorText()));

    if (!removeDisks)
        return true;

    // 只删 libvirt 能识别的卷；不直接删任意文件路径，避免误删用户文件。
    QStringList failures;
    for (const QString &path : diskPaths) {
        virResetLastError();
        virStorageVolPtr volume = virStorageVolLookupByPath(conn.conn, path.toUtf8().constData());
        if (!volume) {
            virResetLastError();
            continue;
        }
        const int rc = virStorageVolDelete(volume, 0);
        const QString detail = rc < 0 ? libvirtdata::lastErrorText() : QString();
        virStorageVolFree(volume);
        if (rc < 0)
            failures << QStringLiteral("%1（%2）").arg(path, detail);
    }
    if (!failures.isEmpty())
        return fail(error, QStringLiteral("虚拟机已删除，但磁盘删除失败：%1").arg(failures.join(QStringLiteral("；"))));
    return true;
}

bool sendKey(const QString &name, const QString &combo, QString *error)
{
    QString keyError;
    const QVector<uint> keyCodes = keyCodesFor(combo, &keyError);
    if (keyCodes.isEmpty())
        return fail(error, keyError);

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;

    virResetLastError();
    QVector<uint> codes = keyCodes;   // virDomainSendKey 需要非 const 指针
    if (virDomainSendKey(domain.domain, 0, 1000, codes.data(),
                         int(codes.size()), 0) < 0) {
        return fail(error, QStringLiteral("发送按键失败：%1").arg(libvirtdata::lastErrorText()));
    }
    return true;
}

bool changeMedia(const QString &name, const QString &isoPath, QString *error)
{
    if (!QFileInfo(isoPath).isFile())
        return fail(error, QStringLiteral("ISO 文件不存在：%1").arg(isoPath));
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;

    const bool active = virDomainIsActive(domain.domain) == 1;
    const QString xml = domainXml(domain.domain, active ? 0 : VIR_DOMAIN_XML_INACTIVE);
    QDomDocument doc;
    if (!doc.setContent(xml))
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));

    QDomElement cdrom;
    const QDomNodeList disks = doc.elementsByTagName(QStringLiteral("disk"));
    for (int i = 0; i < disks.size(); ++i) {
        const QDomElement disk = disks.at(i).toElement();
        if (disk.attribute(QStringLiteral("device")) == QLatin1String("cdrom")) {
            cdrom = disk;
            break;
        }
    }
    if (cdrom.isNull())
        return fail(error, QStringLiteral("该虚拟机没有光驱"));
    if (cdrom.attribute(QStringLiteral("type")) != QLatin1String("file"))
        return fail(error, QStringLiteral("仅支持 file 类型光驱换盘"));

    QDomElement source = cdrom.firstChildElement(QStringLiteral("source"));
    if (source.isNull()) {
        source = doc.createElement(QStringLiteral("source"));
        cdrom.appendChild(source);
    }
    source.setAttribute(QStringLiteral("file"), isoPath);

    // virDomainUpdateDeviceFlags 需要单个设备 XML，不是整个 domain XML。
    QString deviceXml;
    QTextStream stream(&deviceXml);
    cdrom.save(stream, 4);
    const QByteArray updated = deviceXml.toUtf8();
    const unsigned int flags = active
        ? (VIR_DOMAIN_DEVICE_MODIFY_LIVE | VIR_DOMAIN_DEVICE_MODIFY_CONFIG)
        : VIR_DOMAIN_DEVICE_MODIFY_CONFIG;

    virResetLastError();
    if (virDomainUpdateDeviceFlags(domain.domain, updated.constData(), flags) < 0) {
        return fail(error, QStringLiteral("换盘失败：%1").arg(libvirtdata::lastErrorText()));
    }
    return true;
}

bool createSnapshot(const QString &domainName, const QString &snapshotName,
                    const QString &description, bool includeMemory, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    // 界面状态可能滞后（例如从外部工具关机），以 libvirt 实际状态为准：
    // 关机域不能创建含内存状态的快照。
    if (includeMemory && virDomainIsActive(domain.domain) != 1)
        includeMemory = false;

    const QByteArray xml =
        snapshotlogic::snapshotXml(snapshotName, description, includeMemory).toUtf8();
    virResetLastError();
    virDomainSnapshotPtr snapshot =
        virDomainSnapshotCreateXML(domain.domain, xml.constData(), 0);
    if (!snapshot) {
        return fail(error, QStringLiteral("创建快照失败：%1").arg(libvirtdata::lastErrorText()));
    }
    virDomainSnapshotFree(snapshot);
    return true;
}

bool revertSnapshot(const QString &domainName, const QString &snapshotName, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    virDomainSnapshotPtr snapshot = lookupSnapshot(domain.domain, snapshotName, error);
    if (!snapshot)
        return false;

    virResetLastError();
    const int rc = virDomainRevertToSnapshot(snapshot, 0);
    const QString detail = rc < 0 ? libvirtdata::lastErrorText() : QString();
    virDomainSnapshotFree(snapshot);
    if (rc < 0)
        return fail(error, QStringLiteral("回滚失败：%1").arg(detail));
    return true;
}

bool deleteSnapshot(const QString &domainName, const QString &snapshotName,
                    bool deleteChildren, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    virDomainSnapshotPtr snapshot = lookupSnapshot(domain.domain, snapshotName, error);
    if (!snapshot)
        return false;

    virResetLastError();
    const unsigned int flags =
        deleteChildren ? VIR_DOMAIN_SNAPSHOT_DELETE_CHILDREN : 0u;
    const int rc = virDomainSnapshotDelete(snapshot, flags);
    const QString detail = rc < 0 ? libvirtdata::lastErrorText() : QString();
    virDomainSnapshotFree(snapshot);
    if (rc < 0)
        return fail(error, QStringLiteral("删除快照失败：%1").arg(detail));
    return true;
}

bool defineDirectoryPool(const QString &poolName, const QString &path, QString *error)
{
    if (poolName.trimmed().isEmpty())
        return fail(error, QStringLiteral("存储池名称不能为空"));
    if (!QDir::isAbsolutePath(path))
        return fail(error, QStringLiteral("存储目录必须是绝对路径"));

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;

    PoolGuard existing{virStoragePoolLookupByName(conn.conn, poolName.toUtf8().constData())};
    if (existing.pool)
        return fail(error, QStringLiteral("存储池已存在：%1").arg(poolName));
    virResetLastError();

    QDir().mkpath(path);
    if (!QFile::setPermissions(path,
                               QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                   | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                                   | QFileDevice::ExeGroup | QFileDevice::ReadOther
                                   | QFileDevice::ExeOther)) {
        return fail(error, QStringLiteral("无法设置存储目录权限：%1").arg(path));
    }

    const QString xml = QStringLiteral(
        "<pool type='dir'><name>%1</name><target><path>%2</path></target>"
        "<permissions><mode>0755</mode><owner>%3</owner><group>%4</group></permissions></pool>")
        .arg(escapeXml(poolName), escapeXml(path))
        .arg(getuid())
        .arg(getgid());
    virStoragePoolPtr pool = virStoragePoolDefineXML(conn.conn, xml.toUtf8().constData(), 0);
    if (!pool)
        return fail(error, QStringLiteral("创建存储池失败：%1").arg(libvirtdata::lastErrorText()));

    virStoragePoolBuild(pool, 0);   // 目录已存在时会报错，继续 Create
    if (virStoragePoolCreate(pool, 0) < 0) {
        const QString detail = libvirtdata::lastErrorText();
        virStoragePoolUndefine(pool);
        virStoragePoolFree(pool);
        return fail(error, QStringLiteral("启动存储池失败：%1").arg(detail));
    }
    // 所有用户创建的目录池都随 libvirtd 开机自动激活，避免重启后池停用导致
    // ISO 库、卷列表或存储池容量信息不可用。
    virStoragePoolSetAutostart(pool, 1);
    virStoragePoolRefresh(pool, 0);
    virStoragePoolFree(pool);
    return true;
}

bool deletePool(const QString &poolName, bool deleteVolumes, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;

    PoolGuard pool{virStoragePoolLookupByName(conn.conn, poolName.toUtf8().constData())};
    if (!pool.pool) {
        virResetLastError();
        return fail(error, QStringLiteral("存储池不存在：%1").arg(poolName));
    }

    QStringList failures;
    if (deleteVolumes) {
        virStorageVolPtr *volumes = nullptr;
        const int count = virStoragePoolListAllVolumes(pool.pool, &volumes, 0);
        if (count < 0) {
            virResetLastError();
        } else {
            for (int i = 0; i < count; ++i) {
                if (!volumes[i])
                    continue;
                // 目录型条目（池目录内的子目录）不是本应用创建的卷：跳过，绝不递归删除。
                if (char *rawPath = virStorageVolGetPath(volumes[i])) {
                    const QString volumePath = QString::fromUtf8(rawPath);
                    free(rawPath);
                    if (QFileInfo(volumePath).isDir()) {
                        virStorageVolFree(volumes[i]);
                        continue;
                    }
                }
                virResetLastError();
                if (virStorageVolDelete(volumes[i], 0) < 0)
                    failures << libvirtdata::lastErrorText();
                virStorageVolFree(volumes[i]);
            }
            free(volumes);
        }
    }

    if (virStoragePoolIsActive(pool.pool) == 1) {
        virResetLastError();
        if (virStoragePoolDestroy(pool.pool) < 0)
            failures << libvirtdata::lastErrorText();
    }

    virResetLastError();
    if (virStoragePoolUndefine(pool.pool) < 0)
        failures << libvirtdata::lastErrorText();

    if (!failures.isEmpty())
        return fail(error, QStringLiteral("删除存储池失败：%1")
                               .arg(failures.join(QStringLiteral("；"))));
    return true;
}

bool ensurePoolRunningAutostart(const QString &poolName, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;

    PoolGuard pool{virStoragePoolLookupByName(conn.conn, poolName.toUtf8().constData())};
    if (!pool.pool) {
        virResetLastError();
        return fail(error, QStringLiteral("存储池不存在：%1").arg(poolName));
    }
    if (virStoragePoolIsActive(pool.pool) != 1) {
        virResetLastError();
        if (virStoragePoolCreate(pool.pool, 0) < 0)
            return fail(error, QStringLiteral("启动存储池失败：%1")
                                   .arg(libvirtdata::lastErrorText()));
    }
    virResetLastError();
    if (virStoragePoolSetAutostart(pool.pool, 1) < 0)
        return fail(error, QStringLiteral("设置开机自启失败：%1")
                               .arg(libvirtdata::lastErrorText()));
    virStoragePoolRefresh(pool.pool, 0);
    return true;
}

bool resizeDisk(const QString &domainName, const QString &diskTarget,
                qint64 newCapacityBytes, QString *error)
{
    if (newCapacityBytes <= 0)
        return fail(error, QStringLiteral("新容量必须大于 0"));

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    const bool active = virDomainIsActive(domain.domain) == 1;
    const QString xml = domainXml(domain.domain, VIR_DOMAIN_XML_INACTIVE);
    QDomDocument doc;
    if (!doc.setContent(xml))
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));

    QString diskPath;
    const QDomNodeList disks = doc.elementsByTagName(QStringLiteral("disk"));
    for (int i = 0; i < disks.size(); ++i) {
        const QDomElement disk = disks.at(i).toElement();
        if (disk.attribute(QStringLiteral("device")) != QLatin1String("disk"))
            continue;
        const QDomElement target = disk.firstChildElement(QStringLiteral("target"));
        if (target.attribute(QStringLiteral("dev")) != diskTarget)
            continue;
        const QDomElement source = disk.firstChildElement(QStringLiteral("source"));
        diskPath = source.attribute(QStringLiteral("file"));
        break;
    }
    if (diskPath.isEmpty())
        return fail(error, QStringLiteral("未找到可扩容的本地磁盘：%1").arg(diskTarget));

    const int snapshotCount = virDomainSnapshotNum(domain.domain, 0);
    if (snapshotCount > 0) {
        return fail(error, QStringLiteral("该虚拟机含 %1 个内部快照，扩容前请先删除快照")
                               .arg(snapshotCount));
    }

    unsigned long long currentCapacity = 0;
    if (active) {
        virDomainBlockInfo info;
        if (virDomainGetBlockInfo(domain.domain, diskTarget.toUtf8().constData(), &info, 0) == 0)
            currentCapacity = info.capacity;
    } else {
        virStorageVolPtr volume =
            virStorageVolLookupByPath(conn.conn, diskPath.toUtf8().constData());
        if (volume) {
            virStorageVolInfo info;
            if (virStorageVolGetInfo(volume, &info) == 0)
                currentCapacity = info.capacity;
            virStorageVolFree(volume);
        } else {
            virResetLastError();
        }
    }
    if (currentCapacity > 0 && newCapacityBytes <= qint64(currentCapacity))
        return fail(error, QStringLiteral("新容量必须大于当前容量，不支持缩小"));

    virResetLastError();
    int rc = -1;
    if (active) {
        rc = virDomainBlockResize(domain.domain, diskTarget.toUtf8().constData(),
                                  static_cast<unsigned long long>(newCapacityBytes),
                                  VIR_DOMAIN_BLOCK_RESIZE_BYTES);
    } else {
        VolGuard volume{virStorageVolLookupByPath(conn.conn, diskPath.toUtf8().constData())};
        if (!volume.vol)
            return fail(error, QStringLiteral("未找到磁盘对应卷：%1").arg(diskPath));
        rc = virStorageVolResize(volume.vol,
                                 static_cast<unsigned long long>(newCapacityBytes), 0);
    }
    if (rc < 0)
        return fail(error, QStringLiteral("扩容失败：%1").arg(libvirtdata::lastErrorText()));
    return true;
}

bool migrateDisks(const QString &domainName, const QString &targetPoolName, bool deleteOld,
                  const ProgressCallback &progress, const CancelCheck &cancelled, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    if (virDomainIsActive(domain.domain) == 1)
        return fail(error, QStringLiteral("请先关机再迁移存储位置"));

    const QString xml = domainXml(domain.domain, VIR_DOMAIN_XML_INACTIVE);
    const QVector<SourceDisk> disks = fileDisks(xml);
    if (disks.isEmpty())
        return fail(error, QStringLiteral("该虚拟机没有可迁移的本地磁盘"));

    PoolGuard target{virStoragePoolLookupByName(conn.conn, targetPoolName.toUtf8().constData())};
    if (!target.pool)
        return fail(error, QStringLiteral("存储池不存在：%1").arg(targetPoolName));
    if (virStoragePoolIsActive(target.pool) != 1 && virStoragePoolCreate(target.pool, 0) < 0)
        return fail(error, QStringLiteral("无法启动目标池：%1").arg(libvirtdata::lastErrorText()));
    virStoragePoolRefresh(target.pool, 0);

    if (!poolHasSpace(conn.conn, target.pool, disks, error))
        return false;

    QHash<QString, QString> pathMap;
    QStringList newPaths;
    for (int i = 0; i < disks.size(); ++i) {
        const SourceDisk &disk = disks.at(i);
        const QString dstName = QFileInfo(disk.path).fileName();
        const auto perDisk = [&](int percent, const QString &message) {
            if (progress)
                progress((i * 100 + percent) / disks.size(), message);
        };
        QString newPath;
        if (!copyVolumeToPool(conn.conn, disk.path, target.pool, dstName, perDisk, cancelled,
                              &newPath, error)) {
            for (const QString &path : newPaths)
                deleteVolumeByPath(conn.conn, path, nullptr);
            return false;
        }
        pathMap.insert(disk.path, newPath);
        newPaths << newPath;
    }

    QString rewriteError;
    const QString newXml = domaincopy::rewriteDiskPaths(xml, pathMap, &rewriteError);
    if (newXml.isEmpty()) {
        for (const QString &path : newPaths)
            deleteVolumeByPath(conn.conn, path, nullptr);
        return fail(error, rewriteError);
    }

    virResetLastError();
    virDomainPtr redefined = virDomainDefineXML(conn.conn, newXml.toUtf8().constData());
    if (!redefined) {
        const QString detail = libvirtdata::lastErrorText();
        for (const QString &path : newPaths)
            deleteVolumeByPath(conn.conn, path, nullptr);
        return fail(error, QStringLiteral("更新虚拟机配置失败：%1").arg(detail));
    }
    virDomainFree(redefined);

    if (deleteOld) {
        QStringList failures;
        for (const SourceDisk &disk : disks)
            deleteVolumeByPath(conn.conn, disk.path, &failures);
        if (!failures.isEmpty()) {
            return fail(error, QStringLiteral("迁移已完成，但旧卷删除失败：%1")
                                   .arg(failures.join(QStringLiteral("；"))));
        }
    }

    if (progress)
        progress(100, QStringLiteral("迁移完成"));
    return true;
}

bool cloneDomain(const QString &sourceName, const QString &newName,
                 const QString &targetPoolName, const ProgressCallback &progress,
                 const CancelCheck &cancelled, QString *error)
{
    const QString nameProblem = domaincopy::nameError(newName, QStringList());
    if (!nameProblem.isEmpty())
        return fail(error, nameProblem);

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard source{lookup(conn.conn, sourceName, error)};
    if (!source.domain)
        return false;

    if (virDomainIsActive(source.domain) == 1)
        return fail(error, QStringLiteral("请先关机再克隆"));

    const QString trimmedName = newName.trimmed();
    virResetLastError();
    DomainGuard existing{lookup(conn.conn, trimmedName, nullptr)};
    if (existing.domain)
        return fail(error, QStringLiteral("虚拟机名称已存在：%1").arg(trimmedName));
    virResetLastError();

    const QString xml = domainXml(source.domain, VIR_DOMAIN_XML_INACTIVE);
    const QVector<SourceDisk> disks = fileDisks(xml);
    if (disks.isEmpty())
        return fail(error, QStringLiteral("该虚拟机没有可克隆的本地磁盘"));

    PoolGuard target{virStoragePoolLookupByName(conn.conn, targetPoolName.toUtf8().constData())};
    if (!target.pool)
        return fail(error, QStringLiteral("存储池不存在：%1").arg(targetPoolName));
    if (virStoragePoolIsActive(target.pool) != 1 && virStoragePoolCreate(target.pool, 0) < 0)
        return fail(error, QStringLiteral("无法启动目标池：%1").arg(libvirtdata::lastErrorText()));
    virStoragePoolRefresh(target.pool, 0);

    if (!poolHasSpace(conn.conn, target.pool, disks, error))
        return false;

    QHash<QString, QString> pathMap;
    QStringList newPaths;
    for (int i = 0; i < disks.size(); ++i) {
        const SourceDisk &disk = disks.at(i);
        const QString dstName =
            QStringLiteral("%1-disk%2.qcow2").arg(trimmedName).arg(i + 1);
        const auto perDisk = [&](int percent, const QString &message) {
            if (progress)
                progress((i * 100 + percent) / disks.size(), message);
        };
        QString newPath;
        if (!copyVolumeToPool(conn.conn, disk.path, target.pool, dstName, perDisk, cancelled,
                              &newPath, error)) {
            for (const QString &path : newPaths)
                deleteVolumeByPath(conn.conn, path, nullptr);
            return false;
        }
        pathMap.insert(disk.path, newPath);
        newPaths << newPath;
    }

    QString rewriteError;
    const QString newUuid = domaincopy::newUuid();
    const QString newXml =
        domaincopy::rewriteForClone(xml, trimmedName, newUuid, pathMap,
                                    QRandomGenerator::global()->generate(), &rewriteError);
    if (newXml.isEmpty()) {
        for (const QString &path : newPaths)
            deleteVolumeByPath(conn.conn, path, nullptr);
        return fail(error, rewriteError);
    }

    virResetLastError();
    virDomainPtr cloned = virDomainDefineXML(conn.conn, newXml.toUtf8().constData());
    if (!cloned) {
        const QString detail = libvirtdata::lastErrorText();
        for (const QString &path : newPaths)
            deleteVolumeByPath(conn.conn, path, nullptr);
        return fail(error, QStringLiteral("定义克隆虚拟机失败：%1").arg(detail));
    }

    // qcow2 内部快照记录已随字节复制保留，这里重新登记 libvirt 快照元数据。
    if (!redefineSnapshots(source.domain, cloned, trimmedName, newUuid, pathMap, error)) {
        virDomainUndefineFlags(cloned,
                               VIR_DOMAIN_UNDEFINE_NVRAM | VIR_DOMAIN_UNDEFINE_MANAGED_SAVE);
        virDomainFree(cloned);
        for (const QString &path : newPaths)
            deleteVolumeByPath(conn.conn, path, nullptr);
        return false;
    }
    virDomainFree(cloned);

    if (progress)
        progress(100, QStringLiteral("克隆完成"));
    return true;
}

bool cloneDomainLinked(const QString &sourceName, const QString &newName,
                       const QString &targetPoolName, const ProgressCallback &progress,
                       const CancelCheck &cancelled, QString *error)
{
    const QString nameProblem = domaincopy::nameError(newName, QStringList());
    if (!nameProblem.isEmpty())
        return fail(error, nameProblem);

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard source{lookup(conn.conn, sourceName, error)};
    if (!source.domain)
        return false;

    if (virDomainIsActive(source.domain) == 1)
        return fail(error, QStringLiteral("请先关机再链接克隆"));

    const QString trimmedName = newName.trimmed();
    virResetLastError();
    DomainGuard existing{lookup(conn.conn, trimmedName, nullptr)};
    if (existing.domain)
        return fail(error, QStringLiteral("虚拟机名称已存在：%1").arg(trimmedName));
    virResetLastError();

    const QString xml = domainXml(source.domain, VIR_DOMAIN_XML_INACTIVE);
    const QVector<SourceDisk> disks = fileDisks(xml);
    if (disks.isEmpty())
        return fail(error, QStringLiteral("该虚拟机没有可克隆的本地磁盘"));

    PoolGuard target{virStoragePoolLookupByName(conn.conn, targetPoolName.toUtf8().constData())};
    if (!target.pool)
        return fail(error, QStringLiteral("存储池不存在：%1").arg(targetPoolName));
    if (virStoragePoolIsActive(target.pool) != 1 && virStoragePoolCreate(target.pool, 0) < 0)
        return fail(error, QStringLiteral("无法启动目标池：%1").arg(libvirtdata::lastErrorText()));
    virStoragePoolRefresh(target.pool, 0);

    QStringList existingVolumes;
    virStorageVolPtr *volumes = nullptr;
    const int count = virStoragePoolListAllVolumes(target.pool, &volumes, 0);
    if (count >= 0) {
        for (int i = 0; i < count; ++i) {
            if (!volumes[i])
                continue;
            if (const char *name = virStorageVolGetName(volumes[i]))
                existingVolumes << QString::fromUtf8(name);
            virStorageVolFree(volumes[i]);
        }
        free(volumes);
    } else {
        virResetLastError();
    }

    QHash<QString, QString> pathMap;
    QStringList newPaths;
    const auto cleanup = [&] {
        for (const QString &path : newPaths)
            deleteVolumeByPath(conn.conn, path, nullptr);
    };
    const auto failWithCleanup = [&](const QString &message) {
        cleanup();
        return fail(error, message);
    };
    const auto cancelledNow = [&cancelled] { return cancelled && cancelled(); };

    if (progress)
        progress(0, QStringLiteral("正在准备链接克隆…"));

    for (int i = 0; i < disks.size(); ++i) {
        if (cancelledNow())
            return failWithCleanup(QStringLiteral("已取消"));

        const SourceDisk &disk = disks.at(i);
        VolGuard base{virStorageVolLookupByPath(conn.conn, disk.path.toUtf8().constData())};
        if (!base.vol)
            return failWithCleanup(QStringLiteral("找不到源磁盘卷：%1").arg(disk.path));

        virStorageVolInfo baseInfo;
        if (virStorageVolGetInfo(base.vol, &baseInfo) < 0)
            return failWithCleanup(libvirtdata::lastErrorText());

        const QString format = volumeFormat(base.vol);
        const QString formatProblem = clonelogic::formatError(format);
        if (!formatProblem.isEmpty())
            return failWithCleanup(formatProblem);

        const QString volumeName =
            importlogic::volumeName(trimmedName, i + 1, existingVolumes);
        existingVolumes << volumeName;

        const QString volumeXml = clonelogic::linkedVolumeXml(
            volumeName, qint64(baseInfo.capacity), disk.path, format);
        virResetLastError();
        VolGuard overlay{
            virStorageVolCreateXML(target.pool, volumeXml.toUtf8().constData(), 0)};
        if (!overlay.vol)
            return failWithCleanup(QStringLiteral("创建链接磁盘失败：%1")
                                       .arg(libvirtdata::lastErrorText()));

        char *path = virStorageVolGetPath(overlay.vol);
        if (!path) {
            const QString detail = libvirtdata::lastErrorText();
            virStorageVolDelete(overlay.vol, 0);
            return failWithCleanup(detail);
        }
        const QString newPath = QString::fromUtf8(path);
        free(path);
        newPaths << newPath;
        pathMap.insert(disk.path, newPath);

        if (progress) {
            progress((i + 1) * 90 / disks.size(),
                     QStringLiteral("已创建链接磁盘 %1/%2…")
                         .arg(i + 1).arg(disks.size()));
        }
    }

    QString rewriteError;
    const QString newXml =
        domaincopy::rewriteForClone(xml, trimmedName, domaincopy::newUuid(), pathMap,
                                    QRandomGenerator::global()->generate(), &rewriteError);
    if (newXml.isEmpty())
        return failWithCleanup(rewriteError);

    virResetLastError();
    virDomainPtr cloned = virDomainDefineXML(conn.conn, newXml.toUtf8().constData());
    if (!cloned) {
        const QString detail = libvirtdata::lastErrorText();
        return failWithCleanup(QStringLiteral("定义链接克隆虚拟机失败：%1").arg(detail));
    }
    virDomainFree(cloned);
    virStoragePoolRefresh(target.pool, 0);

    if (progress)
        progress(100, QStringLiteral("链接克隆完成"));
    return true;
}

bool applyComputeConfig(const QString &domainName, int vcpu, int memoryMiB, bool rebootNow,
                        QString *error, bool *restartPending)
{
    if (restartPending)
        *restartPending = false;
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    // 冷配置直接改持久 XML：对本机 libvirt 而言，AFFECT_CONFIG 在关机态/运行态
    // 的 vcpu/内存语义不一致，读-改-写更可控。
    const QString xml = domainXml(domain.domain, VIR_DOMAIN_XML_INACTIVE);
    QDomDocument doc;
    if (!doc.setContent(xml))
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));

    QDomElement root = doc.documentElement();
    QDomElement vcpuElement = root.firstChildElement(QStringLiteral("vcpu"));
    if (vcpuElement.isNull()) {
        vcpuElement = doc.createElement(QStringLiteral("vcpu"));
        root.insertAfter(vcpuElement, root.firstChildElement(QStringLiteral("name")));
    }
    while (!vcpuElement.firstChild().isNull())
        vcpuElement.removeChild(vcpuElement.firstChild());
    vcpuElement.appendChild(doc.createTextNode(QString::number(vcpu)));
    if (vcpuElement.hasAttribute(QStringLiteral("current")))
        vcpuElement.setAttribute(QStringLiteral("current"), vcpu);

    const auto setMemory = [&](const QString &tag) {
        QDomElement element = root.firstChildElement(tag);
        if (element.isNull())
            return;
        element.setAttribute(QStringLiteral("unit"), QStringLiteral("MiB"));
        while (!element.firstChild().isNull())
            element.removeChild(element.firstChild());
        element.appendChild(doc.createTextNode(QString::number(memoryMiB)));
    };
    setMemory(QStringLiteral("memory"));
    setMemory(QStringLiteral("currentMemory"));

    virResetLastError();
    virDomainPtr redefined = virDomainDefineXML(conn.conn, doc.toString(4).toUtf8().constData());
    if (!redefined)
        return fail(error, QStringLiteral("保存计算配置失败：%1")
                               .arg(libvirtdata::lastErrorText()));
    virDomainFree(redefined);

    if (rebootNow && virDomainIsActive(domain.domain) == 1) {
        // 冷配置（vcpu/内存）只有在 qemu 进程重建后才会生效：guest 内 reboot
        // 不会重新加载持久 XML，因此这里只发送 ACPI 关机，等待与重新开机交由 worker 定时完成。
        virResetLastError();
        if (virDomainShutdown(domain.domain) < 0) {
            return fail(error, QStringLiteral("配置已保存，但发送关机请求失败：%1")
                                   .arg(libvirtdata::lastErrorText()));
        }
        if (restartPending)
            *restartPending = true;
    }
    return true;
}

bool checkComputeRestart(const QString &domainName, bool *stillRunning, QString *error)
{
    if (stillRunning)
        *stillRunning = true;
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;
    virDomainInfo info;
    virResetLastError();
    if (virDomainGetInfo(domain.domain, &info) < 0)
        return fail(error, QStringLiteral("读取虚拟机状态失败：%1")
                               .arg(libvirtdata::lastErrorText()));
    if (info.state != VIR_DOMAIN_SHUTOFF)
        return true;
    // 重新开机前确保虚拟网络就绪（与 startDomain 同口径）。
    if (!ensureDomainNetworksOn(conn.conn, domain.domain, error, nullptr))
        return false;
    virResetLastError();
    if (virDomainCreate(domain.domain) < 0) {
        return fail(error, QStringLiteral("配置已保存，但重新开机失败：%1")
                               .arg(libvirtdata::lastErrorText()));
    }
    if (stillRunning)
        *stillRunning = false;
    return true;
}

bool setAutostart(const QString &domainName, bool enabled, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    virResetLastError();
    if (virDomainSetAutostart(domain.domain, enabled ? 1 : 0) < 0)
        return fail(error, QStringLiteral("设置开机自启失败：%1")
                               .arg(libvirtdata::lastErrorText()));
    return true;
}

bool setBootOrder(const QString &domainName, const QStringList &devices, QString *error)
{
    const QString problem = vmconfiglogic::bootOrderError(devices);
    if (!problem.isEmpty())
        return fail(error, problem);

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    const QString xml = domainXml(domain.domain, VIR_DOMAIN_XML_INACTIVE);
    QDomDocument doc;
    if (!doc.setContent(xml))
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));

    QDomElement os = doc.documentElement().firstChildElement(QStringLiteral("os"));
    if (os.isNull())
        return fail(error, QStringLiteral("虚拟机 XML 缺少 os 配置"));

    QDomNodeList children = os.childNodes();
    for (int i = children.size() - 1; i >= 0; --i) {
        if (children.at(i).toElement().tagName() == QLatin1String("boot"))
            os.removeChild(children.at(i));
    }
    for (const QString &device : devices) {
        QDomElement boot = doc.createElement(QStringLiteral("boot"));
        boot.setAttribute(QStringLiteral("dev"), device);
        os.appendChild(boot);
    }

    virResetLastError();
    virDomainPtr redefined = virDomainDefineXML(conn.conn, doc.toString(4).toUtf8().constData());
    if (!redefined)
        return fail(error, QStringLiteral("保存引导顺序失败：%1")
                               .arg(libvirtdata::lastErrorText()));
    virDomainFree(redefined);
    return true;
}

bool addNic(const QString &domainName, const QString &model, const QString &mac,
            const QString &network, QString *error, QString *note)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    const QString xml = domainXml(domain.domain, VIR_DOMAIN_XML_INACTIVE);
    QDomDocument doc;
    if (!doc.setContent(xml))
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));
    const int existing = doc.elementsByTagName(QStringLiteral("interface")).size();
    const QString problem = vmconfiglogic::nicError(existing, model, mac);
    if (!problem.isEmpty())
        return fail(error, problem);

    // 目标网络缺失/未激活时先确保就绪（default 自动创建、hostonly0 自动创建），
    // 否则网卡挂到不存在的网络上，虚拟机启动后依然没有网络。
    if (!ensureNetworkReadyOn(conn.conn, network.trimmed(), error, nullptr))
        return false;

    QString buildError;
    const QString deviceXml = vmconfiglogic::nicXml(model, mac, network, &buildError);
    if (deviceXml.isEmpty())
        return fail(error, buildError);

    return attachNicDevice(domain.domain, deviceXml, QStringLiteral("添加网卡失败：%1"),
                           error, note);
}

bool removeNic(const QString &domainName, const QString &mac, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    const bool active = virDomainIsActive(domain.domain) == 1;
    const QString xml = domainXml(domain.domain, active ? 0 : VIR_DOMAIN_XML_INACTIVE);
    QDomDocument doc;
    if (!doc.setContent(xml))
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));

    QDomElement target;
    const QDomNodeList interfaces = doc.elementsByTagName(QStringLiteral("interface"));
    for (int i = 0; i < interfaces.size(); ++i) {
        const QDomElement interface = interfaces.at(i).toElement();
        const QDomElement macElement = interface.firstChildElement(QStringLiteral("mac"));
        if (macElement.attribute(QStringLiteral("address"))
            .compare(mac, Qt::CaseInsensitive) == 0) {
            target = interface;
            break;
        }
    }
    if (target.isNull())
        return fail(error, QStringLiteral("未找到网卡：%1").arg(mac));

    QString deviceXml;
    QTextStream stream(&deviceXml);
    target.save(stream, 4);

    const unsigned int flags = active
        ? (VIR_DOMAIN_DEVICE_MODIFY_LIVE | VIR_DOMAIN_DEVICE_MODIFY_CONFIG)
        : VIR_DOMAIN_DEVICE_MODIFY_CONFIG;
    virResetLastError();
    if (virDomainDetachDeviceFlags(domain.domain, deviceXml.toUtf8().constData(), flags) < 0)
        return fail(error, QStringLiteral("移除网卡失败：%1").arg(libvirtdata::lastErrorText()));
    return true;
}

bool importIsoToPool(const QString &poolName, const QString &sourcePath,
                     const ProgressCallback &progress, const CancelCheck &cancelled,
                     QString *importedPath, QString *error)
{
    const QFileInfo fileInfo(sourcePath);
    if (!fileInfo.isFile())
        return fail(error, QStringLiteral("ISO 文件不存在：%1").arg(sourcePath));
    if (fileInfo.size() <= 0)
        return fail(error, QStringLiteral("ISO 文件为空：%1").arg(sourcePath));

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    PoolGuard pool{virStoragePoolLookupByName(conn.conn, poolName.toUtf8().constData())};
    if (!pool.pool)
        return fail(error, QStringLiteral("存储池不存在：%1").arg(poolName));
    if (virStoragePoolIsActive(pool.pool) != 1 && virStoragePoolCreate(pool.pool, 0) < 0)
        return fail(error, QStringLiteral("无法启动存储池：%1").arg(libvirtdata::lastErrorText()));
    virStoragePoolRefresh(pool.pool, 0);

    QStringList existing;
    virStorageVolPtr *volumes = nullptr;
    const int count = virStoragePoolListAllVolumes(pool.pool, &volumes, 0);
    if (count < 0) {
        virResetLastError();
    } else {
        for (int i = 0; i < count; ++i) {
            if (!volumes[i])
                continue;
            if (const char *name = virStorageVolGetName(volumes[i]))
                existing << QString::fromUtf8(name);
            virStorageVolFree(volumes[i]);
        }
        free(volumes);
    }

    const QString volumeName =
        isolibrary::uniqueVolumeName(fileInfo.fileName(), existing);
    VolGuard volume{createVolume(pool.pool, volumeName, fileInfo.size(), "bytes", "raw",
                                 error)};
    if (!volume.vol)
        return false;

    if (!uploadIso(conn.conn, volume.vol, sourcePath, fileInfo.size(), progress, cancelled,
                   error)) {
        virStorageVolDelete(volume.vol, 0);
        return false;
    }

    char *path = virStorageVolGetPath(volume.vol);
    if (!path)
        return fail(error, libvirtdata::lastErrorText());
    *importedPath = QString::fromUtf8(path);
    free(path);
    virStoragePoolRefresh(pool.pool, 0);
    if (progress)
        progress(100, QStringLiteral("导入完成"));
    return true;
}

bool deleteIsoVolume(const QString &poolName, const QString &volumeName, QString *error)
{
    if (!volumeName.endsWith(QStringLiteral(".iso"), Qt::CaseInsensitive))
        return fail(error, QStringLiteral("仅支持删除 ISO 卷：%1").arg(volumeName));

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    PoolGuard pool{virStoragePoolLookupByName(conn.conn, poolName.toUtf8().constData())};
    if (!pool.pool)
        return fail(error, QStringLiteral("存储池不存在：%1").arg(poolName));
    if (virStoragePoolIsActive(pool.pool) != 1 && virStoragePoolCreate(pool.pool, 0) < 0)
        return fail(error, QStringLiteral("无法启动存储池：%1").arg(libvirtdata::lastErrorText()));
    virStoragePoolRefresh(pool.pool, 0);

    virResetLastError();
    VolGuard volume{virStorageVolLookupByName(pool.pool, volumeName.toUtf8().constData())};
    if (!volume.vol)
        return fail(error, QStringLiteral("卷不存在：%1").arg(volumeName));
    if (virStorageVolDelete(volume.vol, 0) < 0)
        return fail(error, QStringLiteral("删除 ISO 卷失败：%1")
                               .arg(libvirtdata::lastErrorText()));
    return true;
}

bool exportDomainDisks(const QString &domainName, const QString &destDir,
                       const ProgressCallback &progress, const CancelCheck &cancelled,
                       QString *error)
{
    const QFileInfo dirInfo(destDir);
    if (!dirInfo.exists() || !dirInfo.isDir())
        return fail(error, QStringLiteral("备份目录不存在：%1").arg(destDir));
    const QString dest = dirInfo.absoluteFilePath();

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    if (virDomainIsActive(domain.domain) == 1)
        return fail(error, QStringLiteral("请先关机再备份导出"));

    const QString xml = domainXml(domain.domain, VIR_DOMAIN_XML_INACTIVE);
    const QVector<SourceDisk> disks = fileDisks(xml);
    if (disks.isEmpty())
        return fail(error, QStringLiteral("该虚拟机没有可导出的本地磁盘"));

    struct ExportPlan {
        SourceDisk disk;
        qint64 allocation = 0;
    };
    QVector<ExportPlan> plans;
    QVector<qint64> allocations;
    for (const SourceDisk &disk : disks) {
        VolGuard volume{virStorageVolLookupByPath(conn.conn, disk.path.toUtf8().constData())};
        if (!volume.vol)
            return fail(error, QStringLiteral("无法读取磁盘卷：%1").arg(disk.path));
        virStorageVolInfo info;
        qint64 allocation = 0;
        if (virStorageVolGetInfo(volume.vol, &info) == 0)
            allocation = qint64(info.allocation);
        if (allocation <= 0)
            allocation = QFileInfo(disk.path).size();
        if (allocation <= 0)
            return fail(error, QStringLiteral("无法获取磁盘大小：%1").arg(disk.path));

        ExportPlan plan;
        plan.disk = disk;
        plan.allocation = allocation;
        plans.append(plan);
        allocations.append(allocation);
    }

    const qint64 required = exportlogic::requiredBytes(allocations);
    const qint64 available = QStorageInfo(dest).bytesAvailable();
    if (!exportlogic::hasEnoughSpace(available, required)) {
        return fail(error,
                    QStringLiteral("目标目录空间不足：需要约 %1 GiB，可用 %2 GiB")
                        .arg(required / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2)
                        .arg(available / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2));
    }

    QStringList existing = QDir(dest).entryList(QDir::Files);
    QStringList written;
    QStringList exportedNames;
    const auto cancelledNow = [&cancelled] { return cancelled && cancelled(); };
    const auto cleanup = [&written] {
        for (const QString &path : exportlogic::cleanupTargets(false, written))
            QFile::remove(path);
    };
    const auto failWithCleanup = [&cleanup, error](const QString &message) {
        cleanup();
        return fail(error, message);
    };

    if (progress)
        progress(0, QStringLiteral("正在准备备份导出…"));

    for (int i = 0; i < plans.size(); ++i) {
        const ExportPlan &plan = plans.at(i);
        const QString fileName = exportlogic::exportFileName(domainName, i + 1, existing);
        existing << fileName;
        const QString targetPath = QDir(dest).filePath(fileName);

        QFile target(targetPath);
        if (!target.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return failWithCleanup(QStringLiteral("无法创建备份文件：%1").arg(targetPath));
        written << targetPath;
        exportedNames << fileName;

        VolGuard source{virStorageVolLookupByPath(conn.conn, plan.disk.path.toUtf8().constData())};
        if (!source.vol) {
            target.close();
            return failWithCleanup(QStringLiteral("无法读取磁盘卷：%1").arg(plan.disk.path));
        }

        virStreamPtr stream = virStreamNew(conn.conn, 0);
        if (!stream) {
            target.close();
            return failWithCleanup(libvirtdata::lastErrorText());
        }
        if (virStorageVolDownload(source.vol, stream, 0, 0, 0) < 0) {
            const QString detail = libvirtdata::lastErrorText();
            virStreamFree(stream);
            target.close();
            return failWithCleanup(QStringLiteral("读取磁盘卷失败：%1").arg(detail));
        }

        QByteArray buffer(4 * 1024 * 1024, 0);
        qint64 downloaded = 0;
        for (;;) {
            if (cancelledNow()) {
                virStreamAbort(stream);
                virStreamFree(stream);
                target.close();
                return failWithCleanup(QStringLiteral("已取消"));
            }
            const int got = virStreamRecv(stream, buffer.data(), size_t(buffer.size()));
            if (got < 0) {
                const QString detail = libvirtdata::lastErrorText();
                virStreamAbort(stream);
                virStreamFree(stream);
                target.close();
                return failWithCleanup(QStringLiteral("读取磁盘卷失败：%1").arg(detail));
            }
            if (got == 0)
                break;
            if (target.write(buffer.constData(), got) != got) {
                virStreamAbort(stream);
                virStreamFree(stream);
                target.close();
                return failWithCleanup(QStringLiteral("写入备份文件失败：%1").arg(targetPath));
            }
            downloaded += got;
            if (progress) {
                const int perDisk =
                    int(qMin<qint64>(99, 99 * downloaded / qMax<qint64>(1, plan.allocation)));
                progress((i * 100 + perDisk) / plans.size(),
                         QStringLiteral("正在导出磁盘 %1/%2…").arg(i + 1).arg(plans.size()));
            }
        }
        if (virStreamFinish(stream) < 0) {
            const QString detail = libvirtdata::lastErrorText();
            virStreamFree(stream);
            target.close();
            return failWithCleanup(QStringLiteral("结束读取流失败：%1").arg(detail));
        }
        virStreamFree(stream);
        target.close();
        if (downloaded <= 0)
            return failWithCleanup(QStringLiteral("磁盘内容为空：%1").arg(plan.disk.path));
    }

    QStringList diskLines;
    for (int i = 0; i < plans.size(); ++i) {
        diskLines << QStringLiteral("- %1（设备 %2，来源 %3）")
                         .arg(exportedNames.at(i),
                              plans.at(i).disk.dev.isEmpty() ? QStringLiteral("-")
                                                             : plans.at(i).disk.dev,
                              plans.at(i).disk.path);
    }

    QString readme;
    readme += QStringLiteral("KVM 助手虚拟机备份\n");
    readme += QStringLiteral("====================\n\n");
    readme += QStringLiteral("虚拟机：%1\n").arg(domainName);
    readme += QStringLiteral("导出时间：%1\n\n")
                  .arg(QDateTime::currentDateTime().toString(Qt::ISODate));
    readme += QStringLiteral("磁盘文件：\n%1\n\n").arg(diskLines.join(QLatin1Char('\n')));
    readme += QStringLiteral("恢复步骤：\n");
    readme += QStringLiteral("1. 将磁盘文件复制回目标主机存储池目录，确保 qemu 用户可读写。\n");
    readme += QStringLiteral("2. 按实际路径修改 domain.xml 中 <disk> 的 <source file=\"…\">。\n");
    readme += QStringLiteral("3. 执行：virsh define domain.xml\n");
    readme += QStringLiteral("4. 启动虚拟机：virsh start %1\n\n").arg(domainName);
    readme += QStringLiteral("固件说明：\n");
    if (isUefiXml(xml)) {
        readme += QStringLiteral(
            "原虚拟机使用 UEFI（pflash）。nvram 变量文件（/var/lib/libvirt/qemu/nvram/"
            "<uuid>_VARS.fd）不在本次备份内；恢复时请复制原 nvram 文件到目标主机相同路径，"
            "或在 domain.xml 中使用新的 nvram 路径由 libvirt 生成（可能丢失原启动项）。\n");
    } else {
        readme += QStringLiteral("原虚拟机使用 BIOS，无需额外固件文件。\n");
    }
    readme += QStringLiteral(
        "\n注意：备份为关机态磁盘原始内容（qcow2 保留内部快照）；网络、直通设备等"
        "需按目标主机环境调整。\n");

    const auto writeText = [](const QString &path, const QString &text) {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return false;
        return file.write(text.toUtf8()) >= 0;
    };

    const QString xmlPath = QDir(dest).filePath(QStringLiteral("domain.xml"));
    if (!writeText(xmlPath, xml))
        return failWithCleanup(QStringLiteral("写入 domain.xml 失败：%1").arg(xmlPath));
    written << xmlPath;

    const QString readmePath = QDir(dest).filePath(QStringLiteral("README.txt"));
    if (!writeText(readmePath, readme))
        return failWithCleanup(QStringLiteral("写入 README.txt 失败：%1").arg(readmePath));

    if (progress)
        progress(100, QStringLiteral("备份导出完成"));
    return true;
}

bool importDomainBackup(const QString &backupDir, const QString &newName,
                        const QString &targetPoolName, const ProgressCallback &progress,
                        const CancelCheck &cancelled, QString *error)
{
    const importlogic::BackupInfo backup = importlogic::inspectBackupDir(backupDir);
    if (!backup.ok)
        return fail(error, backup.error);

    const QString trimmedName = newName.trimmed();
    const QString nameProblem = domaincopy::nameError(trimmedName, QStringList());
    if (!nameProblem.isEmpty())
        return fail(error, nameProblem);

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    virResetLastError();
    DomainGuard existing{lookup(conn.conn, trimmedName, nullptr)};
    if (existing.domain)
        return fail(error, QStringLiteral("虚拟机名称已存在：%1").arg(trimmedName));
    virResetLastError();

    PoolGuard target{virStoragePoolLookupByName(conn.conn, targetPoolName.toUtf8().constData())};
    if (!target.pool)
        return fail(error, QStringLiteral("存储池不存在：%1").arg(targetPoolName));
    if (virStoragePoolIsActive(target.pool) != 1 && virStoragePoolCreate(target.pool, 0) < 0)
        return fail(error, QStringLiteral("无法启动目标池：%1").arg(libvirtdata::lastErrorText()));
    virStoragePoolRefresh(target.pool, 0);

    qint64 requiredBytes = 0;
    for (const importlogic::DiskMapping &disk : backup.disks)
        requiredBytes += QFileInfo(disk.filePath).size();

    virStoragePoolInfo poolInfo;
    if (virStoragePoolGetInfo(target.pool, &poolInfo) < 0)
        return fail(error, libvirtdata::lastErrorText());
    const QString spaceProblem =
        importlogic::spaceError(qint64(poolInfo.available), requiredBytes);
    if (!spaceProblem.isEmpty())
        return fail(error, spaceProblem);

    QStringList existingVolumes;
    virStorageVolPtr *volumes = nullptr;
    const int count = virStoragePoolListAllVolumes(target.pool, &volumes, 0);
    if (count >= 0) {
        for (int i = 0; i < count; ++i) {
            if (!volumes[i])
                continue;
            if (const char *name = virStorageVolGetName(volumes[i]))
                existingVolumes << QString::fromUtf8(name);
            virStorageVolFree(volumes[i]);
        }
        free(volumes);
    } else {
        virResetLastError();
    }

    QHash<QString, QString> pathMap;
    QStringList newPaths;
    const auto cleanupVolumes = [&] {
        for (const QString &path : newPaths)
            deleteVolumeByPath(conn.conn, path, nullptr);
    };
    const auto failWithCleanup = [&](const QString &message) {
        cleanupVolumes();
        return fail(error, message);
    };
    const auto cancelledNow = [&cancelled] { return cancelled && cancelled(); };

    if (progress)
        progress(0, QStringLiteral("正在准备导入恢复…"));

    for (int i = 0; i < backup.disks.size(); ++i) {
        const importlogic::DiskMapping &disk = backup.disks.at(i);
        const QString fileName = importlogic::volumeName(trimmedName, i + 1, existingVolumes);
        existingVolumes << fileName;

        const qint64 fileSize = QFileInfo(disk.filePath).size();
        if (fileSize <= 0)
            return failWithCleanup(QStringLiteral("备份磁盘为空：%1").arg(disk.filePath));
        const qint64 virtualSize = importlogic::qcow2VirtualSize(disk.filePath);
        const bool qcow2 = virtualSize > 0;
        const qint64 capacity = qcow2 ? virtualSize : fileSize;

        VolGuard volume{createVolume(target.pool, fileName, capacity, "bytes",
                                     qcow2 ? "qcow2" : "raw", error)};
        if (!volume.vol)
            return failWithCleanup(error ? *error : QStringLiteral("创建目标卷失败"));

        char *path = virStorageVolGetPath(volume.vol);
        if (!path)
            return failWithCleanup(libvirtdata::lastErrorText());
        const QString newPath = QString::fromUtf8(path);
        free(path);
        newPaths << newPath;

        QFile source(disk.filePath);
        if (!source.open(QIODevice::ReadOnly))
            return failWithCleanup(QStringLiteral("无法读取备份磁盘：%1").arg(disk.filePath));

        virStreamPtr stream = virStreamNew(conn.conn, 0);
        if (!stream)
            return failWithCleanup(libvirtdata::lastErrorText());
        if (virStorageVolUpload(volume.vol, stream, 0,
                                static_cast<unsigned long long>(fileSize), 0)
            < 0) {
            const QString detail = libvirtdata::lastErrorText();
            virStreamFree(stream);
            return failWithCleanup(QStringLiteral("写入目标卷失败：%1").arg(detail));
        }

        qint64 sent = 0;
        while (!source.atEnd()) {
            if (cancelledNow()) {
                virStreamAbort(stream);
                virStreamFree(stream);
                return failWithCleanup(QStringLiteral("已取消"));
            }
            const QByteArray chunk = source.read(4 * 1024 * 1024);
            if (chunk.isEmpty())
                break;
            if (virStreamSend(stream, chunk.constData(), size_t(chunk.size())) < 0) {
                const QString detail = libvirtdata::lastErrorText();
                virStreamAbort(stream);
                virStreamFree(stream);
                return failWithCleanup(QStringLiteral("写入目标卷失败：%1").arg(detail));
            }
            sent += chunk.size();
            if (progress) {
                const int perDisk =
                    int(qMin<qint64>(99, 99 * sent / qMax<qint64>(1, fileSize)));
                progress((i * 100 + perDisk) / backup.disks.size(),
                         QStringLiteral("正在导入磁盘 %1/%2…")
                             .arg(i + 1).arg(backup.disks.size()));
            }
        }
        if (virStreamFinish(stream) < 0) {
            const QString detail = libvirtdata::lastErrorText();
            virStreamFree(stream);
            return failWithCleanup(QStringLiteral("结束写入流失败：%1").arg(detail));
        }
        virStreamFree(stream);
        pathMap.insert(disk.sourcePath, newPath);
    }

    QString rewriteError;
    const QString newXml =
        domaincopy::rewriteForClone(backup.xml, trimmedName, domaincopy::newUuid(), pathMap,
                                    QRandomGenerator::global()->generate(), &rewriteError);
    if (newXml.isEmpty())
        return failWithCleanup(rewriteError);

    virResetLastError();
    virDomainPtr defined = virDomainDefineXML(conn.conn, newXml.toUtf8().constData());
    if (!defined) {
        const QString detail = libvirtdata::lastErrorText();
        return failWithCleanup(QStringLiteral("定义恢复的虚拟机失败：%1").arg(detail));
    }
    virDomainFree(defined);
    virStoragePoolRefresh(target.pool, 0);

    if (progress)
        progress(100, QStringLiteral("导入恢复完成"));
    return true;
}

bool setVideoModel(const QString &domainName, const QString &model, QString *error)
{
    const QString problem = vmconfiglogic::videoModelError(model);
    if (!problem.isEmpty())
        return fail(error, problem);

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    const QString xml = domainXml(domain.domain, VIR_DOMAIN_XML_INACTIVE);
    QDomDocument doc;
    if (!doc.setContent(xml))
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));

    QDomElement devices = doc.documentElement().firstChildElement(QStringLiteral("devices"));
    if (devices.isNull())
        return fail(error, QStringLiteral("虚拟机 XML 缺少 devices 配置"));

    QDomElement video = devices.firstChildElement(QStringLiteral("video"));
    if (video.isNull()) {
        video = doc.createElement(QStringLiteral("video"));
        devices.appendChild(video);
    }
    QDomElement modelElement = video.firstChildElement(QStringLiteral("model"));
    if (modelElement.isNull()) {
        modelElement = doc.createElement(QStringLiteral("model"));
        video.appendChild(modelElement);
    }

    // 只保留所有显卡型号通用的属性；qxl 专有的 ram/vgamem/vram64 会让 libvirt
    // 拒绝改写成其它型号（"不支持的配置：ram 属性仅支持视频类型 qxl"），
    // 保存静默失败，重开配置页仍读到旧型号。
    const QString previousType = modelElement.attribute(QStringLiteral("type"));
    modelElement.setAttribute(QStringLiteral("type"), model);
    for (const QString &attr : {QStringLiteral("ram"), QStringLiteral("vgamem"),
                                QStringLiteral("vram64")}) {
        if (modelElement.hasAttribute(attr))
            modelElement.removeAttribute(attr);
    }
    // 切回 qxl 时补回 QXL 默认显存配置；其它型号保留通用属性 heads/primary/vram。
    if (model == QLatin1String("qxl")) {
        modelElement.setAttribute(QStringLiteral("ram"), QStringLiteral("65536"));
        modelElement.setAttribute(QStringLiteral("vgamem"), QStringLiteral("16384"));
        modelElement.setAttribute(QStringLiteral("vram"), QStringLiteral("65536"));
        modelElement.setAttribute(QStringLiteral("vram64"), QStringLiteral("65536"));
    } else if (previousType == QLatin1String("qxl")) {
        // vmvga/virtio 接受 vram，但 QXL 的 64 MiB 偏大，回落为 libvirt 常用值。
        modelElement.removeAttribute(QStringLiteral("vram"));
    }

    virResetLastError();
    virDomainPtr redefined = virDomainDefineXML(conn.conn, doc.toString(4).toUtf8().constData());
    if (!redefined)
        return fail(error, QStringLiteral("保存显卡配置失败：%1")
                               .arg(libvirtdata::lastErrorText()));
    virDomainFree(redefined);
    return true;
}

bool addDisk(const QString &domainName, const QString &poolName, int sizeGiB, QString *error)
{
    if (sizeGiB <= 0)
        return fail(error, QStringLiteral("磁盘容量必须大于 0"));

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    const QString xml = domainXml(domain.domain, VIR_DOMAIN_XML_INACTIVE);
    QDomDocument doc;
    if (!doc.setContent(xml))
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));

    QStringList targets;
    const QDomNodeList disks = doc.elementsByTagName(QStringLiteral("disk"));
    for (int i = 0; i < disks.size(); ++i) {
        const QDomElement disk = disks.at(i).toElement();
        const QString target =
            disk.firstChildElement(QStringLiteral("target")).attribute(QStringLiteral("dev"));
        if (!target.isEmpty())
            targets << target;
    }
    const QString device = vmconfiglogic::nextDiskTarget(targets);
    if (device.isEmpty())
        return fail(error, QStringLiteral("没有可用的磁盘设备名（vda~vdz 已占满）"));

    PoolGuard pool{virStoragePoolLookupByName(conn.conn, poolName.toUtf8().constData())};
    if (!pool.pool)
        return fail(error, QStringLiteral("存储池不存在：%1").arg(poolName));
    if (virStoragePoolIsActive(pool.pool) != 1 && virStoragePoolCreate(pool.pool, 0) < 0)
        return fail(error, QStringLiteral("无法启动存储池：%1").arg(libvirtdata::lastErrorText()));
    virStoragePoolRefresh(pool.pool, 0);

    virStoragePoolInfo poolInfo;
    if (virStoragePoolGetInfo(pool.pool, &poolInfo) == 0) {
        const unsigned long long needed = static_cast<unsigned long long>(sizeGiB) * 1024 * 1024 * 1024;
        if (poolInfo.available > 0 && needed > poolInfo.available)
            return fail(error, QStringLiteral("存储池空间不足：需要 %1 GiB，可用 %2 GiB")
                                   .arg(sizeGiB)
                                   .arg(poolInfo.available / (1024ULL * 1024 * 1024)));
    }

    QStringList existingNames;
    virStorageVolPtr *volumes = nullptr;
    const int count = virStoragePoolListAllVolumes(pool.pool, &volumes, 0);
    if (count < 0) {
        virResetLastError();
    } else {
        for (int i = 0; i < count; ++i) {
            if (!volumes[i])
                continue;
            if (const char *name = virStorageVolGetName(volumes[i]))
                existingNames << QString::fromUtf8(name);
            virStorageVolFree(volumes[i]);
        }
        free(volumes);
    }
    const QString volumeName = vmconfiglogic::diskVolumeName(domainName, existingNames);

    VolGuard volume{createVolume(pool.pool, volumeName, sizeGiB, "GiB", "qcow2", error)};
    if (!volume.vol)
        return false;
    char *volumePath = virStorageVolGetPath(volume.vol);
    const QString path = volumePath ? QString::fromUtf8(volumePath) : QString();
    free(volumePath);
    if (path.isEmpty()) {
        virStorageVolDelete(volume.vol, 0);
        return fail(error, libvirtdata::lastErrorText());
    }

    const QString deviceXml = QStringLiteral(
        "<disk type='file' device='disk'>"
        "<driver name='qemu' type='qcow2' discard='unmap'/>"
        "<source file='%1'/><target dev='%2' bus='virtio'/>"
        "</disk>")
        .arg(escapeXml(path), device);
    const bool active = virDomainIsActive(domain.domain) == 1;
    const unsigned int flags = active
        ? (VIR_DOMAIN_DEVICE_MODIFY_LIVE | VIR_DOMAIN_DEVICE_MODIFY_CONFIG)
        : VIR_DOMAIN_DEVICE_MODIFY_CONFIG;
    virResetLastError();
    if (virDomainAttachDeviceFlags(domain.domain, deviceXml.toUtf8().constData(), flags) < 0) {
        const QString detail = libvirtdata::lastErrorText();
        virStorageVolDelete(volume.vol, 0);
        return fail(error, QStringLiteral("挂载磁盘失败：%1").arg(detail));
    }
    virStoragePoolRefresh(pool.pool, 0);
    return true;
}

bool removeDisk(const QString &domainName, const QString &target, bool deleteVolume,
                QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    const bool active = virDomainIsActive(domain.domain) == 1;
    const QString xml = domainXml(domain.domain, active ? 0 : VIR_DOMAIN_XML_INACTIVE);
    QDomDocument doc;
    if (!doc.setContent(xml))
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));

    QDomElement diskElement;
    QString diskPath;
    const QDomNodeList disks = doc.elementsByTagName(QStringLiteral("disk"));
    for (int i = 0; i < disks.size(); ++i) {
        const QDomElement disk = disks.at(i).toElement();
        if (disk.attribute(QStringLiteral("device")) != QLatin1String("disk"))
            continue;
        if (disk.firstChildElement(QStringLiteral("target"))
                .attribute(QStringLiteral("dev")) != target) {
            continue;
        }
        diskElement = disk;
        diskPath = disk.firstChildElement(QStringLiteral("source"))
                       .attribute(QStringLiteral("file"));
        break;
    }
    if (diskElement.isNull())
        return fail(error, QStringLiteral("未找到磁盘：%1").arg(target));

    QString deviceXml;
    QTextStream stream(&deviceXml);
    diskElement.save(stream, 4);
    const unsigned int flags = active
        ? (VIR_DOMAIN_DEVICE_MODIFY_LIVE | VIR_DOMAIN_DEVICE_MODIFY_CONFIG)
        : VIR_DOMAIN_DEVICE_MODIFY_CONFIG;
    virResetLastError();
    if (virDomainDetachDeviceFlags(domain.domain, deviceXml.toUtf8().constData(), flags) < 0)
        return fail(error, QStringLiteral("移除磁盘失败：%1").arg(libvirtdata::lastErrorText()));

    if (deleteVolume && !diskPath.isEmpty()) {
        QStringList failures;
        deleteVolumeByPath(conn.conn, diskPath, &failures);
        if (!failures.isEmpty()) {
            return fail(error, QStringLiteral("磁盘已移除，但卷删除失败：%1")
                                   .arg(failures.join(QStringLiteral("；"))));
        }
    }
    return true;
}

bool ejectMedia(const QString &domainName, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    const bool active = virDomainIsActive(domain.domain) == 1;
    const QString xml = domainXml(domain.domain, active ? 0 : VIR_DOMAIN_XML_INACTIVE);
    QDomDocument doc;
    if (!doc.setContent(xml))
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));

    QDomElement cdrom;
    const QDomNodeList disks = doc.elementsByTagName(QStringLiteral("disk"));
    for (int i = 0; i < disks.size(); ++i) {
        const QDomElement disk = disks.at(i).toElement();
        if (disk.attribute(QStringLiteral("device")) == QLatin1String("cdrom")) {
            cdrom = disk;
            break;
        }
    }
    if (cdrom.isNull())
        return fail(error, QStringLiteral("该虚拟机没有光驱"));

    const QDomElement source = cdrom.firstChildElement(QStringLiteral("source"));
    if (!source.isNull())
        cdrom.removeChild(source);

    QString deviceXml;
    QTextStream stream(&deviceXml);
    cdrom.save(stream, 4);
    const unsigned int flags = active
        ? (VIR_DOMAIN_DEVICE_MODIFY_LIVE | VIR_DOMAIN_DEVICE_MODIFY_CONFIG)
        : VIR_DOMAIN_DEVICE_MODIFY_CONFIG;
    virResetLastError();
    if (virDomainUpdateDeviceFlags(domain.domain, deviceXml.toUtf8().constData(), flags) < 0)
        return fail(error, QStringLiteral("弹出光驱失败：%1")
                               .arg(libvirtdata::lastErrorText()));
    return true;
}

bool probeSnapshot(const QString &domainName, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    if (virDomainIsActive(domain.domain) == 1)
        return fail(error, QStringLiteral("请先关机再检测快照能力"));

    const QString name =
        QStringLiteral("probe-%1").arg(QDateTime::currentSecsSinceEpoch());
    const QByteArray xml =
        snapshotlogic::snapshotXml(name, QStringLiteral("能力探测临时快照"), false).toUtf8();
    virResetLastError();
    virDomainSnapshotPtr snapshot =
        virDomainSnapshotCreateXML(domain.domain, xml.constData(), 0);
    if (!snapshot)
        return fail(error, libvirtdata::lastErrorText());

    virResetLastError();
    const int rc = virDomainSnapshotDelete(snapshot, 0);
    virDomainSnapshotFree(snapshot);
    if (rc < 0)
        return fail(error, QStringLiteral("探测快照删除失败：%1")
                               .arg(libvirtdata::lastErrorText()));
    return true;
}

bool ensureDefaultNetwork(QString *error, QString *note)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    return ensureNatNetworkOn(conn.conn, error, note);
}

bool ensureDefaultPool(QString *error)
{
    const QString path = QStringLiteral("/var/lib/libvirt/images");
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;

    virResetLastError();
    virStoragePoolPtr pool = virStoragePoolLookupByName(conn.conn, "default");
    if (!pool) {
        if (!QDir().mkpath(path))
            return fail(error, QStringLiteral("无法创建默认存储目录：%1").arg(path));
        const QString xml = QStringLiteral(
            "<pool type='dir'><name>default</name><target><path>%1</path></target></pool>")
            .arg(escapeXml(path));
        pool = virStoragePoolDefineXML(conn.conn, xml.toUtf8().constData(), 0);
        if (!pool)
            return fail(error, QStringLiteral("定义默认存储池失败：%1")
                                    .arg(libvirtdata::lastErrorText()));
        virStoragePoolBuild(pool, 0);   // 目录已存在时会报错，忽略并继续 Create
        virResetLastError();
    }
    if (virStoragePoolIsActive(pool) != 1) {
        virResetLastError();
        if (virStoragePoolCreate(pool, 0) < 0) {
            const QString detail = libvirtdata::lastErrorText();
            virStoragePoolFree(pool);
            return fail(error, QStringLiteral("启动默认存储池失败：%1").arg(detail));
        }
    }
    virStoragePoolSetAutostart(pool, 1);
    virStoragePoolFree(pool);
    return true;
}

bool connectNat(const QString &domainName, QString *error, QString *note)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    // default 缺失时自动定义/启动（不再要求用户先去跑环境安装），已存在则确保活动并自启。
    if (!ensureNatNetworkOn(conn.conn, error, nullptr))
        return false;

    const QString xml = domainXml(domain.domain, VIR_DOMAIN_XML_INACTIVE);
    QDomDocument doc;
    if (!doc.setContent(xml))
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));

    const QDomNodeList interfaces = doc.elementsByTagName(QStringLiteral("interface"));
    for (int i = 0; i < interfaces.size(); ++i) {
        const QDomElement interface = interfaces.at(i).toElement();
        const QDomElement source = interface.firstChildElement(QStringLiteral("source"));
        if (source.attribute(QStringLiteral("network")) == QLatin1String("default"))
            return true;   // 已接入 NAT
    }

    // 新网卡型号沿用该 VM 已有网卡（按 guest OS 匹配），无既有网卡时用 virtio。
    QString buildError;
    const QString deviceXml =
        vmconfiglogic::nicXml(nicModelForDomain(doc), QString(), QStringLiteral("default"),
                              &buildError);
    if (deviceXml.isEmpty())
        return fail(error, buildError);

    return attachNicDevice(domain.domain, deviceXml, QStringLiteral("接入 NAT 失败：%1"),
                           error, note);
}

bool ensureHostOnlyNetwork(QString *error, QString *note)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    return ensureHostOnlyNetworkOn(conn.conn, error, note);
}

bool connectHostOnly(const QString &domainName, QString *error, QString *note)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    if (!ensureHostOnlyNetworkOn(conn.conn, error, nullptr))
        return false;

    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    const QString xml = domainXml(domain.domain, VIR_DOMAIN_XML_INACTIVE);
    QDomDocument doc;
    if (!doc.setContent(xml))
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));

    const QString networkName = QStringLiteral("hostonly0");
    const QDomNodeList interfaces = doc.elementsByTagName(QStringLiteral("interface"));
    for (int i = 0; i < interfaces.size(); ++i) {
        const QDomElement interface = interfaces.at(i).toElement();
        const QDomElement source = interface.firstChildElement(QStringLiteral("source"));
        if (source.attribute(QStringLiteral("network")) == networkName)
            return true;   // 已接入仅主机网络
    }

    QString buildError;
    const QString deviceXml =
        vmconfiglogic::nicXml(nicModelForDomain(doc), QString(), networkName, &buildError);
    if (deviceXml.isEmpty())
        return fail(error, buildError);

    return attachNicDevice(domain.domain, deviceXml,
                           QStringLiteral("接入仅主机网络失败：%1"), error, note);
}

// 修改指定 MAC 网卡的连接方式（<source network>），而非新增网卡。
// 关机态：直接以修改后的 inactive XML 重定义域，下次开机生效。
// 运行态：先持久化配置，再尝试同 MAC「热摘 + 热挂」让 guest 立即重新 DHCP；
//         热摘/热挂失败则保留已写入的配置并回滚运行态，提示下次开机生效。
bool setNicNetwork(const QString &domainName, const QString &mac, const QString &network,
                   QString *error, QString *note)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    const QString target = network.trimmed();
    if (target.isEmpty())
        return fail(error, QStringLiteral("连接方式不能为空。"));

    // 目标网络缺失/未激活时先确保就绪（default/hostonly0 自动创建）。
    if (!ensureNetworkReadyOn(conn.conn, target, error, nullptr))
        return false;

    const QString xml = domainXml(domain.domain, VIR_DOMAIN_XML_INACTIVE);
    QDomDocument doc;
    if (!doc.setContent(xml))
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));

    QDomElement targetNic;
    const QDomNodeList interfaces = doc.elementsByTagName(QStringLiteral("interface"));
    for (int i = 0; i < interfaces.size(); ++i) {
        const QDomElement iface = interfaces.at(i).toElement();
        const QDomElement macEl = iface.firstChildElement(QStringLiteral("mac"));
        if (macEl.attribute(QStringLiteral("address"))
            .compare(mac, Qt::CaseInsensitive) == 0) {
            targetNic = iface;
            break;
        }
    }
    if (targetNic.isNull())
        return fail(error, QStringLiteral("未找到网卡：%1").arg(mac));

    QDomElement source = targetNic.firstChildElement(QStringLiteral("source"));
    const QString oldNetwork = source.attribute(QStringLiteral("network"));
    if (oldNetwork == target)
        return true;   // 幂等：已是目标连接方式

    // 记录原始设备 XML，供运行中热替换失败时回滚。
    QString oldDeviceXml;
    QTextStream oldStream(&oldDeviceXml);
    targetNic.save(oldStream, 4);

    // 改写连接方式：统一为 type='network' + <source network='...'>。
    targetNic.setAttribute(QStringLiteral("type"), QStringLiteral("network"));
    if (source.isNull()) {
        source = doc.createElement(QStringLiteral("source"));
        targetNic.insertBefore(source, targetNic.firstChildElement(QStringLiteral("mac")));
    }
    const QDomNamedNodeMap attrs = source.attributes();
    for (int i = attrs.size() - 1; i >= 0; --i)
        source.removeAttribute(attrs.item(i).toAttr().name());
    source.setAttribute(QStringLiteral("network"), target);

    QString newDeviceXml;
    QTextStream newStream(&newDeviceXml);
    targetNic.save(newStream, 4);

    // 1) 持久化配置（inactive XML 重定义），对所有状态都可靠。
    virResetLastError();
    virDomainPtr redefined = virDomainDefineXML(conn.conn, doc.toString(4).toUtf8().constData());
    if (!redefined)
        return fail(error, QStringLiteral("修改网卡连接方式失败：%1")
                               .arg(libvirtdata::lastErrorText()));
    virDomainFree(redefined);

    const bool active = virDomainIsActive(domain.domain) == 1;
    if (!active) {
        if (note)
            *note = QStringLiteral("已切换网卡连接方式，开机后生效。");
        return true;
    }

    // 2) 运行态：同 MAC 热摘 + 热挂，让 guest 立即重新获取新网段地址。
    virResetLastError();
    if (virDomainDetachDeviceFlags(domain.domain, oldDeviceXml.toUtf8().constData(),
                                   VIR_DOMAIN_DEVICE_MODIFY_LIVE) < 0) {
        if (note)
            *note = QStringLiteral("已切换网卡连接方式；运行中无法热替换，下次开机后生效。");
        return true;
    }
    virResetLastError();
    if (virDomainAttachDeviceFlags(domain.domain, newDeviceXml.toUtf8().constData(),
                                   VIR_DOMAIN_DEVICE_MODIFY_LIVE) == 0) {
        if (note)
            *note = QStringLiteral("已切换网卡连接方式，立即生效。");
        return true;
    }
    // 热挂失败：尽量把原网卡挂回运行态，避免运行中丢网卡；配置已持久化，下次开机生效。
    virResetLastError();
    virDomainAttachDeviceFlags(domain.domain, oldDeviceXml.toUtf8().constData(),
                               VIR_DOMAIN_DEVICE_MODIFY_LIVE);
    if (note)
        *note = QStringLiteral("已切换网卡连接方式；运行中热替换失败，下次开机后生效。");
    return true;
}

CreateResult createDomain(const CreatePlan &plan, const ProgressCallback &progress)
{
    CreateResult result;
    const auto report = [&progress](int percent, const QString &message) {
        if (progress)
            progress(percent, message);
    };

    ConnectionGuard conn;
    if (!openRw(conn, &result.error))
        return result;

    report(5, QStringLiteral("正在准备存储位置…"));
    PoolGuard pool{ensurePool(conn.conn, plan, &result.error)};
    if (!pool.pool)
        return result;

    xmlbuilder::DomainSpec spec = plan.spec;
    spec.diskSizeGiB = plan.diskSizeGiB;

    if (spec.diskPath.isEmpty()) {
        report(10, QStringLiteral("正在创建磁盘…"));
        const QString volumeName = plan.volumeName.isEmpty()
            ? spec.name + QStringLiteral(".qcow2")
            : plan.volumeName;
        VolGuard disk{createVolume(pool.pool, volumeName, plan.diskSizeGiB,
                                   "GiB", "qcow2", &result.error)};
        if (!disk.vol)
            return result;
        char *path = virStorageVolGetPath(disk.vol);
        spec.diskPath = path ? QString::fromUtf8(path) : QString();
        result.volumePath = spec.diskPath;
        free(path);
    } else {
        result.volumePath = spec.diskPath;
    }

    if (plan.importIso) {
        if (spec.isoPath.isEmpty()) {
            result.error = QStringLiteral("需要导入 ISO，但未选择安装镜像");
            return result;
        }
        const QFileInfo isoInfo(spec.isoPath);
        if (!isoInfo.isFile() || isoInfo.size() <= 0) {
            result.error = QStringLiteral("ISO 文件不存在或为空：%1").arg(spec.isoPath);
            return result;
        }
        report(20, QStringLiteral("正在导入安装镜像…"));
        const QString isoName = spec.name + QStringLiteral("-install.iso");
        VolGuard iso{createVolume(pool.pool, isoName, isoInfo.size(), "bytes", "raw",
                                  &result.error)};
        if (!iso.vol)
            return result;
        if (!uploadIso(conn.conn, iso.vol, spec.isoPath, isoInfo.size(), progress,
                       CancelCheck(), &result.error)) {
            virStorageVolDelete(iso.vol, 0);
            return result;
        }
        char *path = virStorageVolGetPath(iso.vol);
        spec.isoPath = path ? QString::fromUtf8(path) : QString();
        result.importedIsoPath = spec.isoPath;
        free(path);
    }

    report(85, QStringLiteral("正在定义虚拟机…"));
    const xmlbuilder::BuildResult built = xmlbuilder::build(spec);
    if (!built.ok) {
        result.error = built.errors.join(QStringLiteral("；"));
        return result;
    }

    DomainGuard domain{virDomainDefineXML(conn.conn, built.xml.toUtf8().constData())};
    if (!domain.domain) {
        result.error = QStringLiteral("定义虚拟机失败：%1").arg(libvirtdata::lastErrorText());
        return result;
    }
    result.domainName = spec.name;

    if (plan.start) {
        report(95, QStringLiteral("正在启动虚拟机…"));
        // 启动前确保 VM 引用的虚拟网络（默认 default NAT）已定义、活动并自启，
        // 避免新建虚拟机首次启动后「能开机但无法上网」。
        QString networkError;
        if (!ensureNetworkReadyOn(conn.conn, spec.network, &networkError, nullptr)) {
            result.error = QStringLiteral("虚拟机已定义但启动失败：%1").arg(networkError);
            return result;
        }
        virResetLastError();
        if (virDomainCreate(domain.domain) < 0) {
            result.error = QStringLiteral("虚拟机已定义但启动失败：%1")
                               .arg(libvirtdata::lastErrorText());
            return result;
        }
    }

    report(100, QStringLiteral("创建完成"));
    result.ok = true;
    return result;
}

} // namespace libvirtwrite
