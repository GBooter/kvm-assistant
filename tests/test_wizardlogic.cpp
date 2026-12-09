#include "base/wizardlogic.h"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>

#include <cstdio>

using namespace wizardlogic;
using xmlbuilder::DomainSpec;
using xmlbuilder::OsFamily;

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

static bool errorsContain(const Validation &v, const QString &needle)
{
    return v.errors.join(QLatin1Char('|')).contains(needle);
}

static DomainSpec specFor(OsFamily os)
{
    DomainSpec s = xmlbuilder::defaultsFor(os);
    s.name = QStringLiteral("m2-test-vm");
    s.diskPath = QStringLiteral("/tmp/m2-test-vm.qcow2");
    return s;
}

static void testRecommendations()
{
    check(recommendedVcpu(8) == 4, "8 host cpus -> 4");
    check(recommendedVcpu(4) == 2, "4 host cpus -> 2");
    check(recommendedVcpu(2) == 2, "2 host cpus -> 2");
    check(recommendedVcpu(1) == 1, "1 host cpu -> 1");
    check(recommendedVcpu(0) == 1, "0 host cpus fallback -> 1");
    check(recommendedMemoryMiB(OsFamily::Linux) == 2048, "linux recommended 2 GiB");
    check(recommendedMemoryMiB(OsFamily::Windows11) == 4096, "win11 recommended 4 GiB");
    check(recommendedMemoryMiB(OsFamily::Windows98) == 512, "win98 recommended 512 MiB");
    check(recommendedMemoryMiB(OsFamily::WindowsXp) == 1024, "winxp recommended 1 GiB");
    check(recommendedMemoryMiB(OsFamily::Windows7) == 2048, "win7 recommended 2 GiB");

    const Limits win98 = limitsFor(OsFamily::Windows98, 8, 8192);
    check(win98.vcpuMax == 1 && win98.memoryMaxMiB == 1024 && win98.diskDefaultGiB == 8,
          "win98 limits: 1 vcpu / 1 GiB / 8 GiB");

    const Limits winxp = limitsFor(OsFamily::WindowsXp, 8, 8192);
    check(winxp.vcpuMax == 2 && winxp.memoryDefaultMiB == 1024,
          "winxp limits: 2 vcpu / 1 GiB default");

    const Limits win7 = limitsFor(OsFamily::Windows7, 8, 8192);
    check(win7.memoryMinMiB == 1024 && win7.diskDefaultGiB == 40,
          "win7 limits: 1 GiB minimum / 40 GiB default");

    const Limits linux = limitsFor(OsFamily::Linux, 8, 8192);
    check(linux.vcpuMax == 8 && linux.vcpuDefault == 4, "linux vcpu limits");
    check(linux.memoryDefaultMiB == 2048 && linux.diskDefaultGiB == 30, "linux memory/disk defaults");

    const Limits win11 = limitsFor(OsFamily::Windows11, 8, 8192);
    check(win11.memoryMinMiB == 4096 && win11.memoryDefaultMiB == 4096, "win11 memory minimum");
    check(win11.diskMinGiB == 64 && win11.diskDefaultGiB == 64, "win11 disk minimum");

    const Limits tiny = limitsFor(OsFamily::Windows11, 1, 2048);
    check(tiny.vcpuMax == 1 && tiny.vcpuDefault == 1, "tiny host clamps vcpu");
    check(tiny.memoryMinMiB <= tiny.memoryMaxMiB, "memory min never exceeds max");
}

