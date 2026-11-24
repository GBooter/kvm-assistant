#include "base/domaincopy.h"

#include <QCoreApplication>

#include <cstdio>

using namespace domaincopy;

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char *what)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what);
    }
}

static const char SOURCE_XML[] =
    "<domain type='kvm'>"
    "<name>src</name><uuid>11111111-1111-1111-1111-111111111111</uuid>"
    "<memory unit='MiB'>512</memory><vcpu>1</vcpu>"
    "<os><type arch='x86_64' machine='q35'>hvm</type>"
    "<loader readonly='yes' type='pflash'>/usr/share/OVMF/OVMF_CODE_4M.fd</loader>"
    "<nvram template='/usr/share/OVMF/OVMF_VARS_4M.fd'>"
    "/var/lib/libvirt/qemu/nvram/src_VARS.fd</nvram>"
    "<boot dev='hd'/></os>"
    "<devices>"
    "<disk type='file' device='disk'><source file='/tmp/a/root.qcow2'/>"
    "<target dev='vda' bus='virtio'/></disk>"
    "<disk type='file' device='disk'><source file='/tmp/a/data.qcow2'/>"
    "<target dev='vdb' bus='virtio'/></disk>"
    "<interface type='network'><mac address='52:54:00:aa:bb:cc'/>"
    "<source network='default'/></interface>"
    "</devices></domain>";

static void testNameAndMac()
{
    check(nameError(QStringLiteral("ok-name"), QStringList()).isEmpty(), "valid name");
    check(!nameError(QString(), QStringList()).isEmpty(), "empty name rejected");
    check(!nameError(QStringLiteral("src"), QStringList{QStringLiteral("src")}).isEmpty(),
          "duplicate rejected");

    const QString mac0 = macForSeed(0x12345678, 0);
    const QString mac1 = macForSeed(0x12345678, 1);
    check(isValidMac(mac0), "generated mac valid");
    check(mac0 != mac1, "mac differs by index");
    check(mac0.startsWith(QStringLiteral("52:54:00:")), "mac prefix stable");
    check(macForSeed(1, 0) != macForSeed(2, 0), "mac differs by seed");
    check(!isValidMac(QStringLiteral("not-a-mac")), "invalid mac rejected");

    check(nvramPathFor(QStringLiteral("clone1"))
              == QStringLiteral("/var/lib/libvirt/qemu/nvram/clone1_VARS.fd"),
          "nvram path");
}

static void testRewriteClone()
{
    QHash<QString, QString> pathMap;
    pathMap.insert(QStringLiteral("/tmp/a/root.qcow2"), QStringLiteral("/tmp/b/c1-disk1.qcow2"));
    pathMap.insert(QStringLiteral("/tmp/a/data.qcow2"), QStringLiteral("/tmp/b/c1-disk2.qcow2"));

    QString error;
    const QString xml = rewriteForClone(QString::fromLatin1(SOURCE_XML),
                                        QStringLiteral("clone1"),
                                        QStringLiteral("22222222-2222-2222-2222-222222222222"),
                                        pathMap, 0xabcde, &error);
    check(error.isEmpty() && !xml.isEmpty(), "clone rewrite ok");
    check(xml.contains(QStringLiteral("<name>clone1</name>")), "clone name rewritten");
    check(xml.contains(QStringLiteral("22222222-2222-2222-2222-222222222222")),
          "clone uuid rewritten");
    check(!xml.contains(QStringLiteral("11111111-1111-1111-1111-111111111111")),
          "old uuid removed");
    check(xml.contains(QStringLiteral("/tmp/b/c1-disk1.qcow2")), "disk1 path rewritten");
    check(xml.contains(QStringLiteral("/tmp/b/c1-disk2.qcow2")), "disk2 path rewritten");
    check(!xml.contains(QStringLiteral("52:54:00:aa:bb:cc")), "old mac removed");
    check(xml.contains(macForSeed(0xabcde, 0)), "new mac applied");
    check(xml.contains(QStringLiteral("clone1_VARS.fd")), "nvram path rewritten");
    check(xml.contains(QStringLiteral("<memory unit=\"MiB\">512</memory>"))
              || xml.contains(QStringLiteral("<memory unit='MiB'>512</memory>")),
          "other attributes preserved");

    QHash<QString, QString> missing;
    check(rewriteForClone(QString::fromLatin1(SOURCE_XML), QStringLiteral("c"),
                          QStringLiteral("u"), missing, 1, &error)
              .isEmpty(),
          "missing disk map rejected");
    check(error.contains(QStringLiteral("映射")), "missing map error message");
}

