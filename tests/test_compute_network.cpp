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

namespace {

constexpr char DOMAIN[] = "m3-test-config";
constexpr char POOL[] = "m3-test-config-pool";
constexpr char VOLUME[] = "m3-test-config.qcow2";
constexpr char NIC_MAC[] = "52:54:00:aa:bb:cc";
constexpr char NEW_MAC[] = "52:54:00:11:22:33";
constexpr char HOTPLUG_MAC[] = "52:54:00:44:55:66";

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
    return QStringLiteral("/tmp/kvm-assistant-m3-config");
}

QString mediaPath()
{
    return baseDir() + QStringLiteral("/m3-test-media.iso");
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

    QFile media(mediaPath());
    if (!media.open(QIODevice::WriteOnly)) {
        *error = QStringLiteral("无法创建测试 ISO");
        return false;
    }
    media.write(QByteArray(1024 * 1024, '\0'));
    media.close();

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
    char *path = virStorageVolGetPath(volume);
    const QString volumePath = QString::fromUtf8(path);
    free(path);
    virStorageVolFree(volume);
    virStoragePoolFree(pool);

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
        "<source file='%4'/><target dev='sda' bus='sata'/><readonly/></disk>"
        "<interface type='network'><mac address='%3'/><source network='default'/>"
        "<model type='virtio'/></interface>"
        "<memballoon model='virtio'/>"
        "</devices></domain>")
        .arg(QLatin1String(DOMAIN), xmlEscape(volumePath), QLatin1String(NIC_MAC))
        .arg(xmlEscape(mediaPath()));
    virDomainPtr domain = virDomainDefineXML(conn, domainXml.toUtf8().constData());
    virConnectClose(conn);
    if (!domain) {
        *error = libvirtdata::lastErrorText();
        return false;
    }
    virDomainFree(domain);
    return true;
}

libvirtdata::DomainDetail readDetail(QString *error)
{
    virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
    const libvirtdata::DomainDetail detail =
        libvirtdata::readDomainDetail(conn, QLatin1String(DOMAIN), error);
    virConnectClose(conn);
    return detail;
}

