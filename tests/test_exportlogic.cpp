#include "base/exportlogic.h"

#include <cstdio>

using namespace exportlogic;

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

static const char *kDomainXml =
    "<domain type='kvm'>"
    "<devices>"
    "<disk type='file' device='disk'>"
    "<source file='/var/lib/libvirt/images/a.qcow2'/><target dev='vda' bus='virtio'/>"
    "</disk>"
    "<disk type='file' device='cdrom'>"
    "<source file='/tmp/install.iso'/><target dev='sda' bus='sata'/>"
    "</disk>"
    "<disk type='network' device='disk'>"
    "<source protocol='rbd' name='pool/img'/><target dev='vdb'/>"
    "</disk>"
    "<disk type='file' device='disk'>"
    "<source file='/var/lib/libvirt/images/b.qcow2'/><target dev='vdc' bus='virtio'/>"
    "</disk>"
    "</devices>"
    "</domain>";

int main()
{
    const QVector<DiskSource> disks = diskSourcesFromXml(QString::fromUtf8(kDomainXml));
    check(disks.size() == 2, "only file disks are enumerated");
    if (disks.size() == 2) {
        check(disks.at(0).path == QStringLiteral("/var/lib/libvirt/images/a.qcow2"),
              "first disk keeps XML order");
        check(disks.at(0).dev == QStringLiteral("vda"), "first disk target dev");
        check(disks.at(1).path == QStringLiteral("/var/lib/libvirt/images/b.qcow2"),
              "second disk keeps XML order");
        check(disks.at(1).dev == QStringLiteral("vdc"), "second disk target dev");
    }

    check(diskSourcesFromXml(QStringLiteral("not xml")).isEmpty(), "invalid xml yields empty");
    check(diskSourcesFromXml(QStringLiteral("<domain><devices/></domain>")).isEmpty(),
          "no disks yields empty");

    check(exportFileName(QStringLiteral("win11"), 1, QStringList())
              == QStringLiteral("win11-1.qcow2"),
          "base export file name");
    check(exportFileName(QStringLiteral("win11"), 2, {QStringLiteral("win11-2.qcow2")})
              == QStringLiteral("win11-2-2.qcow2"),
          "duplicate name gets suffix -2");
    check(exportFileName(QStringLiteral("win11"), 1,
                         {QStringLiteral("win11-1.qcow2"),
                          QStringLiteral("win11-1-2.qcow2")})
              == QStringLiteral("win11-1-3.qcow2"),
          "duplicate name skips existing suffixes");
    check(exportFileName(QStringLiteral("a/b"), 1, QStringList())
              == QStringLiteral("a_b-1.qcow2"),
          "path separators are replaced");
    check(exportFileName(QString(), 1, QStringList()) == QStringLiteral("domain-1.qcow2"),
          "empty domain name falls back");

    check(requiredBytes({100, 200, 0, -5}) == 300, "required bytes sums positive values");
    check(requiredBytes({}) == 0, "required bytes of empty list is zero");
    check(hasEnoughSpace(300, 300), "exact available space is enough");
    check(!hasEnoughSpace(299, 300), "shortfall is rejected");
    check(hasEnoughSpace(0, 0), "zero requirement always fits");

    const QStringList written{QStringLiteral("a.qcow2"), QStringLiteral("b.qcow2")};
    check(cleanupTargets(true, written).isEmpty(), "success keeps files");
    check(cleanupTargets(false, written) == written, "failure cleans written files");
    check(cleanupTargets(false, {}).isEmpty(), "failure with nothing written cleans nothing");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