static void testRewriteDiskPaths()
{
    QHash<QString, QString> pathMap;
    pathMap.insert(QStringLiteral("/tmp/a/root.qcow2"), QStringLiteral("/tmp/b/root.qcow2"));
    pathMap.insert(QStringLiteral("/tmp/a/data.qcow2"), QStringLiteral("/tmp/b/data.qcow2"));

    QString error;
    const QString xml =
        rewriteDiskPaths(QString::fromLatin1(SOURCE_XML), pathMap, &error);
    check(error.isEmpty() && !xml.isEmpty(), "migrate rewrite ok");
    check(xml.contains(QStringLiteral("/tmp/b/root.qcow2")), "root migrated");
    check(xml.contains(QStringLiteral("/tmp/b/data.qcow2")), "data migrated");
    check(xml.contains(QStringLiteral("<name>src</name>")), "name unchanged");
    check(xml.contains(QStringLiteral("11111111-1111-1111-1111-111111111111")),
          "uuid unchanged");
    check(xml.contains(QStringLiteral("52:54:00:aa:bb:cc")), "mac unchanged");
}

static void testSpace()
{
    QVector<libvirtdata::DiskInfo> disks;
    libvirtdata::DiskInfo disk;
    disk.device = QStringLiteral("disk");
    disk.allocationGiB = 2;
    disks << disk << disk;
    libvirtdata::DiskInfo cdrom;
    cdrom.device = QStringLiteral("cdrom");
    cdrom.allocationGiB = 5;
    disks << cdrom;

    check(requiredGiB(disks) == 4, "required space sums data disks only");
    check(spaceError(10, 4).isEmpty(), "space enough");
    check(spaceError(3, 4).contains(QStringLiteral("空间不足")), "space insufficient");
}

static void testRewriteSnapshot()
{
    const QString snapshotXml = QStringLiteral(
        "<domainsnapshot><name>s1</name><description>d</description>"
        "<domain><name>src</name>"
        "<uuid>11111111-1111-1111-1111-111111111111</uuid>"
        "<devices><disk type='file' device='disk'>"
        "<source file='/tmp/a/root.qcow2'/></disk></devices></domain>"
        "<disks><disk type='file' device='disk'>"
        "<source file='/tmp/a/root.qcow2'/></disk></disks>"
        "</domainsnapshot>");

    QHash<QString, QString> pathMap;
    pathMap.insert(QStringLiteral("/tmp/a/root.qcow2"), QStringLiteral("/tmp/b/c1-disk1.qcow2"));

    QString error;
    const QString xml = rewriteSnapshotForClone(snapshotXml, QStringLiteral("clone1"),
                                                QStringLiteral("22222222-2222-2222-2222-222222222222"),
                                                pathMap, &error);
    check(error.isEmpty() && !xml.isEmpty(), "snapshot rewrite ok");
    check(xml.contains(QStringLiteral("<name>s1</name>")), "snapshot name kept");
    check(xml.contains(QStringLiteral("<name>clone1</name>")), "embedded domain name rewritten");
    check(xml.contains(QStringLiteral("22222222-2222-2222-2222-222222222222")),
          "embedded uuid rewritten");
    check(!xml.contains(QStringLiteral("/tmp/a/root.qcow2")), "snapshot disk path rewritten");
    check(xml.contains(QStringLiteral("/tmp/b/c1-disk1.qcow2")), "snapshot new path present");
}

static void testInvalidXml()
{
    QString error;
    QHash<QString, QString> map;
    check(rewriteForClone(QStringLiteral("<not-xml"), QStringLiteral("c"),
                          QStringLiteral("u"), map, 1, &error)
              .isEmpty(),
          "invalid clone xml rejected");
    check(!error.isEmpty(), "invalid clone xml error set");

    error.clear();
    check(rewriteDiskPaths(QStringLiteral("<disk"), map, &error).isEmpty(),
          "invalid migrate xml rejected");
    check(!error.isEmpty(), "invalid migrate xml error set");

    error.clear();
    check(rewriteSnapshotForClone(QStringLiteral("<domainsnapshot"), QStringLiteral("c"),
                                  QStringLiteral("u"), map, &error)
              .isEmpty(),
          "invalid snapshot xml rejected");
    check(!error.isEmpty(), "invalid snapshot xml error set");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testNameAndMac();
    testRewriteClone();
    testRewriteDiskPaths();
    testRewriteSnapshot();
    testInvalidXml();
    testSpace();
    std::printf("%s: domaincopy %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
