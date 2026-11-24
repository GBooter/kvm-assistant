#include "isolibrary.h"

#include <QDir>
#include <QFileInfo>

#include <algorithm>

namespace isolibrary {

QStringList defaultScanDirs()
{
    return {QDir::home().filePath(QStringLiteral("Downloads")),
            QDir::home().filePath(QStringLiteral("桌面"))};
}

QVector<IsoEntry> scanDirectories(const QStringList &dirs, int maxEntries,
                                  QStringList *warnings)
{
    QVector<IsoEntry> result;
    for (const QString &dirPath : dirs) {
        QDir dir(dirPath);
        if (!dir.exists()) {
            if (warnings)
                *warnings << QStringLiteral("目录不存在：%1").arg(dirPath);
            continue;
        }
        const QFileInfoList files =
            dir.entryInfoList({QStringLiteral("*.iso"), QStringLiteral("*.ISO")},
                              QDir::Files | QDir::Readable, QDir::Time);
        for (const QFileInfo &file : files) {
            if (maxEntries > 0 && result.size() >= maxEntries)
                return result;
            IsoEntry entry;
            entry.fileName = file.fileName();
            entry.path = file.absoluteFilePath();
            entry.source = QStringLiteral("扫描目录");
            entry.sizeBytes = file.size();
            entry.modified = file.lastModified();
            entry.lastUsedAt = entry.modified;
            result.append(entry);
        }
    }

    std::sort(result.begin(), result.end(), [](const IsoEntry &a, const IsoEntry &b) {
        return a.modified > b.modified;
    });
    return result;
}

QString uniqueVolumeName(const QString &fileName, const QStringList &existing)
{
    QString base = QFileInfo(fileName).fileName().trimmed();
    base.replace(QLatin1Char('/'), QLatin1Char('_'));
    if (base.isEmpty())
        base = QStringLiteral("imported.iso");
    if (!base.endsWith(QStringLiteral(".iso"), Qt::CaseInsensitive))
        base += QStringLiteral(".iso");

    if (!existing.contains(base))
        return base;

    const QString stem = base.left(base.size() - 4);
    for (int index = 1; index < 1000; ++index) {
        const QString candidate = QStringLiteral("%1-%2.iso").arg(stem).arg(index);
        if (!existing.contains(candidate))
            return candidate;
    }
    return base;
}

QString sizeText(qint64 bytes)
{
    constexpr double MiB = 1024.0 * 1024.0;
    constexpr double GiB = 1024.0 * 1024.0 * 1024.0;
    if (bytes >= qint64(GiB))
        return QStringLiteral("%1 GiB").arg(bytes / GiB, 0, 'f', 2);
    return QStringLiteral("%1 MiB").arg(bytes / MiB, 0, 'f', 1);
}

QVector<IsoEntry> cleanupCandidates(const QVector<IsoEntry> &entries, const QDateTime &now,
                                    int daysUnused)
{
    QVector<IsoEntry> result;
    for (const IsoEntry &entry : entries) {
        if (!entry.imported)
            continue;
        const QDateTime last = entry.lastUsedAt.isValid() ? entry.lastUsedAt : entry.modified;
        if (!last.isValid())
            continue;
        if (last.daysTo(now) >= daysUnused)
            result.append(entry);
    }
    return result;
}

} // namespace isolibrary
