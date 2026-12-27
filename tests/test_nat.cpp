#include "base/libvirtreader.h"
#include "base/libvirtwriter.h"
#include "base/netlogic.h"

#include <libvirt/libvirt.h>
#include <libvirt/virterror.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

namespace {

constexpr char DOMAIN[] = "m3-test-nat";
constexpr char POOL[] = "m3-test-nat-pool";
constexpr char VOLUME[] = "m3-test-nat.qcow2";

int failures = 0;
int checks = 0;
bool hostOnlyPreexisting = false;

constexpr char HOSTONLY_NETWORK[] = "hostonly0";
constexpr char PRIVATE_NETWORK[] = "m3-test-private";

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
    return QStringLiteral("/tmp/kvm-assistant-m3-nat");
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

        // 清理测试自己创建的私有网络（无论测试是否中途失败）。
        virNetworkPtr privateNet = virNetworkLookupByName(conn, PRIVATE_NETWORK);
        if (privateNet) {
            if (virNetworkIsActive(privateNet) == 1)
                virNetworkDestroy(privateNet);
            virNetworkUndefine(privateNet);
            virNetworkFree(privateNet);
        }

        // 只清理测试自己创建的 hostonly0，避免影响宿主已有网络。
        if (!hostOnlyPreexisting) {
            virNetworkPtr network = virNetworkLookupByName(conn, HOSTONLY_NETWORK);
            if (network) {
                if (virNetworkIsActive(network) == 1)
                    virNetworkDestroy(network);
                virNetworkUndefine(network);
                virNetworkFree(network);
            }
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
        "<memballoon model='virtio'/>"
        "</devices></domain>")
        .arg(QLatin1String(DOMAIN), xmlEscape(volumePath));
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

QString readNetworkXml(const char *name)
{
    virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
    if (!conn)
        return QString();
    QString result;
    virNetworkPtr network = virNetworkLookupByName(conn, name);
    if (network) {
        if (char *xml = virNetworkGetXMLDesc(network, 0)) {
            result = QString::fromUtf8(xml);
            free(xml);
        }
        virNetworkFree(network);
    }
    virConnectClose(conn);
    return result;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    virSetErrorFunc(nullptr, quietError);
    virInitialize();

    {
        virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
        if (conn) {
            virNetworkPtr network = virNetworkLookupByName(conn, HOSTONLY_NETWORK);
            hostOnlyPreexisting = network != nullptr;
            if (network)
                virNetworkFree(network);
            virConnectClose(conn);
        }
    }

    QString error;
    if (!setup(&error)) {
        std::printf("FAIL: setup: %s\n", qPrintable(error));
        cleanupAll();
        return 1;
    }

    check(libvirtwrite::ensureDefaultNetwork(&error), "ensure default network");
    {
        virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
        virNetworkPtr network = virNetworkLookupByName(conn, "default");
        check(network != nullptr, "default network exists");
        if (network) {
            check(virNetworkIsActive(network) == 1, "default network active");
            virNetworkFree(network);
        }
        virConnectClose(conn);
    }

    libvirtdata::DomainDetail detail = readDetail(&error);
    check(error.isEmpty(), "detail read");
    check(detail.nics.isEmpty(), "domain starts without nic");

    check(libvirtwrite::connectNat(QLatin1String(DOMAIN), &error), "connect NAT");
    detail = readDetail(&error);
    check(detail.nics.size() == 1, "one nic after connect NAT");
    check(detail.nics.first().type == QLatin1String("network"), "nic type network");
    check(detail.nics.first().source == QLatin1String("default"), "nic source default");
    check(detail.nics.first().model == QLatin1String("virtio"), "nic model virtio");

    check(libvirtwrite::connectNat(QLatin1String(DOMAIN), &error), "connect NAT idempotent");
    detail = readDetail(&error);
    check(detail.nics.size() == 1, "still one nic after second connect");

    // ---- 仅主机网络（Host-Only）----
    check(libvirtwrite::ensureHostOnlyNetwork(&error), "ensure host-only network");
    {
        virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
        virNetworkPtr network = virNetworkLookupByName(conn, HOSTONLY_NETWORK);
        check(network != nullptr, "host-only network exists");
        if (network) {
            check(virNetworkIsActive(network) == 1, "host-only network active");
            int autostart = 0;
            check(virNetworkGetAutostart(network, &autostart) == 0 && autostart == 1,
                  "host-only network autostart");
            virNetworkFree(network);
        }
        virConnectClose(conn);
    }

    check(libvirtwrite::connectHostOnly(QLatin1String(DOMAIN), &error), "connect host-only");
    detail = readDetail(&error);
    check(detail.nics.size() == 2, "two nics after host-only connect");
    bool foundNat = false;
    bool foundHostOnly = false;
    for (const libvirtdata::NicInfo &nic : detail.nics) {
        if (nic.source == QLatin1String("default"))
            foundNat = true;
        if (nic.source == QLatin1String(HOSTONLY_NETWORK)) {
            foundHostOnly = true;
            check(nic.type == QLatin1String("network"), "host-only nic type network");
            check(nic.model == QLatin1String("virtio"), "host-only nic model virtio");
        }
    }
    check(foundNat, "NAT nic preserved after host-only connect");
    check(foundHostOnly, "host-only nic source hostonly0");

    check(libvirtwrite::connectHostOnly(QLatin1String(DOMAIN), &error),
          "connect host-only idempotent");
    detail = readDetail(&error);
    check(detail.nics.size() == 2, "still two nics after second host-only connect");

    check(detail.ip.isEmpty(), "shutoff domain has no ip");

    // ---- 网络编辑器：私有网络创建 / 改网段 / 冲突校验 / 删除保护 ----
    {
        QString privateError;
        QString privateNote;
        check(libvirtwrite::createPrivateNetwork(QLatin1String(PRIVATE_NETWORK),
                                                 QStringLiteral("192.168.77.0/24"),
                                                 &privateError, &privateNote),
              "create private network");
        check(privateNote.contains(QStringLiteral("私有网络")), "create private network note");
        const QString privateXml = readNetworkXml(PRIVATE_NETWORK);
        check(!privateXml.isEmpty(), "private network xml readable");
        check(netlogic::networkKindFromXml(QLatin1String(PRIVATE_NETWORK), privateXml)
                  == QStringLiteral("private"), "private network kind");
        check(netlogic::networkIpv4CidrFromXml(privateXml) == QStringLiteral("192.168.77.0/24"),
              "private network cidr");
        {
            virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
            virNetworkPtr network = virNetworkLookupByName(conn, PRIVATE_NETWORK);
            check(network != nullptr, "private network exists");
            if (network) {
                check(virNetworkIsActive(network) == 1, "private network active");
                int autostart = 0;
                check(virNetworkGetAutostart(network, &autostart) == 0 && autostart == 1,
                      "private network autostart");
                virNetworkFree(network);
            }
            virConnectClose(conn);
        }
        check(!libvirtwrite::createPrivateNetwork(QStringLiteral("default"),
                                                  QStringLiteral("192.168.78.0/24"), &privateError),
              "reject reserved private network name");
        check(!libvirtwrite::createPrivateNetwork(QLatin1String(PRIVATE_NETWORK),
                                                  QStringLiteral("192.168.78.0/24"), &privateError),
              "reject duplicate private network name");
        check(!libvirtwrite::createPrivateNetwork(QStringLiteral("bad name"),
                                                  QStringLiteral("192.168.78.0/24"), &privateError),
              "reject invalid private network name");
        check(!libvirtwrite::createPrivateNetwork(QStringLiteral("m3-test-badcidr"),
                                                  QStringLiteral("10.0.0.0/8"), &privateError),
              "reject invalid private network prefix");
        const QString defaultCidr = netlogic::networkIpv4CidrFromXml(readNetworkXml("default"));
        check(!defaultCidr.isEmpty(), "default network cidr readable");
        check(!libvirtwrite::updateNetworkSubnet(QLatin1String(PRIVATE_NETWORK), defaultCidr,
                                                 &privateError),
              "reject subnet conflict with existing network");
        const QStringList hostCidrs = libvirtwrite::hostNetworkCidrs();
        if (!hostCidrs.isEmpty()) {
            check(!libvirtwrite::updateNetworkSubnet(QLatin1String(PRIVATE_NETWORK),
                                                     hostCidrs.first(), &privateError),
                  "reject subnet conflict with host network");
        }
        check(libvirtwrite::updateNetworkSubnet(QLatin1String(PRIVATE_NETWORK),
                                                QStringLiteral("192.168.78.0/24"),
                                                &privateError, &privateNote),
              "update private network subnet");
        check(netlogic::networkIpv4CidrFromXml(readNetworkXml(PRIVATE_NETWORK))
                  == QStringLiteral("192.168.78.0/24"), "private network subnet changed");
        check(libvirtwrite::updateNetworkSubnet(QLatin1String(PRIVATE_NETWORK),
                                                QStringLiteral("192.168.78.0/24"), &privateError),
              "update private network subnet idempotent");
        check(!libvirtwrite::deleteNetwork(QStringLiteral("default"), &privateError),
              "refuse deleting default network");
        check(!libvirtwrite::deleteNetwork(QLatin1String(HOSTONLY_NETWORK), &privateError),
              "refuse deleting hostonly network");
        // 虚拟机接入私有网络后应拒绝删除，移除该网卡后才允许删除
        check(libvirtwrite::addNic(QLatin1String(DOMAIN), QStringLiteral("virtio"), QString(),
                                   QLatin1String(PRIVATE_NETWORK), &privateError),
              "attach nic to private network");
        QString privateMac;
        detail = readDetail(&privateError);
        for (const libvirtdata::NicInfo &nic : detail.nics) {
            if (nic.source == QLatin1String(PRIVATE_NETWORK)) {
                privateMac = nic.mac;
                break;
            }
        }
        check(!privateMac.isEmpty(), "private network nic present");
        check(!libvirtwrite::deleteNetwork(QLatin1String(PRIVATE_NETWORK), &privateError),
              "refuse deleting private network in use");
        if (!privateMac.isEmpty())
            check(libvirtwrite::removeNic(QLatin1String(DOMAIN), privateMac, &privateError),
                  "remove private network nic");
        check(libvirtwrite::deleteNetwork(QLatin1String(PRIVATE_NETWORK), &privateError,
                                          &privateNote), "delete private network");
        check(readNetworkXml(PRIVATE_NETWORK).isEmpty(), "private network removed");
    }

    if (libvirtwrite::startDomain(QLatin1String(DOMAIN), &error)
        && waitActive(DOMAIN, true, 8000)) {
        check(libvirtwrite::connectNat(QLatin1String(DOMAIN), &error),
              "connect NAT while running");
        libvirtwrite::forceOffDomain(QLatin1String(DOMAIN), &error);
        waitActive(DOMAIN, false, 5000);
    } else {
        std::printf("SKIP: domain did not stay running; live NAT not verified\n");
    }

    cleanupAll();
    {
        virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
        if (conn) {
            check(virDomainLookupByName(conn, DOMAIN) == nullptr, "domain cleaned");
            check(virStoragePoolLookupByName(conn, POOL) == nullptr, "pool cleaned");
            virConnectClose(conn);
        }
        check(!QDir(baseDir()).exists(), "test dir removed");
    }

    std::printf("%s: nat %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
