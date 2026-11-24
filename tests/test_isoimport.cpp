#include "base/isolibrary.h"
#include "base/libvirtreader.h"
#include "base/libvirtwriter.h"

#include <libvirt/libvirt.h>
#include <libvirt/virterror.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <cstdio>
#include <cstdlib>

namespace {

constexpr char POOL[] = "m3-test-iso-pool";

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
    return QStringLiteral("/tmp/kvm-assistant-m3-iso");
}

QString sourcePath()
{
    return QStringLiteral("/tmp/m3-test-source.iso");
}

void cleanupAll()
{
    libvirtwrite::deletePool(QLatin1String(POOL), true, nullptr);
    QDir(baseDir()).removeRecursively();
    QFile::remove(sourcePath());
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

    QFile iso(sourcePath());
    if (!iso.open(QIODevice::WriteOnly)) {
        *error = QStringLiteral("无法创建测试 ISO");
        return false;
    }
    iso.write(QByteArray(1024 * 1024, 'i'));
    iso.close();

    if (!libvirtwrite::defineDirectoryPool(QLatin1String(POOL), baseDir(), error))
        return false;
    return true;
}

bool poolHasVolume(const QString &name)
{
    virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
    if (!conn)
        return false;
    QString error;
    const QVector<libvirtdata::PoolDetail> pools = libvirtdata::readPools(conn, &error);
    virConnectClose(conn);
    for (const libvirtdata::PoolDetail &pool : pools) {
        if (pool.name != QLatin1String(POOL))
            continue;
        for (const libvirtdata::PoolVolumeInfo &volume : pool.volumes) {
            if (volume.name == name)
                return true;
        }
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

    int progressCalls = 0;
    const auto progress = [&progressCalls](int, const QString &) { ++progressCalls; };

    QString importedPath;
    check(libvirtwrite::importIsoToPool(QLatin1String(POOL), sourcePath(), progress, {},
                                        &importedPath, &error),
          "import iso to pool");
    check(progressCalls > 0, "import progress reported");
    check(!importedPath.isEmpty(), "imported path returned");
    check(importedPath.startsWith(baseDir() + QLatin1Char('/')), "imported into pool");
    check(QFileInfo::exists(importedPath), "imported volume file exists");
    check(QFileInfo(importedPath).size() == QFileInfo(sourcePath()).size(),
          "imported size matches source");
    check(poolHasVolume(QStringLiteral("m3-test-source.iso")), "pool lists imported iso");
    check(QFileInfo::exists(sourcePath()), "original iso kept after import");

    // 同名再导入应自动追加后缀。
    QString secondPath;
    check(libvirtwrite::importIsoToPool(QLatin1String(POOL), sourcePath(), progress, {},
                                        &secondPath, &error),
          "second import with same name");
    check(secondPath != importedPath, "second import path differs");
    check(poolHasVolume(QStringLiteral("m3-test-source-1.iso")), "suffix -1 volume created");

    check(libvirtwrite::deleteIsoVolume(QLatin1String(POOL),
                                        QStringLiteral("m3-test-source.iso"), &error),
          "delete imported iso volume");
    check(!poolHasVolume(QStringLiteral("m3-test-source.iso")), "deleted volume gone");
    check(QFileInfo::exists(sourcePath()), "original iso still exists after cleanup");

    check(!libvirtwrite::deleteIsoVolume(QLatin1String(POOL), QStringLiteral("not-an-iso"),
                                         &error),
          "non-iso volume deletion refused");
    check(error.contains(QStringLiteral("ISO")), "non-iso error message");

    cleanupAll();
    check(!QDir(baseDir()).exists(), "test pool dir removed");

    std::printf("%s: isoimport %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
