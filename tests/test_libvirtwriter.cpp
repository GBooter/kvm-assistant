#include "base/libvirtwriter.h"

#include <QCoreApplication>

#include <cstdio>

using namespace libvirtwrite;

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

static void testKeyCodes()
{
    QString error;
    const QVector<uint> ctrlAltDel = keyCodesFor(QStringLiteral("Ctrl+Alt+Del"), &error);
    check(ctrlAltDel == (QVector<uint>{29, 56, 111}), "Ctrl+Alt+Del -> 29,56,111");
    check(error.isEmpty(), "valid combo has no error");

    check(keyCodesFor(QStringLiteral("ctrl+alt+delete"), &error) == (QVector<uint>{29, 56, 111}),
          "case-insensitive + delete alias");
    check(keyCodesFor(QStringLiteral("Shift+Esc"), &error) == (QVector<uint>{42, 1}),
          "Shift+Esc");

    error.clear();
    check(keyCodesFor(QString(), &error).isEmpty() && !error.isEmpty(), "empty combo rejected");

    error.clear();
    check(keyCodesFor(QStringLiteral("Ctrl+Foo"), &error).isEmpty(), "unknown key rejected");
    check(error.contains(QStringLiteral("不支持")), "unknown key error text");
}

static void testUefiDetection()
{
    check(isUefiXml(QStringLiteral("<domain><os><loader type=\"pflash\">/x</loader></os></domain>")),
          "pflash loader is UEFI");
    check(isUefiXml(QStringLiteral("<domain><os firmware=\"efi\"/></domain>")),
          "firmware=efi is UEFI");
    check(!isUefiXml(QStringLiteral("<domain><os><type>hvm</type></os></domain>")),
          "BIOS is not UEFI");
}

static void testDiskPaths()
{
    const QString xml = QStringLiteral(
        "<domain><devices>"
        "<disk type='file' device='disk'><source file='/tmp/a.qcow2'/></disk>"
        "<disk type='file' device='cdrom'><source file='/tmp/b.iso'/></disk>"
        "<disk type='network' device='disk'><source protocol='rbd' name='x'/></disk>"
        "</devices></domain>");
    const QStringList paths = diskPathsFromXml(xml);
    check(paths == QStringList{QStringLiteral("/tmp/a.qcow2")},
          "only file disk paths, cdrom/network skipped");
}

static void testCanRename()
{
    QString reason;
    check(canRename(false, false, &reason), "BIOS shutoff can rename");
    check(!canRename(false, true, &reason) && reason.contains(QStringLiteral("关机")),
          "running cannot rename");
    check(!canRename(true, false, &reason) && reason.contains(QStringLiteral("UEFI")),
          "UEFI rename blocked until nvram verified");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testKeyCodes();
    testUefiDetection();
    testDiskPaths();
    testCanRename();
    std::printf("%s: libvirtwriter %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
