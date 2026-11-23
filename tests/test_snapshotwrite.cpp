#include "base/libvirtreader.h"
#include "base/libvirtwriter.h"
#include "base/poolpolicy.h"
#include "base/snapshotlogic.h"

#include <libvirt/libvirt.h>
#include <libvirt/virterror.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <cstdio>
#include <cstdlib>
#include <unistd.h>

namespace {

constexpr char DOMAIN[] = "m3-test-snap";
constexpr char UEFI_DOMAIN[] = "m3-test-uefi";
constexpr char POOL[] = "m3-test-pool";
constexpr char VOLUME[] = "m3-test-root.qcow2";
constexpr char UEFI_VOLUME[] = "m3-test-uefi.qcow2";
constexpr char OVMF_CODE[] = "/usr/share/OVMF/OVMF_CODE_4M.fd";
constexpr char OVMF_VARS[] = "/usr/share/OVMF/OVMF_VARS_4M.fd";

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
    // $HOME 是 0750，qemu(64055) 无法穿越；测试资产放 /tmp 的隔离目录。
    return QStringLiteral("/tmp/kvm-assistant-m3-test");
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

void cleanupAll()
{
    virConnectPtr conn = virConnectOpen("qemu:///system");
    if (conn) {
        for (const char *name : {DOMAIN, UEFI_DOMAIN}) {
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

            unsigned int flags = VIR_DOMAIN_UNDEFINE_MANAGED_SAVE;
            if (qstrcmp(name, UEFI_DOMAIN) == 0)
                flags |= VIR_DOMAIN_UNDEFINE_NVRAM;
            virDomainUndefineFlags(domain, flags);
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

bool createVolume(virConnectPtr conn, virStoragePoolPtr pool, const char *name, QString *error)
{
    virStorageVolPtr existing = virStorageVolLookupByName(pool, name);
    if (existing) {
        virStorageVolFree(existing);
        return true;
    }
    virResetLastError();
    const QString xml = QStringLiteral(
        "<volume><name>%1</name><capacity unit='MiB'>256</capacity>"
        "<target><format type='qcow2'/></target>"
        "<permissions><mode>0660</mode><owner>64055</owner><group>64055</group></permissions>"
        "</volume>")
        .arg(QLatin1String(name));
    virStorageVolPtr volume = virStorageVolCreateXML(pool, xml.toUtf8().constData(), 0);
    if (!volume) {
        *error = libvirtdata::lastErrorText();
        return false;
    }
    virStorageVolFree(volume);
    return true;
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

    bool ok = createVolume(conn, pool, VOLUME, error)
              && createVolume(conn, pool, UEFI_VOLUME, error);
    const QString rootPath = volumePath(pool, VOLUME);
    const QString uefiPath = volumePath(pool, UEFI_VOLUME);
    virStoragePoolFree(pool);
    if (!ok) {
        virConnectClose(conn);
        return false;
    }

    const QString biosXml = QStringLiteral(
        "<domain type='kvm'>"
        "<name>%1</name><memory unit='MiB'>512</memory><vcpu>1</vcpu>"
        "<os><type arch='x86_64' machine='q35'>hvm</type><boot dev='hd'/></os>"
        "<features><acpi/><apic/></features>"
        "<devices>"
        "<disk type='file' device='disk'><driver name='qemu' type='qcow2' discard='unmap'/>"
        "<source file='%2'/><target dev='vda' bus='virtio'/></disk>"
        "<memballoon model='virtio'/>"
        "</devices></domain>")
        .arg(QLatin1String(DOMAIN), xmlEscape(rootPath));
    virDomainPtr bios = virDomainDefineXML(conn, biosXml.toUtf8().constData());
    if (!bios) {
        *error = libvirtdata::lastErrorText();
        virConnectClose(conn);
        return false;
    }
    virDomainFree(bios);

    if (QFileInfo::exists(QLatin1String(OVMF_CODE)) && QFileInfo::exists(QLatin1String(OVMF_VARS))) {
        const QString uefiXml = QStringLiteral(
            "<domain type='kvm'>"
            "<name>%1</name><memory unit='MiB'>512</memory><vcpu>1</vcpu>"
            "<os><type arch='x86_64' machine='q35'>hvm</type>"
            "<loader readonly='yes' type='pflash'>%2</loader>"
            "<nvram template='%3'>/var/lib/libvirt/qemu/nvram/m3-test-uefi_VARS.fd</nvram>"
            "<boot dev='hd'/></os>"
            "<features><acpi/><apic/></features>"
            "<devices>"
            "<disk type='file' device='disk'><driver name='qemu' type='qcow2'/>"
            "<source file='%4'/><target dev='vda' bus='virtio'/></disk>"
            "<memballoon model='virtio'/>"
            "</devices></domain>")
            .arg(QLatin1String(UEFI_DOMAIN), QLatin1String(OVMF_CODE),
                 QLatin1String(OVMF_VARS), xmlEscape(uefiPath));
        virDomainPtr uefi = virDomainDefineXML(conn, uefiXml.toUtf8().constData());
        if (!uefi) {
            *error = QStringLiteral("UEFI 域定义失败：%1").arg(libvirtdata::lastErrorText());
            virConnectClose(conn);
            return false;
        }
        virDomainFree(uefi);
    }

    virConnectClose(conn);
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

    // ---- BIOS 域：详情与快照全流程（关机态） ----
    {
        virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
        check(conn != nullptr, "read-only connection");
        QString readError;
        const libvirtdata::DomainDetail detail =
            libvirtdata::readDomainDetail(conn, QLatin1String(DOMAIN), &readError);
        check(readError.isEmpty(), "detail read without error");
        check(detail.state == vmstate::PowerState::Shutoff, "bios domain shutoff");
        check(detail.vcpu == 1 && detail.memoryMiB == 512, "detail resources");
        check(detail.disks.size() == 1, "detail one disk");
        check(!detail.uefi, "bios domain not uefi");
        check(!detail.hasRawDisk, "bios domain qcow2 only");
        check(detail.snapshotCount == 0, "no snapshots initially");
        virConnectClose(conn);
    }

    check(libvirtwrite::createSnapshot(QLatin1String(DOMAIN), QStringLiteral("s1"),
                                       QStringLiteral("第一层"), false, &error),
          "create snapshot s1");
    check(libvirtwrite::createSnapshot(QLatin1String(DOMAIN), QStringLiteral("s2"),
                                       QStringLiteral("第二层"), false, &error),
          "create snapshot s2");

    {
        virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
        QString readError;
        const QVector<libvirtdata::SnapshotInfo> snapshots =
            libvirtdata::readSnapshots(conn, QLatin1String(DOMAIN), &readError);
        check(readError.isEmpty(), "snapshots read without error");
        check(snapshots.size() == 2, "two snapshots listed");

        bool s1Current = false;
        bool s2Current = false;
        bool s2ParentIsS1 = false;
        bool descriptionKept = false;
        for (const libvirtdata::SnapshotInfo &info : snapshots) {
            if (info.name == QLatin1String("s1")) {
                s1Current = info.current;
                descriptionKept = info.description == QStringLiteral("第一层");
            }
            if (info.name == QLatin1String("s2")) {
                s2Current = info.current;
                s2ParentIsS1 = info.parent == QLatin1String("s1");
            }
        }
        check(!s1Current && s2Current, "s2 is current after creation");
        check(s2ParentIsS1, "s2 parent is s1");
        check(descriptionKept, "description persisted");

        const QVector<snapshotlogic::Node> tree = snapshotlogic::buildTree(snapshots);
        check(tree.size() == 1 && tree.first().children.size() == 1, "snapshot chain tree");
        virConnectClose(conn);
    }

    check(libvirtwrite::revertSnapshot(QLatin1String(DOMAIN), QStringLiteral("s1"), &error),
          "revert to s1");
    {
        virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
        QString readError;
        const QVector<libvirtdata::SnapshotInfo> snapshots =
            libvirtdata::readSnapshots(conn, QLatin1String(DOMAIN), &readError);
        bool s1Current = false;
        for (const libvirtdata::SnapshotInfo &info : snapshots) {
            if (info.name == QLatin1String("s1"))
                s1Current = info.current;
        }
        check(s1Current, "s1 current after revert");
        virConnectClose(conn);
    }

    check(libvirtwrite::deleteSnapshot(QLatin1String(DOMAIN), QStringLiteral("s2"), true, &error),
          "delete leaf s2");
    check(libvirtwrite::deleteSnapshot(QLatin1String(DOMAIN), QStringLiteral("s1"), true, &error),
          "delete root s1");

    {
        virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
        QString readError;
        const QVector<libvirtdata::SnapshotInfo> snapshots =
            libvirtdata::readSnapshots(conn, QLatin1String(DOMAIN), &readError);
        check(snapshots.isEmpty(), "all snapshots deleted");
        virConnectClose(conn);
    }

    // ---- UEFI 关机态快照：能力表允许，实际 CRUD ----
    if (QFileInfo::exists(QLatin1String(OVMF_CODE))) {
        check(libvirtwrite::createSnapshot(QLatin1String(UEFI_DOMAIN), QStringLiteral("u1"),
                                           QStringLiteral("UEFI 关机态"), false, &error),
              "create UEFI shutoff snapshot");
        check(libvirtwrite::deleteSnapshot(QLatin1String(UEFI_DOMAIN), QStringLiteral("u1"),
                                           true, &error),
              "delete UEFI shutoff snapshot");
    }

    // ---- 池引用反查：卷被 m3-test-snap 引用，删除应被阻止 ----
    {
        virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
        QString readError;
        const QVector<libvirtdata::PoolDetail> pools = libvirtdata::readPools(conn, &readError);
        check(readError.isEmpty(), "pools read without error");
        bool found = false;
        for (const libvirtdata::PoolDetail &pool : pools) {
            if (pool.name != QLatin1String(POOL))
                continue;
            found = true;
            bool volumeUsed = false;
            for (const libvirtdata::PoolVolumeInfo &volume : pool.volumes) {
                if (volume.name == QLatin1String(VOLUME)
                    && volume.usedBy.contains(QLatin1String(DOMAIN))) {
                    volumeUsed = true;
                }
            }
            check(volumeUsed, "pool volume referenced by test domain");
            check(!poolpolicy::deleteBlocker(pool).isEmpty(), "pool deletion blocked by reference");
        }
        check(found, "m3-test-pool present");
        virConnectClose(conn);
    }

    cleanupAll();
    {
        virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
        if (conn) {
            check(virDomainLookupByName(conn, DOMAIN) == nullptr, "bios domain cleaned");
            check(virStoragePoolLookupByName(conn, POOL) == nullptr, "pool cleaned");
            virConnectClose(conn);
        }
        check(!QDir(baseDir()).exists(), "test directory removed");
    }

    std::printf("%s: snapshotwrite %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
