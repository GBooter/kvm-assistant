#include "poolpolicy.h"

namespace poolpolicy {

namespace {

constexpr qint64 GiB = 1024LL * 1024 * 1024;

} // namespace

QString nameError(const QString &name, const QStringList &existingNames)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return QStringLiteral("存储池名称不能为空");
    if (trimmed.size() > 64)
        return QStringLiteral("存储池名称不能超过 64 个字符");
    if (trimmed.contains(QLatin1Char('/')) || trimmed.contains(QLatin1Char(' ')))
        return QStringLiteral("存储池名称不能包含斜杠或空格");
    if (existingNames.contains(trimmed))
        return QStringLiteral("存储池名称已存在：%1").arg(trimmed);
    return QString();
}

QString pathError(const QString &path, const QStringList &existingPaths)
{
    if (path.trimmed().isEmpty())
        return QStringLiteral("存储目录不能为空");
    if (!path.startsWith(QLatin1Char('/')))
        return QStringLiteral("存储目录必须是绝对路径");
    if (existingPaths.contains(path))
        return QStringLiteral("已有存储池使用该目录：%1").arg(path);
    return QString();
}

QString deleteBlocker(const libvirtdata::PoolDetail &pool)
{
    QStringList references;
    for (const libvirtdata::PoolVolumeInfo &volume : pool.volumes) {
        for (const QString &domain : volume.usedBy) {
            const QString entry = QStringLiteral("%1（%2）").arg(domain, volume.name);
            if (!references.contains(entry))
                references << entry;
        }
    }
    if (references.isEmpty())
        return QString();
    return QStringLiteral("存储池「%1」仍被虚拟机引用，不能删除：%2")
        .arg(pool.name, references.join(QStringLiteral("；")));
}

QString usageSummary(const libvirtdata::PoolDetail &pool)
{
    const QString path = pool.path.isEmpty() ? QStringLiteral("（无路径）") : pool.path;
    return QStringLiteral("%1 ｜ 可用 %2 GiB / 共 %3 GiB ｜ 卷 %4 个")
        .arg(path)
        .arg(pool.availableGiB)
        .arg(pool.capacityGiB)
        .arg(pool.volumes.size());
}

} // namespace poolpolicy