static void testValidation()
{
    const DomainSpec linux = specFor(OsFamily::Linux);
    check(validate(linux, 8, 8192, 50, {}).ok(), "valid linux spec");

    DomainSpec s = linux;
    s.name = QStringLiteral("taken");
    check(errorsContain(validate(s, 8, 8192, 50, {QStringLiteral("taken")}), QStringLiteral("已存在")),
          "duplicate name rejected");

    s = linux;
    s.name = QStringLiteral("bad name");
    check(errorsContain(validate(s, 8, 8192, 50, {}), QStringLiteral("名称")), "invalid name rejected");

    s = linux;
    s.memoryMiB = 16384;
    check(errorsContain(validate(s, 8, 8192, 50, {}), QStringLiteral("超过宿主物理内存")),
          "memory above host rejected");

    s = linux;
    s.memoryMiB = 7000;   // 8192 的 85%
    const Validation warn = validate(s, 8, 8192, 50, {});
    check(warn.ok() && !warn.warnings.isEmpty(), "memory above 80% warns but passes");

    s = linux;
    s.vcpu = 16;
    check(errorsContain(validate(s, 8, 8192, 50, {}), QStringLiteral("超过宿主可用核数")),
          "vcpu above host rejected");

    s = linux;
    s.diskSizeGiB = 60;
    check(errorsContain(validate(s, 8, 8192, 50, {}), QStringLiteral("空间不足")),
          "disk above pool free rejected");
    check(validate(s, 8, 8192, 60, {}).ok(), "disk equal to pool free accepted");

    DomainSpec win11 = specFor(OsFamily::Windows11);
    check(validate(win11, 8, 8192, 128, {}).ok(), "valid win11 spec");

    win11.memoryMiB = 2048;
    check(errorsContain(validate(win11, 8, 8192, 128, {}), QStringLiteral("4 GiB")),
          "win11 2 GiB rejected");

    win11 = specFor(OsFamily::Windows11);
    win11.vcpu = 1;
    check(errorsContain(validate(win11, 8, 8192, 128, {}), QStringLiteral("2 核")),
          "win11 1 vcpu rejected");

    win11 = specFor(OsFamily::Windows11);
    win11.diskSizeGiB = 32;
    check(errorsContain(validate(win11, 8, 8192, 128, {}), QStringLiteral("64 GiB")),
          "win11 32 GiB rejected");

    check(hasEnoughSpace(64, 64) && !hasEnoughSpace(65, 64) && !hasEnoughSpace(0, 64),
          "space comparison");

    DomainSpec win98 = specFor(OsFamily::Windows98);
    check(validate(win98, 8, 8192, 20, {}).ok(), "valid win98 spec");
    win98.memoryMiB = 2048;
    check(errorsContain(validate(win98, 8, 8192, 20, {}), QStringLiteral("1 GiB")),
          "win98 2 GiB rejected");
    win98 = specFor(OsFamily::Windows98);
    win98.vcpu = 2;
    check(errorsContain(validate(win98, 8, 8192, 20, {}), QStringLiteral("1 个 CPU")),
          "win98 2 vcpu rejected");

    DomainSpec winxp = specFor(OsFamily::WindowsXp);
    check(validate(winxp, 8, 8192, 30, {}).ok(), "valid winxp spec");
    winxp.vcpu = 3;
    check(errorsContain(validate(winxp, 8, 8192, 30, {}), QStringLiteral("2 个 CPU")),
          "winxp 3 vcpu rejected");
}

static void testIsoAccessibility()
{
    QTemporaryDir dir;
    check(dir.isValid(), "temp dir for iso accessibility");
    const QString file = dir.filePath(QStringLiteral("install.iso"));
    QFile iso(file);
    check(iso.open(QIODevice::WriteOnly), "create fake iso");
    iso.write("x");
    iso.close();

    // QTemporaryDir 默认 0700：qemu(64055) 无法穿越
    check(needsImportForQemu(file), "0700 parent -> import needed");

    check(QFile::setPermissions(dir.path(),
                                QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                    | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                                    | QFileDevice::ExeGroup | QFileDevice::ReadOther
                                    | QFileDevice::ExeOther),
          "chmod temp dir 0755");
    check(!needsImportForQemu(file), "0755 parent + 0644 file -> no import");

    QFile::setPermissions(file, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    check(needsImportForQemu(file), "0600 file -> import needed");
    check(needsImportForQemu(QStringLiteral("/nonexistent/xyz.iso")),
          "missing file -> import needed");
}

static void testDropIsoCheck()
{
    QTemporaryDir dir;
    check(dir.isValid(), "temp dir for drop check");
    const QString isoPath = dir.path() + QStringLiteral("/drop.iso");
    QFile iso(isoPath);
    if (iso.open(QIODevice::WriteOnly)) {
        iso.write("x");
        iso.close();
    }
    const QString txtPath = dir.path() + QStringLiteral("/drop.txt");
    QFile txt(txtPath);
    if (txt.open(QIODevice::WriteOnly)) {
        txt.write("x");
        txt.close();
    }

    check(dropIsoError({QUrl::fromLocalFile(isoPath)}).isEmpty(), "single local iso accepted");

    check(!dropIsoError({}).isEmpty(), "empty drop rejected");
    check(!dropIsoError({QUrl::fromLocalFile(isoPath), QUrl::fromLocalFile(isoPath)}).isEmpty(),
          "multiple files rejected");
    check(!dropIsoError({QUrl::fromLocalFile(dir.path())}).isEmpty(), "directory rejected");
    check(!dropIsoError({QUrl::fromLocalFile(txtPath)}).isEmpty(), "non-iso rejected");
    check(!dropIsoError({QUrl(QStringLiteral("https://example.com/drop.iso"))}).isEmpty(),
          "remote url rejected");
    check(!dropIsoError({QUrl::fromLocalFile(dir.path()
                                             + QStringLiteral("/missing.iso"))}).isEmpty(),
          "missing iso rejected");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testRecommendations();
    testValidation();
    testIsoAccessibility();
    testDropIsoCheck();
    std::printf("%s: wizardlogic %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