bool hasNic(const libvirtdata::DomainDetail &detail, const QString &mac,
            const QString &model)
{
    for (const libvirtdata::NicInfo &nic : detail.nics) {
        if (nic.mac.compare(mac, Qt::CaseInsensitive) == 0)
            return model.isEmpty() || nic.model == model;
    }
    return false;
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

    libvirtdata::DomainDetail detail = readDetail(&error);
    check(error.isEmpty(), "detail read");
    check(detail.vcpu == 1, "initial vcpu 1");
    check(detail.memoryMiB == 512, "initial memory 512");
    check(detail.nics.size() == 1, "initial one nic");
    check(hasNic(detail, QLatin1String(NIC_MAC), QStringLiteral("virtio")), "initial nic parsed");
    check(detail.bootOrder == QStringList{QStringLiteral("hd")}, "initial boot order hd");

    // 计算配置持久化
    check(libvirtwrite::applyComputeConfig(QLatin1String(DOMAIN), 2, 1024, false, &error),
          "apply compute 2 vcpu / 1024 MiB");
    detail = readDetail(&error);
    check(detail.vcpu == 2, "vcpu persisted");
    check(detail.memoryMiB == 1024, "memory persisted");

    // 自启
    check(libvirtwrite::setAutostart(QLatin1String(DOMAIN), true, &error), "enable autostart");
    detail = readDetail(&error);
    check(detail.autostart, "autostart persisted on");
    check(libvirtwrite::setAutostart(QLatin1String(DOMAIN), false, &error), "disable autostart");
    detail = readDetail(&error);
    check(!detail.autostart, "autostart persisted off");

    // 引导顺序
    check(libvirtwrite::setBootOrder(QLatin1String(DOMAIN),
                                     {QStringLiteral("network"), QStringLiteral("hd")}, &error),
          "set boot order network,hd");
    detail = readDetail(&error);
    check(detail.bootOrder == (QStringList{QStringLiteral("network"), QStringLiteral("hd")}),
          "boot order persisted");

    // 网卡增删（关机态）
    check(libvirtwrite::addNic(QLatin1String(DOMAIN), QStringLiteral("e1000e"),
                               QLatin1String(NEW_MAC), QStringLiteral("default"), &error),
          "add e1000e nic");
    detail = readDetail(&error);
    check(detail.nics.size() == 2, "two nics after add");
    check(hasNic(detail, QLatin1String(NEW_MAC), QStringLiteral("e1000e")), "new nic parsed");

    check(libvirtwrite::removeNic(QLatin1String(DOMAIN), QLatin1String(NEW_MAC), &error),
          "remove added nic");
    detail = readDetail(&error);
    check(detail.nics.size() == 1, "one nic after remove");
    check(!hasNic(detail, QLatin1String(NEW_MAC), QString()), "removed nic absent");

    // 改连接方式（关机态）：就地修改现有网卡 <source network>，不新增网卡。
    // 这是 NAT 双网卡默认路由冲突的根治点：切换连接方式后网卡数量必须保持 1。
    {
        auto sourceOf = [](const libvirtdata::DomainDetail &d, const QString &mac) {
            for (const libvirtdata::NicInfo &nic : d.nics) {
                if (nic.mac.compare(mac, Qt::CaseInsensitive) == 0)
                    return nic.source;
            }
            return QString();
        };
        QString modeNote;
        check(libvirtwrite::setNicNetwork(QLatin1String(DOMAIN), QLatin1String(NIC_MAC),
                                          QStringLiteral("hostonly0"), &error, &modeNote),
              "set nic network hostonly0 (shutoff)");
        detail = readDetail(&error);
        check(detail.nics.size() == 1, "still one nic after setNicNetwork");
        check(sourceOf(detail, QLatin1String(NIC_MAC)) == QLatin1String("hostonly0"),
              "nic source switched to hostonly0");
        check(hasNic(detail, QLatin1String(NIC_MAC), QStringLiteral("virtio")),
              "nic model preserved after setNicNetwork");
        // 幂等：已是目标连接方式时直接成功，不重复改写。
        check(libvirtwrite::setNicNetwork(QLatin1String(DOMAIN), QLatin1String(NIC_MAC),
                                          QStringLiteral("hostonly0"), &error, &modeNote),
              "idempotent setNicNetwork");
        check(libvirtwrite::setNicNetwork(QLatin1String(DOMAIN), QLatin1String(NIC_MAC),
                                          QStringLiteral("default"), &error, &modeNote),
              "restore nic network default");
        detail = readDetail(&error);
        check(sourceOf(detail, QLatin1String(NIC_MAC)) == QLatin1String("default"),
              "nic source restored to default");
        // 不存在的 MAC 必须报错而不是静默成功。
        check(!libvirtwrite::setNicNetwork(QLatin1String(DOMAIN),
                                           QStringLiteral("52:54:00:ff:ff:ff"),
                                           QStringLiteral("default"), &error, &modeNote),
              "unknown mac rejected");
    }

    // ---- D8：显示 / 磁盘增删 / 光驱 / 快照探测 ----
    check(libvirtwrite::setVideoModel(QLatin1String(DOMAIN), QStringLiteral("virtio"), &error),
          "set video model");
    detail = readDetail(&error);
    check(detail.videoModel == QLatin1String("virtio"), "video model persisted");

    // qxl 的 ram/vgamem/vram64 属性在切到其它型号时必须清理，否则 libvirt 拒绝定义，保存被静默丢弃。
    check(libvirtwrite::setVideoModel(QLatin1String(DOMAIN), QStringLiteral("qxl"), &error),
          "set video model qxl");
    detail = readDetail(&error);
    check(detail.videoModel == QLatin1String("qxl"), "qxl video model persisted");
    check(libvirtwrite::setVideoModel(QLatin1String(DOMAIN), QStringLiteral("vmvga"), &error),
          "switch qxl to vmvga");
    detail = readDetail(&error);
    check(detail.videoModel == QLatin1String("vmvga"), "qxl to vmvga persisted");
    check(libvirtwrite::setVideoModel(QLatin1String(DOMAIN), QStringLiteral("vga"), &error),
          "switch qxl to vga");
    detail = readDetail(&error);
    check(detail.videoModel == QLatin1String("vga"), "qxl to vga persisted");

    check(libvirtwrite::addDisk(QLatin1String(DOMAIN), QLatin1String(POOL), 1, &error),
          "add disk 1 GiB");
    detail = readDetail(&error);
    int dataDisks = 0;
    int cdroms = 0;
    bool addedDisk = false;
    for (const libvirtdata::DiskInfo &disk : detail.disks) {
        if (disk.device == QLatin1String("cdrom")) {
            ++cdroms;
            continue;
        }
        ++dataDisks;
        if (disk.target == QLatin1String("vdb") && disk.discard
            && disk.capacityGiB == 1) {
            addedDisk = true;
        }
    }
    check(dataDisks == 2, "two data disks after add");
    check(cdroms == 1, "cdrom present");
    check(addedDisk, "added vdb with discard and 1 GiB");

    check(libvirtwrite::removeDisk(QLatin1String(DOMAIN), QStringLiteral("vdb"), true, &error),
          "remove disk vdb and delete volume");
    detail = readDetail(&error);
    dataDisks = 0;
    for (const libvirtdata::DiskInfo &disk : detail.disks) {
        if (disk.device == QLatin1String("disk"))
            ++dataDisks;
    }
    check(dataDisks == 1, "one data disk after remove");

    check(libvirtwrite::ejectMedia(QLatin1String(DOMAIN), &error), "eject cdrom");
    detail = readDetail(&error);
    bool cdromEmpty = false;
    for (const libvirtdata::DiskInfo &disk : detail.disks) {
        if (disk.device == QLatin1String("cdrom") && disk.path.isEmpty())
            cdromEmpty = true;
    }
    check(cdromEmpty, "cdrom source removed");

    check(libvirtwrite::changeMedia(QLatin1String(DOMAIN), mediaPath(), &error),
          "insert media");
    detail = readDetail(&error);
    bool cdromFilled = false;
    for (const libvirtdata::DiskInfo &disk : detail.disks) {
        if (disk.device == QLatin1String("cdrom") && disk.path == mediaPath())
            cdromFilled = true;
    }
    check(cdromFilled, "cdrom source restored");

    check(libvirtwrite::probeSnapshot(QLatin1String(DOMAIN), &error),
          "snapshot probe on shutoff domain");
    detail = readDetail(&error);
    check(detail.snapshotCount == 0, "probe snapshot cleaned up");

    // 运行态：冷修改写入 config，热插拔网卡
    if (libvirtwrite::startDomain(QLatin1String(DOMAIN), &error)
        && waitActive(DOMAIN, true, 8000)) {
        check(libvirtwrite::applyComputeConfig(QLatin1String(DOMAIN), 3, 1536, false, &error),
              "apply compute while running");
        detail = readDetail(&error);
        check(detail.vcpu == 3 && detail.memoryMiB == 1536,
              "running cold config persisted");

        check(libvirtwrite::addNic(QLatin1String(DOMAIN), QStringLiteral("virtio"),
                                   QLatin1String(HOTPLUG_MAC), QStringLiteral("default"), &error),
              "hotplug nic while running");
        detail = readDetail(&error);
        check(hasNic(detail, QLatin1String(HOTPLUG_MAC), QStringLiteral("virtio")),
              "hotplug nic present");
        check(libvirtwrite::removeNic(QLatin1String(DOMAIN), QLatin1String(HOTPLUG_MAC), &error),
              "hot-unplug nic");
        detail = readDetail(&error);
        check(!hasNic(detail, QLatin1String(HOTPLUG_MAC), QString()), "hot-unplug nic absent");

        // 运行态切连接方式：先持久化配置，再尝试同 MAC 热摘/热挂；失败也必须保留配置与网卡。
        {
            QString modeNote;
            check(libvirtwrite::setNicNetwork(QLatin1String(DOMAIN), QLatin1String(NIC_MAC),
                                              QStringLiteral("hostonly0"), &error, &modeNote),
                  "set nic network while running");
            std::printf("NOTE: live setNicNetwork -> %s\n", qPrintable(modeNote));
            detail = readDetail(&error);
            check(hasNic(detail, QLatin1String(NIC_MAC), QString()),
                  "nic kept after live setNicNetwork");
            check(libvirtwrite::setNicNetwork(QLatin1String(DOMAIN), QLatin1String(NIC_MAC),
                                              QStringLiteral("default"), &error, &modeNote),
                  "restore nic network while running");
            std::printf("NOTE: live setNicNetwork restore -> %s\n", qPrintable(modeNote));
        }

        libvirtwrite::forceOffDomain(QLatin1String(DOMAIN), &error);
        waitActive(DOMAIN, false, 5000);
    } else {
        std::printf("SKIP: domain did not stay running; live config not verified\n");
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

    std::printf("%s: compute-network %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
