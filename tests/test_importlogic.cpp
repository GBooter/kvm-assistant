#include "base/importlogic.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <cstdio>

using namespace importlogic;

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

static bool writeFile(const QString &path, const QByteArray &data)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    return file.write(data) == data.size();
}

static QByteArray qcow2Header(qint64 virtualSize)
{
    QByteArray header(32, 0);
    header[0] = 'Q';
    header[1] = 'F';
    header[2] = 'I';
    header[3] = static_cast<char>(0xfb);
    header[7] = 3;    // version 3
    for (int i = 0; i < 8; ++i)
        header[24 + i] = static_cast<char>((virtualSize >> (56 - i * 8)) & 0xff);
    return header;
}

static const char *kXml =
    "<domain type='kvm'>"
    "<name>win11</name>"
    "<os><type>hvm</type></os>"
    "<devices>"
    "<disk type='file' device='disk'>"
    "<source file='/var/lib/libvirt/images/win11.qcow2'/><target dev='vda'/>"
    "</disk>"
    "<disk type='file' device='cdrom'>"
    "<source file='/tmp/install.iso'/><target dev='sda'/>"
    "</disk>"
    "<disk type='file' device='disk'>"
    "<source file='/var/lib/libvirt/images/data.qcow2'/><target dev='vdb'/>"
    "</disk>"
    "</devices>"
    "</domain>";

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QTemporaryDir temp;
    check(temp.isValid(), "backup dir created");
    const QDir dir(temp.path());
    writeFile(dir.filePath(QStringLiteral("domain.xml")), QByteArray(kXml));
    writeFile(dir.filePath(QStringLiteral("win11-1.qcow2")), qcow2Header(3LL * 1024 * 1024 * 1024));
    writeFile(dir.filePath(QStringLiteral("data.qcow2")), QByteArray("rawdisk"));

    const BackupInfo info = inspectBackupDir(temp.path());
    check(info.ok, "valid backup accepted");
    check(info.error.isEmpty(), "valid backup has no error");
    check(info.domainName == QStringLiteral("win11"), "backup domain name");
    check(!info.uefi, "bios backup detected");
    check(info.disks.size() == 2, "only file disks are restored");
    if (info.disks.size() == 2) {
        check(info.disks.at(0).filePath.endsWith(QStringLiteral("win11-1.qcow2")),
              "preferred exported file name is used");
        check(info.disks.at(0).dev == QStringLiteral("vda"), "first disk dev");
        check(info.disks.at(1).filePath.endsWith(QStringLiteral("data.qcow2")),
              "basename fallback is used");
        check(info.disks.at(1).dev == QStringLiteral("vdb"), "second disk dev");
    }

    check(!inspectBackupDir(temp.filePath(QStringLiteral("missing"))).ok,
          "missing directory rejected");

    QTemporaryDir missingDir;
    writeFile(QDir(missingDir.path()).filePath(QStringLiteral("domain.xml")), QByteArray(kXml));
    writeFile(QDir(missingDir.path()).filePath(QStringLiteral("win11-1.qcow2")),
              qcow2Header(1024));
    const BackupInfo missing = inspectBackupDir(missingDir.path());
    check(!missing.ok, "missing disk rejected");
    check(missing.error.contains(QStringLiteral("win11-2.qcow2")),
          "missing disk reports expected name");

    QTemporaryDir noXml;
    check(!inspectBackupDir(noXml.path()).ok, "missing domain.xml rejected");

    check(defaultRestoreName(QStringLiteral("win11"), {}) == QStringLiteral("win11-restored"),
          "default restore name");
    check(defaultRestoreName(QStringLiteral("win11"),
                             {QStringLiteral("win11-restored")})
              == QStringLiteral("win11-restored-2"),
          "default restore name avoids conflict");
    check(defaultRestoreName(QString(), {}) == QStringLiteral("imported-restored"),
          "empty original name falls back");

    check(volumeName(QStringLiteral("win11"), 1, {}) == QStringLiteral("win11-disk1.qcow2"),
          "pool volume name");
    check(volumeName(QStringLiteral("win11"), 1, {QStringLiteral("win11-disk1.qcow2")})
              == QStringLiteral("win11-disk1-2.qcow2"),
          "pool volume name avoids conflict");
    check(volumeName(QStringLiteral("a/b"), 2, {}) == QStringLiteral("a_b-disk2.qcow2"),
          "pool volume name replaces separators");

    constexpr qint64 GiB = 1024LL * 1024 * 1024;
    check(requiredGiB(0) == 0, "zero bytes needs zero GiB");
    check(requiredGiB(1) == 1, "partial GiB rounds up");
    check(requiredGiB(GiB) == 1, "exact GiB");
    check(requiredGiB(GiB + 1) == 2, "one byte over rounds up");

    check(spaceError(GiB, GiB).isEmpty(), "equal space is enough");
    check(spaceError(GiB * 2, GiB).isEmpty(), "more space is enough");
    check(!spaceError(GiB, GiB * 2).isEmpty(), "shortfall reported");

    check(qcow2VirtualSize(dir.filePath(QStringLiteral("win11-1.qcow2"))) == 3LL * GiB,
          "qcow2 virtual size read");
    check(qcow2VirtualSize(dir.filePath(QStringLiteral("data.qcow2"))) == 0,
          "non qcow2 returns zero");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
