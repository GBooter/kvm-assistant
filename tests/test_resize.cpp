#include "base/libvirtreader.h"
#include "base/libvirtwriter.h"

#include <libvirt/libvirt.h>
#include <libvirt/virterror.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <unistd.h>

namespace {

constexpr char DOMAIN[] = "m3-test-resize";
constexpr char POOL[] = "m3-test-resize-pool";
constexpr char VOLUME[] = "m3-test-resize.qcow2";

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

QString baseDir()
{
    return QStringLiteral("/tmp/kvm-assistant-m3-resize");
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
        virDomainPtr domain = virDomainLookupByName(conn, DOMAIN);
        if (domain) {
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

        virStoragePoolPtr pool = virStoragePoolLookupByName(conn, POOL);
        if (pool) {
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
    QDir(baseDir()).removeRecursively();
}

QString volumePath(virStoragePoolPtr pool, const char *name)
{
    virStorageVolPtr volume = virStorageVolLookupByName(pool, name);
    if (!volume)
        return QString();
    char *path = virStorageVolGetPath(volume);
    const QString result = QString::fromUtf8(path);
    free(path);
    virStorageVolFree(volume);
    return result;
}

bool setup(QString *error)
{
    cleanupAll();

    if (!QDir().mkpath(baseDir())) {
        *error = QStringLiteral("无法创建测试目录");
        return false;
    }
    QFile::setPermissions(baseDir(),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner
                              | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                              | QFileDevice::WriteGroup | QFileDevice::ExeGroup
                              | QFileDevice::ReadOther | QFileDevice::WriteOther
                              | QFileDevice::ExeOther);

    if (!libvirtwrite::defineDirectoryPool(POOL, baseDir(), error))
        return false;

    virConnectPtr conn = virConnectOpen("qemu:///system");
    if (!conn) {
        *error = libvirtdata::lastErrorText();
        return false;
    }
    virStoragePoolPtr pool = virStoragePoolLookupByName(conn, POOL);
    if (!pool) {
        *error = libvirtdata::lastErrorText();
        virConnectClose(conn);
        return false;
    }

    const QString volumeXml = QStringLiteral(
        "<volume><name>%1</name><capacity unit='MiB'>256</capacity>"
        "<target><format type='qcow2'/></target>"
        "<permissions><mode>0660</mode><owner>64055</owner><group>64055</group></permissions>"
        "</volume>")
        .arg(QLatin1String(VOLUME));
    virStorageVolPtr volume = virStorageVolCreateXML(pool, volumeXml.toUtf8().constData(), 0);
    if (!volume) {
        *error = libvirtdata::lastErrorText();
        virStoragePoolFree(pool);
        virConnectClose(conn);
        return false;
    }
    virStorageVolFree(volume);
    const QString path = volumePath(pool, VOLUME);
    virStoragePoolFree(pool);

    const QString domainXml = QStringLiteral(
        "<domain type='kvm'>"
        "<name>%1</name><memory unit='MiB'>512</memory><vcpu>1</vcpu>"
        "<os><type arch='x86_64' machine='q35'>hvm</type><boot dev='hd'/></os>"
        "<features><acpi/><apic/></features>"
        "<devices>"
        "<disk type='file' device='disk'><driver name='qemu' type='qcow2' discard='unmap'/>"
        "<source file='%2'/><target dev='vda' bus='virtio'/></disk>"
        "<memballoon model='virtio'/>"
        "</devices></domain>")
        .arg(QLatin1String(DOMAIN), xmlEscape(path));
    virDomainPtr domain = virDomainDefineXML(conn, domainXml.toUtf8().constData());
    virConnectClose(conn);
    if (!domain) {
        *error = libvirtdata::lastErrorText();
        return false;
    }
    virDomainFree(domain);
    return true;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    virSetErrorFunc(nullptr, quietError);
    virInitialize();

    constexpr qint64 GiB = 1024LL * 1024 * 1024;

    QString error;
    if (!setup(&error)) {
        std::printf("FAIL: setup: %s\n", qPrintable(error));
        cleanupAll();
        return 1;
    }

    virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
    QString readError;
    libvirtdata::DomainDetail detail =
        libvirtdata::readDomainDetail(conn, QLatin1String(DOMAIN), &readError);
    check(readError.isEmpty(), "detail read without error");
    check(detail.disks.size() == 1, "one disk present");
    check(detail.disks.first().capacityGiB == 1, "256 MiB rounds to 1 GiB");
    check(detail.disks.first().discard, "discard=unmap parsed");
    check(detail.snapshotCount == 0, "no snapshots initially");

    // 扩容：1 → 2 GiB（关机态走扩卷）。
    check(libvirtwrite::resizeDisk(QLatin1String(DOMAIN), QStringLiteral("vda"), 2 * GiB,
                                   &error),
          "offline resize to 2 GiB");
    detail = libvirtdata::readDomainDetail(conn, QLatin1String(DOMAIN), &readError);
    check(detail.disks.first().capacityGiB == 2, "capacity is 2 GiB after resize");

    // 禁止缩小/持平。
    check(!libvirtwrite::resizeDisk(QLatin1String(DOMAIN), QStringLiteral("vda"), GiB, &error),
          "shrink rejected");
    check(error.contains(QStringLiteral("大于当前")), "shrink error message");
    check(!libvirtwrite::resizeDisk(QLatin1String(DOMAIN), QStringLiteral("vda"), 2 * GiB,
                                    &error),
          "same size rejected");

    // 含快照时拒绝扩容。
    check(libvirtwrite::createSnapshot(QLatin1String(DOMAIN), QStringLiteral("s1"),
                                       QStringLiteral("resize gate"), false, &error),
          "snapshot created for resize gate");
    check(!libvirtwrite::resizeDisk(QLatin1String(DOMAIN), QStringLiteral("vda"), 3 * GiB,
                                    &error),
          "resize blocked by snapshot");
    check(error.contains(QStringLiteral("快照")), "snapshot gate message");
    check(libvirtwrite::deleteSnapshot(QLatin1String(DOMAIN), QStringLiteral("s1"), true,
                                       &error),
          "snapshot deleted");

    check(libvirtwrite::resizeDisk(QLatin1String(DOMAIN), QStringLiteral("vda"), 3 * GiB,
                                   &error),
          "resize after snapshot deletion");
    detail = libvirtdata::readDomainDetail(conn, QLatin1String(DOMAIN), &readError);
    check(detail.disks.first().capacityGiB == 3, "capacity is 3 GiB");

    virConnectClose(conn);

    // 在线扩容：启动空盘域后走 virDomainBlockResize（若域未保持运行则跳过）。
    if (libvirtwrite::startDomain(QLatin1String(DOMAIN), &error)
        && waitActive(DOMAIN, true, 8000)) {
        check(libvirtwrite::resizeDisk(QLatin1String(DOMAIN), QStringLiteral("vda"), 4 * GiB,
                                       &error),
              "online resize to 4 GiB");
        virConnectPtr ro = virConnectOpenReadOnly("qemu:///system");
        QString onlineError;
        const libvirtdata::DomainDetail online =
            libvirtdata::readDomainDetail(ro, QLatin1String(DOMAIN), &onlineError);
        check(onlineError.isEmpty() && online.disks.first().capacityGiB == 4,
              "online capacity is 4 GiB");
        virConnectClose(ro);
        libvirtwrite::forceOffDomain(QLatin1String(DOMAIN), &error);
        waitActive(DOMAIN, false, 5000);
    } else {
        std::printf("SKIP: domain did not stay running; online resize not verified\n");
    }

    cleanupAll();
    {
        virConnectPtr checkConn = virConnectOpenReadOnly("qemu:///system");
        if (checkConn) {
            check(virDomainLookupByName(checkConn, DOMAIN) == nullptr, "domain cleaned");
            check(virStoragePoolLookupByName(checkConn, POOL) == nullptr, "pool cleaned");
            virConnectClose(checkConn);
        }
        check(!QDir(baseDir()).exists(), "test directory removed");
    }

    std::printf("%s: resize %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
