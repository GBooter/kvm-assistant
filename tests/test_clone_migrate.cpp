#include "base/libvirtreader.h"
#include "base/libvirtwriter.h"

#include <libvirt/libvirt.h>
#include <libvirt/virterror.h>

#include <QCoreApplication>
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

namespace {

constexpr char DOMAIN[] = "m3-test-src";
constexpr char CLONE[] = "m3-test-clone";
constexpr char CANCEL_CLONE[] = "m3-test-cancel";
constexpr char POOL_A[] = "m3-test-pool-a";
constexpr char POOL_B[] = "m3-test-pool-b";
constexpr char SOURCE_MAC[] = "52:54:00:aa:bb:cc";

int failures = 0;
int checks = 0;

void check(bool ok, const char *what)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what);
    }
}

void quietError(void *, virErrorPtr)
{
}

QString dirA()
{
    return QStringLiteral("/tmp/kvm-assistant-m3-copy-a");
}

QString dirB()
{
    return QStringLiteral("/tmp/kvm-assistant-m3-copy-b");
}

QString xmlEscape(const QString &value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    escaped.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    escaped.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    escaped.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
    return escaped;
}

void sleepMs(int ms)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

bool waitActive(const char *name, bool active, int timeoutMs)
{
    virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
    if (!conn)
        return false;
    bool matched = false;
    for (int waited = 0; waited <= timeoutMs; waited += 200) {
        virDomainPtr domain = virDomainLookupByName(conn, name);
        if (domain) {
            const int isActive = virDomainIsActive(domain);
            virDomainFree(domain);
            if ((isActive == 1) == active) {
                matched = true;
                break;
            }
        }
        sleepMs(200);
    }
    virConnectClose(conn);
    return matched;
}

void cleanupAll()
{
    virConnectPtr conn = virConnectOpen("qemu:///system");
    if (conn) {
        for (const char *name : {DOMAIN, CLONE, CANCEL_CLONE}) {
            virDomainPtr domain = virDomainLookupByName(conn, name);
            if (!domain)
                continue;
            if (virDomainIsActive(domain) == 1)
                virDomainDestroy(domain);

            virDomainSnapshotPtr *snapshots = nullptr;
            const int count = virDomainListAllSnapshots(domain, &snapshots, 0);
            for (int i = 0; i < count; ++i) {
                if (!snapshots[i])
                    continue;
                virDomainSnapshotDelete(snapshots[i], VIR_DOMAIN_SNAPSHOT_DELETE_CHILDREN);
                virDomainSnapshotFree(snapshots[i]);
            }
            if (count > 0)
                free(snapshots);

            virDomainUndefineFlags(domain, VIR_DOMAIN_UNDEFINE_MANAGED_SAVE);
            virDomainFree(domain);
        }

        for (const char *name : {POOL_A, POOL_B}) {
            virStoragePoolPtr pool = virStoragePoolLookupByName(conn, name);
            if (!pool)
                continue;
            if (virStoragePoolIsActive(pool) == 1) {
                virStoragePoolRefresh(pool, 0);
                virStorageVolPtr *volumes = nullptr;
                const int count = virStoragePoolListAllVolumes(pool, &volumes, 0);
                for (int i = 0; i < count; ++i) {
                    if (!volumes[i])
                        continue;
                    virStorageVolDelete(volumes[i], 0);
                    virStorageVolFree(volumes[i]);
                }
                if (count > 0)
                    free(volumes);
                virStoragePoolDestroy(pool);
            }
            virStoragePoolUndefine(pool);
            virStoragePoolFree(pool);
        }
        virConnectClose(conn);
    }
    QDir(dirA()).removeRecursively();
    QDir(dirB()).removeRecursively();
}

