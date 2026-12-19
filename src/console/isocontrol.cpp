#include "isocontrol.h"

#include <QFileInfo>
#include <QSet>
#include <QStringList>

#include <algorithm>

namespace console {

namespace {

bool looksLikeIso(const QString &path)
{
    return path.endsWith(QStringLiteral(".iso"), Qt::CaseInsensitive);
}

} // namespace

bool domainHasCdrom(const QVector<libvirtdata::DiskInfo> &disks)
{
    for (const auto &disk : disks) {
        if (disk.device == QLatin1String("cdrom"))
            return true;
    }
    return false;
}

QString mountedIsoPath(const QVector<libvirtdata::DiskInfo> &disks)
{
    for (const auto &disk : disks) {
        if (disk.device == QLatin1String("cdrom") && !disk.path.isEmpty())
            return disk.path;
    }
    return QString();
}

QVector<IsoCandidate> collectIsoCandidates(
    const QVector<isolibrary::IsoEntry> &scanned,
    const QVector<libvirtdata::PoolDetail> &pools)
{
    QVector<IsoCandidate> result;
    QSet<QString> seen;

    for (const auto &entry : scanned) {
        if (entry.path.isEmpty() || seen.contains(entry.path))
            continue;
        seen.insert(entry.path);
        result.append(IsoCandidate{entry.path, entry.fileName, entry.source, entry.modified});
    }

    for (const auto &pool : pools) {
        if (!pool.active)
            continue;
        for (const auto &volume : pool.volumes) {
            if (!looksLikeIso(volume.name) || volume.path.isEmpty())
                continue;
            if (seen.contains(volume.path))
                continue;
            seen.insert(volume.path);
            result.append(IsoCandidate{volume.path, volume.name,
                                       QStringLiteral("池内 · %1").arg(pool.name), QDateTime()});
        }
    }

    return result;
}

QVector<IsoCandidate> filterIsoCandidates(const QVector<IsoCandidate> &candidates,
                                          const QString &query)
{
    const QString needle = query.trimmed();
    QVector<IsoCandidate> result;
    for (const auto &candidate : candidates) {
        if (!needle.isEmpty()
            && !candidate.fileName.contains(needle, Qt::CaseInsensitive)
            && !candidate.path.contains(needle, Qt::CaseInsensitive)
            && !candidate.source.contains(needle, Qt::CaseInsensitive)) {
            continue;
        }
        result.append(candidate);
    }

    // 有效修改时间优先、时间新者在前；无效时间（池内卷）稳定排在后面。
    std::stable_sort(result.begin(), result.end(),
                     [](const IsoCandidate &a, const IsoCandidate &b) {
                         const bool aValid = a.modified.isValid();
                         const bool bValid = b.modified.isValid();
                         if (aValid != bValid)
                             return aValid;
                         if (aValid && a.modified != b.modified)
                             return a.modified > b.modified;
                         return false;
                     });
    return result;
}

QString candidateLabel(const IsoCandidate &candidate)
{
    if (candidate.source.isEmpty())
        return candidate.fileName;
    return QStringLiteral("%1  ·  %2").arg(candidate.fileName, candidate.source);
}

bool canChangeMedia(bool hasCdrom, vmstate::PowerState state)
{
    return hasCdrom && state != vmstate::PowerState::Unknown;
}

} // namespace console
