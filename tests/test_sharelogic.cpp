#include "base/sharelogic.h"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QThread>

#include <cstdio>

using namespace sharelogic;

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

static void testShareName()
{
    check(shareName(QStringLiteral("m2-test-vm")) == QLatin1String("kvm-assistant-m2-test-vm"),
          "normal share name");
    const QString weird = shareName(QStringLiteral("vm 1/中文"));
    check(weird.startsWith(QLatin1String("kvm-assistant-")), "share name prefix");
    check(weird.size() <= 32, "share name length capped");
    for (const QChar c : weird) {
        const ushort u = c.unicode();
        const bool ok = (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z')
                        || (u >= '0' && u <= '9') || c == QLatin1Char('-')
                        || c == QLatin1Char('_') || c == QLatin1Char('.');
        check(ok, "share name sanitized");
    }
    check(shareName(QString()) == QLatin1String("kvm-assistant-share"), "empty share name fallback");
}

static void testAddresses()
{
    check(smbUrl(QStringLiteral("10.0.122.1"), QStringLiteral("kvm-a"))
              == QLatin1String("smb://10.0.122.1/kvm-a"), "smb url");
    check(windowsUncPath(QStringLiteral("10.0.122.1"), QStringLiteral("kvm-a"))
              == QLatin1String("\\\\10.0.122.1\\kvm-a"), "windows unc path");
    check(smbUrl(QString(), QStringLiteral("kvm-a")).isEmpty(), "empty host yields empty url");
}

static void testUsershareArgs()
{
    const QStringList rw = usershareAddArgs(QStringLiteral("kvm-a"), QStringLiteral("/tmp/a"), false);
    check(rw.contains(QStringLiteral("Everyone:F")) && rw.contains(QStringLiteral("guest_ok=y")),
          "read-write usershare args");
    check(rw.value(0) == QLatin1String("usershare") && rw.value(1) == QLatin1String("add"),
          "usershare add command");

    const QStringList ro = usershareAddArgs(QStringLiteral("kvm-a"), QStringLiteral("/tmp/a"), true);
    check(ro.contains(QStringLiteral("Everyone:R")), "read-only usershare args");

    const QStringList del = usershareDeleteArgs(QStringLiteral("kvm-a"));
    check(del == QStringList({QStringLiteral("usershare"), QStringLiteral("delete"),
                              QStringLiteral("kvm-a")}),
          "usershare delete command");
}

static void testFolderValidation()
{
    QTemporaryDir dir;
    check(dir.isValid(), "temp dir");
    QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                        | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                                        | QFileDevice::ExeGroup | QFileDevice::ReadOther
                                        | QFileDevice::ExeOther);
    check(validateFolder(dir.path(), true).isEmpty(), "0755 dir readable by guest");
    check(!validateFolder(dir.path(), false).isEmpty(), "0755 dir not writable by guest");

    QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                        | QFileDevice::ExeOwner);
    check(!validateFolder(dir.path(), true).isEmpty(), "0700 dir rejected");
    check(!validateFolder(QStringLiteral("relative/path"), true).isEmpty(), "relative path rejected");
    check(!validateFolder(QStringLiteral("/nonexistent/kvm-assistant"), true).isEmpty(),
          "missing dir rejected");
}

static void testPersistence()
{
    check(setSpiceFolder(QStringLiteral("m2-test-share"), QStringLiteral("/tmp/a")),
          "save spice folder");
    check(spiceFolder(QStringLiteral("m2-test-share")) == QLatin1String("/tmp/a"), "load spice folder");
    check(setSmbFolder(QStringLiteral("m2-test-share"), QStringLiteral("/tmp/b")), "save smb folder");
    check(smbFolder(QStringLiteral("m2-test-share")) == QLatin1String("/tmp/b"), "load smb folder");
    check(setSpiceFolder(QStringLiteral("m2-test-share"), QString()), "clear spice folder");
    check(spiceFolder(QStringLiteral("m2-test-share")).isEmpty(), "cleared spice folder");
    check(setSmbFolder(QStringLiteral("m2-test-share"), QString()), "clear smb folder");
    check(smbFolder(QStringLiteral("m2-test-share")).isEmpty(), "cleared smb folder");
    check(!setSpiceFolder(QString(), QStringLiteral("/tmp/a")), "empty domain rejected");
}

int main(int argc, char *argv[])
{
    QTemporaryDir configDir;
    qputenv("XDG_CONFIG_HOME", configDir.path().toUtf8());
    QCoreApplication app(argc, argv);

    testShareName();
    testAddresses();
    testUsershareArgs();
    testFolderValidation();
    testPersistence();

    std::printf("%s: sharelogic %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