bool createVolume(virConnectPtr conn, const char *poolName, const char *volumeName,
                  const char *sizeMiB, QString *path, QString *error)
{
    virStoragePoolPtr pool = virStoragePoolLookupByName(conn, poolName);
    if (!pool) {
        *error = libvirtdata::lastErrorText();
        return false;
    }
    const QString xml = QStringLiteral(
        "<volume><name>%1</name><capacity unit='MiB'>%2</capacity>"
        "<target><format type='qcow2'/></target>"
        "<permissions><mode>0660</mode><owner>64055</owner><group>64055</group></permissions>"
        "</volume>")
        .arg(QLatin1String(volumeName), QLatin1String(sizeMiB));
    virStorageVolPtr volume = virStorageVolCreateXML(pool, xml.toUtf8().constData(), 0);
    if (!volume) {
        *error = libvirtdata::lastErrorText();
        virStoragePoolFree(pool);
        return false;
    }
    char *volPath = virStorageVolGetPath(volume);
    *path = QString::fromUtf8(volPath);
    free(volPath);
    virStorageVolFree(volume);
    virStoragePoolFree(pool);
    return true;
}

bool setup(QString *error)
{
    cleanupAll();

    for (const QString &dir : {dirA(), dirB()}) {
        if (!QDir().mkpath(dir)) {
            *error = QStringLiteral("无法创建测试目录：%1").arg(dir);
            return false;
        }
        QFile::setPermissions(dir,
                              QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                                  | QFileDevice::WriteGroup | QFileDevice::ExeGroup
                                  | QFileDevice::ReadOther | QFileDevice::WriteOther
                                  | QFileDevice::ExeOther);
    }

    if (!libvirtwrite::defineDirectoryPool(POOL_A, dirA(), error))
        return false;
    if (!libvirtwrite::defineDirectoryPool(POOL_B, dirB(), error))
        return false;

    virConnectPtr conn = virConnectOpen("qemu:///system");
    if (!conn) {
        *error = libvirtdata::lastErrorText();
        return false;
    }

    QString rootPath;
    QString dataPath;
    bool ok = createVolume(conn, POOL_A, "root.qcow2", "256", &rootPath, error)
              && createVolume(conn, POOL_A, "data.qcow2", "128", &dataPath, error);
    if (!ok) {
        virConnectClose(conn);
        return false;
    }

    const QString xml = QStringLiteral(
        "<domain type='kvm'>"
        "<name>%1</name><memory unit='MiB'>512</memory><vcpu>1</vcpu>"
        "<os><type arch='x86_64' machine='q35'>hvm</type><boot dev='hd'/></os>"
        "<features><acpi/><apic/></features>"
        "<devices>"
        "<disk type='file' device='disk'><driver name='qemu' type='qcow2' discard='unmap'/>"
        "<source file='%2'/><target dev='vda' bus='virtio'/></disk>"
        "<disk type='file' device='disk'><driver name='qemu' type='qcow2' discard='unmap'/>"
        "<source file='%3'/><target dev='vdb' bus='virtio'/></disk>"
        "<interface type='network'><mac address='%4'/>"
        "<source network='default'/></interface>"
        "<memballoon model='virtio'/>"
        "</devices></domain>")
        .arg(QLatin1String(DOMAIN), xmlEscape(rootPath), xmlEscape(dataPath),
             QLatin1String(SOURCE_MAC));
    virDomainPtr domain = virDomainDefineXML(conn, xml.toUtf8().constData());
    virConnectClose(conn);
    if (!domain) {
        *error = libvirtdata::lastErrorText();
        return false;
    }
    virDomainFree(domain);
    return true;
}

QString domainMac(const QString &xml)
{
    QDomDocument doc;
    if (!doc.setContent(xml))
        return QString();
    const QDomNodeList macs = doc.elementsByTagName(QStringLiteral("mac"));
    if (macs.isEmpty())
        return QString();
    return macs.at(0).toElement().attribute(QStringLiteral("address"));
}

