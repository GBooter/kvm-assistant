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
#include <pwd.h>
#include <unistd.h>

namespace {

constexpr char DOMAIN[] = "m2-test-lifecycle";
constexpr char RENAMED[] = "m2-test-lifecycle-renamed";
constexpr char POOL[] = "m2-test-pool";
constexpr char VOLUME[] = "m2-test-root.qcow2";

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
    // home 是 0750，qemu(64055) 无法穿越；测试资产放 /tmp 的固定隔离目录。
    return QStringLiteral("/tmp/kvm-assistant-m2-test");
}

QString mediaPath(int index)
{
    return baseDir() + QStringLiteral("/m2-test-media%1.iso").arg(index);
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

virDomainPtr lookup(virConnectPtr conn, const char *name)
{
    return virDomainLookupByName(conn, name);
}

bool waitActive(virConnectPtr conn, const char *name, bool active, int timeoutMs)
{
    for (int waited = 0; waited <= timeoutMs; waited += 200) {
        virDomainPtr domain = lookup(conn, name);
        if (!domain) {
            if (!active)
                return true;
        } else {
            const int isActive = virDomainIsActive(domain);
            virDomainFree(domain);
            if ((isActive == 1) == active)
                return true;
        }
        sleepMs(200);
    }
    return false;
}

bool waitState(virConnectPtr conn, const char *name, int expected, int timeoutMs)
{
    for (int waited = 0; waited <= timeoutMs; waited += 200) {
        virDomainPtr domain = lookup(conn, name);
        if (!domain) {
            sleepMs(200);
            continue;
        }
        virDomainInfo info;
        const int rc = virDomainGetInfo(domain, &info);
        virDomainFree(domain);
        if (rc == 0 && info.state == expected)
            return true;
        sleepMs(200);
    }
    return false;
}

void cleanupAll()
{
    virConnectPtr conn = virConnectOpen("qemu:///system");
    if (!conn) {
        QDir(baseDir()).removeRecursively();
        return;
    }

    for (const char *name : {DOMAIN, RENAMED, "m2-test-created", "m2-test-custom"}) {
        virDomainPtr domain = virDomainLookupByName(conn, name);
        if (!domain)
            continue;
        if (virDomainIsActive(domain) == 1)
            virDomainDestroy(domain);
        if (virDomainHasManagedSaveImage(domain, 0) == 1)
            virDomainManagedSaveRemove(domain, 0);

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

    const auto cleanupPool = [conn](const char *name, const QString &path) {
        virStoragePoolPtr pool = virStoragePoolLookupByName(conn, name);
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
        QDir(path).removeRecursively();
    };

    cleanupPool(POOL, baseDir());
    cleanupPool("m2-test-custom-pool", QStringLiteral("/tmp/kvm-assistant-m2-custom"));
    virConnectClose(conn);
}

bool setup(QString *error, QString *volumePath)
{
    QDir().mkpath(baseDir());
    QFile::setPermissions(baseDir(),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner
                              | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                              | QFileDevice::WriteGroup | QFileDevice::ExeGroup
                              | QFileDevice::ReadOther | QFileDevice::WriteOther
                              | QFileDevice::ExeOther);

    for (int i = 1; i <= 2; ++i) {
        QFile media(mediaPath(i));
        if (!media.open(QIODevice::WriteOnly)) {
            *error = QStringLiteral("无法创建测试介质：%1").arg(media.fileName());
            return false;
        }
        media.write(QByteArray(1024 * 1024, '\0'));
        media.close();
    }

    virConnectPtr conn = virConnectOpen("qemu:///system");
    if (!conn) {
        *error = libvirtdata::lastErrorText();
        return false;
    }

    virStoragePoolPtr pool = virStoragePoolLookupByName(conn, POOL);
    if (!pool) {
        const QString poolXml = QStringLiteral(
            "<pool type='dir'><name>%1</name>"
            "<target><path>%2</path></target>"
            "<permissions><mode>0755</mode><owner>%3</owner><group>%4</group></permissions>"
            "</pool>")
            .arg(QLatin1String(POOL), xmlEscape(baseDir()))
            .arg(getuid())
            .arg(getgid());
        pool = virStoragePoolDefineXML(conn, poolXml.toUtf8().constData(), 0);
        if (!pool) {
            *error = libvirtdata::lastErrorText();
            virConnectClose(conn);
            return false;
        }
        virStoragePoolBuild(pool, 0);   // 目录已存在时可能报错，继续尝试 Create
        if (virStoragePoolCreate(pool, 0) < 0) {
            *error = libvirtdata::lastErrorText();
            virStoragePoolFree(pool);
            virConnectClose(conn);
            return false;
        }
        virStoragePoolSetAutostart(pool, 0);
    } else if (virStoragePoolIsActive(pool) != 1) {
        if (virStoragePoolCreate(pool, 0) < 0) {
            *error = libvirtdata::lastErrorText();
            virStoragePoolFree(pool);
            virConnectClose(conn);
            return false;
        }
        virStoragePoolSetAutostart(pool, 0);
    }
    virStoragePoolRefresh(pool, 0);

    virStorageVolPtr volume = virStorageVolLookupByName(pool, VOLUME);
    if (!volume) {
        const char *volumeXml =
            "<volume><name>m2-test-root.qcow2</name><capacity unit='MiB'>256</capacity>"
            "<target><format type='qcow2'/></target>"
            "<permissions><mode>0660</mode><owner>64055</owner><group>64055</group></permissions>"
            "</volume>";
        volume = virStorageVolCreateXML(pool, volumeXml, 0);
    }
    if (!volume) {
        *error = libvirtdata::lastErrorText();
        virStoragePoolFree(pool);
        virConnectClose(conn);
        return false;
    }
    char *path = virStorageVolGetPath(volume);
    *volumePath = QString::fromUtf8(path);
    free(path);

    const QString domainXml = QStringLiteral(
        "<domain type='kvm'>"
        "<name>%1</name><memory unit='MiB'>512</memory><vcpu>1</vcpu>"
        "<os><type arch='x86_64' machine='q35'>hvm</type><boot dev='hd'/></os>"
        "<features><acpi/><apic/></features>"
        "<devices>"
        "<disk type='file' device='disk'><driver name='qemu' type='qcow2' discard='unmap'/>"
        "<source file='%2'/><target dev='vda' bus='virtio'/></disk>"
        "<controller type='sata' index='0'/>"
        "<disk type='file' device='cdrom'><driver name='qemu' type='raw'/>"
        "<source file='%3'/><target dev='sda' bus='sata'/><readonly/></disk>"
        "<memballoon model='virtio'/>"
        "</devices></domain>")
        .arg(QLatin1String(DOMAIN), xmlEscape(*volumePath), xmlEscape(mediaPath(1)));

    virDomainPtr domain = virDomainDefineXML(conn, domainXml.toUtf8().constData());
    if (!domain) {
        *error = libvirtdata::lastErrorText();
        virStorageVolFree(volume);
        virStoragePoolFree(pool);
        virConnectClose(conn);
        return false;
    }

    virDomainFree(domain);
    virStorageVolFree(volume);
    virStoragePoolFree(pool);
    virConnectClose(conn);
    return true;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    virSetErrorFunc(nullptr, quietError);
    virInitialize();

    check(QString(QLatin1String(DOMAIN)).startsWith(QStringLiteral("m2-test-"))
          && QString(QLatin1String(RENAMED)).startsWith(QStringLiteral("m2-test-"))
          && QString(QLatin1String(POOL)).startsWith(QStringLiteral("m2-test-")),
          "test assets use m2-test- prefix");

    virConnectPtr probe = virConnectOpen("qemu:///system");
    if (!probe) {
        std::printf("SKIP: libvirt unavailable: %s\n", qPrintable(libvirtdata::lastErrorText()));
        return 0;
    }
    virConnectClose(probe);

    cleanupAll();

    QString error;
    QString volumePath;
    if (!setup(&error, &volumePath)) {
        check(false, qPrintable(QStringLiteral("setup: %1").arg(error)));
        cleanupAll();
        std::printf("%s: libvirtwrite-integration %d checks, %d failures\n",
                    failures ? "FAIL" : "PASS", checks, failures);
        return 1;
    }

    virConnectPtr conn = virConnectOpen("qemu:///system");
    if (!conn) {
        check(false, "open read connection");
        cleanupAll();
        return 1;
    }

    using namespace libvirtwrite;

    check(startDomain(QLatin1String(DOMAIN), &error), "start domain");
    if (failures > 0)
        std::printf("  start error: %s\n", qPrintable(error));
    check(waitActive(conn, DOMAIN, true, 15000), "domain running");
    check(pauseDomain(QLatin1String(DOMAIN), &error), "pause domain");
    check(waitState(conn, DOMAIN, VIR_DOMAIN_PAUSED, 5000), "domain paused");
    check(resumeDomain(QLatin1String(DOMAIN), &error), "resume domain");
    check(waitState(conn, DOMAIN, VIR_DOMAIN_RUNNING, 5000), "domain running after resume");
    check(sendKey(QLatin1String(DOMAIN), QStringLiteral("Ctrl+Alt+Del"), &error), "send Ctrl+Alt+Del");

    const bool mediaChanged = changeMedia(QLatin1String(DOMAIN), mediaPath(2), &error);
    check(mediaChanged, "change media");
    if (!mediaChanged)
        std::printf("  media error: %s\n", qPrintable(error));
    virDomainPtr domain = lookup(conn, DOMAIN);
    if (domain) {
        char *xml = virDomainGetXMLDesc(domain, 0);
        check(xml && QString::fromUtf8(xml).contains(mediaPath(2)), "media source updated");
        free(xml);
        virDomainFree(domain);
    } else {
        check(false, "lookup domain for media check");
    }

    check(saveState(QLatin1String(DOMAIN), &error), "save state");
    check(waitActive(conn, DOMAIN, false, 15000), "domain shutoff after save");
    bool hasSave = false;
    check(hasManagedSave(QLatin1String(DOMAIN), &hasSave, &error) && hasSave, "managed save exists");
    check(restoreState(QLatin1String(DOMAIN), &error), "restore state");
    check(waitActive(conn, DOMAIN, true, 15000), "domain running after restore");

    check(saveState(QLatin1String(DOMAIN), &error), "save state again");
    check(waitActive(conn, DOMAIN, false, 15000), "shutoff before discard");
    check(discardSavedState(QLatin1String(DOMAIN), &error), "discard saved state");
    check(hasManagedSave(QLatin1String(DOMAIN), &hasSave, &error) && !hasSave, "managed save removed");

    check(startDomain(QLatin1String(DOMAIN), &error), "start before force off");
    check(waitActive(conn, DOMAIN, true, 15000), "running before force off");
    check(forceOffDomain(QLatin1String(DOMAIN), &error), "force off");
    check(waitActive(conn, DOMAIN, false, 10000), "shutoff after force off");

    check(renameDomain(QLatin1String(DOMAIN), QLatin1String(RENAMED), &error), "rename domain");
    check(lookup(conn, DOMAIN) == nullptr, "old name gone");
    virDomainPtr renamed = lookup(conn, RENAMED);
    check(renamed != nullptr, "new name exists");

    check(setNote(QLatin1String(RENAMED), QStringLiteral("m2 test note"), &error), "set note");
    if (renamed) {
        char *note = virDomainGetMetadata(renamed, VIR_DOMAIN_METADATA_DESCRIPTION, nullptr, 0);
        check(note && QString::fromUtf8(note) == QLatin1String("m2 test note"), "note saved");
        free(note);

        virDomainSnapshotPtr snapshot = virDomainSnapshotCreateXML(
            renamed, "<domainsnapshot><name>m2-test-snap</name></domainsnapshot>", 0);
        check(snapshot != nullptr, "create internal snapshot");
        if (snapshot)
            virDomainSnapshotFree(snapshot);
        virDomainFree(renamed);
    }

    check(removeDomain(QLatin1String(RENAMED), true, &error), "remove domain with disks");
    check(lookup(conn, RENAMED) == nullptr, "domain removed");
    check(virStorageVolLookupByPath(conn, volumePath.toUtf8().constData()) == nullptr,
          "disk volume removed");

    // C6~C12：创建编排（建卷 + 导入 ISO + 第二光驱 + define + 开机）
    libvirtwrite::CreatePlan plan;
    plan.poolName = QLatin1String(POOL);
    plan.volumeName = QStringLiteral("m2-test-created.qcow2");
    plan.diskSizeGiB = 1;
    plan.spec = xmlbuilder::defaultsFor(xmlbuilder::OsFamily::Linux);
    plan.spec.name = QStringLiteral("m2-test-created");
    plan.spec.memoryMiB = 512;
    plan.spec.vcpu = 1;
    plan.spec.isoPath = mediaPath(1);
    plan.spec.extraIsoPath = mediaPath(2);
    plan.importIso = true;
    plan.start = true;

    bool sawProgress = false;
    const libvirtwrite::CreateResult created = libvirtwrite::createDomain(
        plan, [&sawProgress](int percent, const QString &) {
            if (percent >= 20 && percent <= 80)
                sawProgress = true;
        });
    check(created.ok, qPrintable(QStringLiteral("create domain: %1").arg(created.error)));
    check(!created.volumePath.isEmpty(), "created disk volume path");
    check(!created.importedIsoPath.isEmpty(), "imported iso volume path");
    check(sawProgress, "import progress reported");
    check(waitActive(conn, "m2-test-created", true, 15000), "created domain running");

    QString cleanupError;
    libvirtwrite::forceOffDomain(QStringLiteral("m2-test-created"), &cleanupError);
    waitActive(conn, "m2-test-created", false, 10000);
    check(libvirtwrite::removeDomain(QStringLiteral("m2-test-created"), true, &cleanupError),
          "remove created domain");
    check(lookup(conn, "m2-test-created") == nullptr, "created domain gone");

    // T-08：自定义存储位置（新建目录池 + 卷 owner 64055 + 开机）
    {
        libvirtwrite::CreatePlan custom;
        custom.poolName = QStringLiteral("m2-test-custom-pool");
        custom.newPoolPath = QStringLiteral("/tmp/kvm-assistant-m2-custom");
        custom.volumeName = QStringLiteral("m2-test-custom.qcow2");
        custom.diskSizeGiB = 1;
        custom.spec = xmlbuilder::defaultsFor(xmlbuilder::OsFamily::Linux);
        custom.spec.name = QStringLiteral("m2-test-custom");
        custom.spec.memoryMiB = 512;
        custom.spec.vcpu = 1;
        custom.spec.isoPath = mediaPath(1);
        custom.importIso = false;
        custom.start = true;

        const libvirtwrite::CreateResult customResult = libvirtwrite::createDomain(custom, {});
        check(customResult.ok,
              qPrintable(QStringLiteral("custom storage create: %1").arg(customResult.error)));
        check(customResult.volumePath.startsWith(custom.newPoolPath),
              "disk volume in custom pool path");
        struct passwd *qemuPw = getpwnam("libvirt-qemu");
        if (!qemuPw)
            qemuPw = getpwnam("qemu");
        const uid_t qemuUid = qemuPw ? qemuPw->pw_uid : 64055;
        const QFileInfo libvirtSock(QStringLiteral("/var/run/libvirt/libvirt-sock"));
        const bool privilegedLibvirt = libvirtSock.exists() && libvirtSock.ownerId() == 0;
        if (privilegedLibvirt) {
            check(QFileInfo(customResult.volumePath).ownerId() == qemuUid,
                  "custom disk volume owned by qemu uid");
        } else {
            std::printf("SKIP: rootless libvirt cannot chown volume to qemu uid %u\n",
                        static_cast<unsigned>(qemuUid));
        }
        check(waitActive(conn, "m2-test-custom", true, 15000), "custom domain running");

        virStoragePoolPtr customPool =
            virStoragePoolLookupByName(conn, "m2-test-custom-pool");
        check(customPool != nullptr, "custom pool defined");
        if (customPool) {
            check(virStoragePoolIsActive(customPool) == 1, "custom pool active");
            char *poolXml = virStoragePoolGetXMLDesc(customPool, 0);
            check(poolXml && QString::fromUtf8(poolXml).contains(custom.newPoolPath),
                  "custom pool path matches");
            free(poolXml);
            virStoragePoolFree(customPool);
        }

        QString customError;
        libvirtwrite::forceOffDomain(QStringLiteral("m2-test-custom"), &customError);
        waitActive(conn, "m2-test-custom", false, 10000);
        check(libvirtwrite::removeDomain(QStringLiteral("m2-test-custom"), true, &customError),
              "remove custom domain");
        check(lookup(conn, "m2-test-custom") == nullptr, "custom domain gone");
    }

    virConnectClose(conn);
    cleanupAll();

    std::printf("%s: libvirtwrite-integration %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
