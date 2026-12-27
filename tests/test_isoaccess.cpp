// ISO 对 QEMU 用户的只读访问检测与最小权限 ACL 授权测试。
#include "base/isoaccess.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <cstdio>

static int failures = 0;

static void check(bool ok, const char *what)
{
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    QTemporaryDir dir;
    check(dir.isValid(), "temp dir created");
    const QString isoPath = dir.filePath(QStringLiteral("access-test.iso"));
    QFile iso(isoPath);
    check(iso.open(QIODevice::WriteOnly), "create iso");
    iso.write("iso");
    iso.close();
    QFile::setPermissions(isoPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);

    const isoaccess::AccessInfo before = isoaccess::inspect(isoPath);
    check(before.exists, "iso exists");
    check(before.isIso, "suffix detected");
    check(!before.accessible, "0700 parent is not readable by qemu");
    check(!before.requiresAdmin, "own paths do not require admin");
    check(!before.dirsNeedingGrant.isEmpty(), "dir needs grant");
    check(!before.filesNeedingGrant.isEmpty(), "file needs grant");
    check(!isoaccess::errorText(before).isEmpty(), "error text present");

    if (isoaccess::aclToolAvailable()) {
        QString err;
        check(isoaccess::grantUnprivileged(before, &err), "grant unprivileged succeeds");
        const isoaccess::AccessInfo after = isoaccess::inspect(isoPath);
        check(after.accessible, "accessible after ACL grant");
        check(isoaccess::errorText(after).isEmpty(), "no error after grant");

        // ACL 最小权限：不改变原目录 other 权限位，不授予写权限。
        const QFileInfo di(dir.path());
        check(!(di.permissions() & QFileDevice::ExeOther), "dir other-x stays off");
        const QFileInfo fi(isoPath);
        check(!(fi.permissions() & QFileDevice::WriteOther), "file other-w stays off");
    }

    // 不存在或非 ISO 路径。
    const isoaccess::AccessInfo missing = isoaccess::inspect(dir.filePath(QStringLiteral("nope.iso")));
    check(!missing.exists, "missing file not exists");
    check(!isoaccess::errorText(missing).isEmpty(), "missing error text");

    QTemporaryDir readableDir;
    check(readableDir.isValid(), "readable temp dir");
    const QString readableIso = readableDir.filePath(QStringLiteral("open.iso"));
    QFile openIso(readableIso);
    check(openIso.open(QIODevice::WriteOnly), "create open iso");
    openIso.write("iso");
    openIso.close();
    QFile::setPermissions(readableDir.path(),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner
                              | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                              | QFileDevice::ExeGroup | QFileDevice::ReadOther
                              | QFileDevice::ExeOther);
    QFile::setPermissions(readableIso,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner
                              | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    const isoaccess::AccessInfo open = isoaccess::inspect(readableIso);
    check(open.accessible, "0755 parent + 0644 file directly readable");

    if (failures == 0)
        std::printf("isoaccess: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