QString domainXmlOf(const char *name)
{
    virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
    if (!conn)
        return QString();
    virDomainPtr domain = virDomainLookupByName(conn, name);
    if (!domain) {
        virConnectClose(conn);
        return QString();
    }
    char *xml = virDomainGetXMLDesc(domain, VIR_DOMAIN_XML_INACTIVE);
    const QString result = QString::fromUtf8(xml);
    free(xml);
    virDomainFree(domain);
    virConnectClose(conn);
    return result;
}

bool allPathsIn(const QVector<libvirtdata::DiskInfo> &disks, const QString &dir)
{
    for (const libvirtdata::DiskInfo &disk : disks) {
        if (disk.device != QLatin1String("disk"))
            continue;
        if (!disk.path.startsWith(dir + QLatin1Char('/')))
            return false;
    }
    return true;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    virSetErrorFunc(nullptr, quietError);
    virInitialize();

    QString error;
    if (!setup(&error)) {
        std::printf("FAIL: setup: %s\n", qPrintable(error));
        cleanupAll();
        return 1;
    }

    check(libvirtwrite::createSnapshot(QLatin1String(DOMAIN), QStringLiteral("s1"),
                                       QStringLiteral("clone source"), false, &error),
          "source snapshot created");

    virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
    const libvirtdata::DomainDetail source =
        libvirtdata::readDomainDetail(conn, QLatin1String(DOMAIN), &error);
    check(error.isEmpty(), "source detail read");
    check(source.disks.size() == 2, "source has two disks");
    check(source.snapshotCount == 1, "source has one snapshot");
    check(allPathsIn(source.disks, dirA()), "source disks in pool A");
    virConnectClose(conn);

    // ---- 克隆 ----
    int progressCalls = 0;
    const auto progress = [&progressCalls](int, const QString &) { ++progressCalls; };
    check(libvirtwrite::cloneDomain(QLatin1String(DOMAIN), QLatin1String(CLONE),
                                    QLatin1String(POOL_B), progress, {}, &error),
          "clone to pool B");
    if (!error.isEmpty())
        std::printf("clone error: %s\n", qPrintable(error));
    check(progressCalls > 0, "clone progress reported");

    conn = virConnectOpenReadOnly("qemu:///system");
    const libvirtdata::DomainDetail clone =
        libvirtdata::readDomainDetail(conn, QLatin1String(CLONE), &error);
    check(error.isEmpty(), "clone detail read");
    check(clone.uuid != source.uuid, "clone uuid differs");
    check(clone.uuid.size() == 36, "clone uuid format");
    check(clone.disks.size() == 2, "clone has two disks");
    check(allPathsIn(clone.disks, dirB()), "clone disks in pool B");
    check(clone.snapshotCount == 1, "clone preserves snapshot");
    const QVector<libvirtdata::SnapshotInfo> cloneSnapshots =
        libvirtdata::readSnapshots(conn, QLatin1String(CLONE), &error);
    check(error.isEmpty() && cloneSnapshots.size() == 1
              && cloneSnapshots.first().name == QLatin1String("s1"),
          "clone snapshot s1 listed");
    virConnectClose(conn);

    const QString cloneMac = domainMac(domainXmlOf(CLONE));
    check(cloneMac != QLatin1String(SOURCE_MAC), "clone mac differs");
    check(cloneMac.count(QLatin1Char(':')) == 5, "clone mac valid shape");
    check(domainMac(domainXmlOf(DOMAIN)) == QLatin1String(SOURCE_MAC),
          "source mac unchanged");

    check(!libvirtwrite::cloneDomain(QLatin1String(DOMAIN), QLatin1String(CLONE),
                                     QLatin1String(POOL_B), progress, {}, &error),
          "clone name collision rejected");
    check(error.contains(QStringLiteral("已存在")), "collision error message");

    // 取消路径：目的卷应被清理，域不应定义。
    check(!libvirtwrite::cloneDomain(QLatin1String(DOMAIN), QLatin1String(CANCEL_CLONE),
                                     QLatin1String(POOL_B), progress, [] { return true; },
                                     &error),
          "cancelled clone rejected");
    check(error.contains(QStringLiteral("已取消")), "cancel error message");
    {
        virConnectPtr ro = virConnectOpenReadOnly("qemu:///system");
        check(virDomainLookupByName(ro, CANCEL_CLONE) == nullptr, "cancelled clone not defined");
        virResetLastError();
        virStoragePoolPtr poolB = virStoragePoolLookupByName(ro, POOL_B);
        virStorageVolPtr volume = poolB
            ? virStorageVolLookupByName(poolB, "m3-test-cancel-disk1.qcow2")
            : nullptr;
        check(volume == nullptr, "cancelled destination volume removed");
        if (volume)
            virStorageVolFree(volume);
        if (poolB)
            virStoragePoolFree(poolB);
        virResetLastError();
        virConnectClose(ro);
    }

    // ---- 迁移（A → B，删除旧卷；内部快照随盘保留） ----
    const QString rootA = dirA() + QStringLiteral("/root.qcow2");
    const QString dataA = dirA() + QStringLiteral("/data.qcow2");
    check(QFileInfo::exists(rootA) && QFileInfo::exists(dataA), "source volumes exist before migrate");

    check(libvirtwrite::migrateDisks(QLatin1String(DOMAIN), QLatin1String(POOL_B), true,
                                     progress, {}, &error),
          "migrate source to pool B with old removal");

    conn = virConnectOpenReadOnly("qemu:///system");
    const libvirtdata::DomainDetail migrated =
        libvirtdata::readDomainDetail(conn, QLatin1String(DOMAIN), &error);
    check(error.isEmpty(), "migrated detail read");
    check(migrated.name == QLatin1String(DOMAIN), "migrated name unchanged");
    check(migrated.uuid == source.uuid, "migrated uuid unchanged");
    check(allPathsIn(migrated.disks, dirB()), "migrated disks in pool B");
    check(migrated.snapshotCount == 1, "migrated keeps snapshot");
    const QVector<libvirtdata::SnapshotInfo> migratedSnapshots =
        libvirtdata::readSnapshots(conn, QLatin1String(DOMAIN), &error);
    check(error.isEmpty() && migratedSnapshots.size() == 1
              && migratedSnapshots.first().name == QLatin1String("s1"),
          "migrated snapshot s1 listed");
    virConnectClose(conn);

    check(!QFileInfo::exists(rootA) && !QFileInfo::exists(dataA),
          "old volumes removed after migrate");
    check(domainMac(domainXmlOf(DOMAIN)) == QLatin1String(SOURCE_MAC),
          "migrated mac unchanged");

    // 克隆独立运行（空盘域能保持运行则验证，否则跳过）。
    if (libvirtwrite::startDomain(QLatin1String(CLONE), &error)
        && waitActive(CLONE, true, 8000)) {
        check(true, "clone starts independently");
        libvirtwrite::forceOffDomain(QLatin1String(CLONE), &error);
        waitActive(CLONE, false, 5000);
    } else {
        std::printf("SKIP: clone did not stay running; independent boot not verified\n");
    }

    cleanupAll();
    {
        virConnectPtr checkConn = virConnectOpenReadOnly("qemu:///system");
        if (checkConn) {
            check(virDomainLookupByName(checkConn, DOMAIN) == nullptr, "source cleaned");
            check(virDomainLookupByName(checkConn, CLONE) == nullptr, "clone cleaned");
            check(virStoragePoolLookupByName(checkConn, POOL_A) == nullptr, "pool A cleaned");
            check(virStoragePoolLookupByName(checkConn, POOL_B) == nullptr, "pool B cleaned");
            virConnectClose(checkConn);
        }
        check(!QDir(dirA()).exists() && !QDir(dirB()).exists(), "test dirs removed");
    }

    std::printf("%s: clone-migrate %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
