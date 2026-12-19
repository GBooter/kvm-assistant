#include "base/isolibrary.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QThread>

#include <cstdio>

using namespace isolibrary;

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

static bool makeFile(const QString &path, int size)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    QByteArray data(size, 'x');
    return file.write(data) == size;
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QTemporaryDir temp;
    check(temp.isValid(), "temp dir created");
    const QString newer = temp.filePath(QStringLiteral("newer.iso"));
    const QString older = temp.filePath(QStringLiteral("older.ISO"));
    // 先建旧文件并尝试回拨 mtime；某些文件系统/容器不支持 setFileTime，
    // 此时用 1.1s 写入时间差兜底，避免两文件同秒导致 mtime 排序不稳定（P7 环境修正）。
    check(makeFile(older, 2048), "older iso created");
    bool aged = false;
    if (QFile::exists(older)) {
        QFile file(older);
        if (file.open(QIODevice::ReadWrite))
            aged = file.setFileTime(QDateTime::currentDateTime().addDays(-2),
                                     QFileDevice::FileModificationTime);
    }
    if (!aged)
        QThread::msleep(1100);
    check(makeFile(newer, 1024) && makeFile(temp.filePath(QStringLiteral("note.txt")), 10),
          "newer iso and non iso created");

    QStringList warnings;
    const QVector<IsoEntry> entries =
        scanDirectories({temp.path(), QStringLiteral("/nonexistent-iso-dir")}, 10, &warnings);
    check(entries.size() == 2, "only iso files scanned");
    check(entries.first().fileName == QLatin1String("newer.iso"), "sorted by mtime desc");
    check(entries.last().fileName == QLatin1String("older.ISO"), "uppercase iso included");
    check(!warnings.isEmpty(), "missing dir warned");

    const QVector<IsoEntry> limited = scanDirectories({temp.path()}, 1, nullptr);
    check(limited.size() == 1, "max entries respected");

    check(uniqueVolumeName(QStringLiteral("a.iso"), {}) == QLatin1String("a.iso"),
          "unique name unchanged");
    check(uniqueVolumeName(QStringLiteral("a.iso"), {QStringLiteral("a.iso")})
              == QLatin1String("a-1.iso"),
          "unique name suffix 1");
    check(uniqueVolumeName(QStringLiteral("a.iso"),
                           {QStringLiteral("a.iso"), QStringLiteral("a-1.iso")})
              == QLatin1String("a-2.iso"),
          "unique name suffix 2");
    check(uniqueVolumeName(QStringLiteral("dir/x.iso"), {}) == QLatin1String("x.iso"),
          "base name used");
    check(uniqueVolumeName(QStringLiteral("x"), {}) == QLatin1String("x.iso"),
          "iso extension appended");

    check(sizeText(2LL * 1024 * 1024 * 1024).contains(QStringLiteral("GiB")), "size GiB");
    check(sizeText(5LL * 1024 * 1024).contains(QStringLiteral("MiB")), "size MiB");

    const QDateTime now = QDateTime::currentDateTime();
    IsoEntry oldImported;
    oldImported.imported = true;
    oldImported.lastUsedAt = now.addDays(-100);
    IsoEntry recentImported;
    recentImported.imported = true;
    recentImported.lastUsedAt = now.addDays(-1);
    IsoEntry oldLocal;
    oldLocal.imported = false;
    oldLocal.lastUsedAt = now.addDays(-100);

    const QVector<IsoEntry> candidates =
        cleanupCandidates({oldImported, recentImported, oldLocal}, now, 90);
    check(candidates.size() == 1, "only old imported candidate");
    check(candidates.first().imported, "candidate imported flag");

    std::printf("%s: isolibrary %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
