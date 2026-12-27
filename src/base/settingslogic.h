#ifndef KVM_ASSISTANT_SETTINGSLOGIC_H
#define KVM_ASSISTANT_SETTINGSLOGIC_H

// 设置项的纯逻辑（M1-⑧）：目录去重合并、ISO 起始目录、默认池回退、扫描目录文本解析。
// 头文件内联，避免为纯函数改动十余个测试目标的源列表。

#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QStringList>

namespace settingslogic {

inline QString normalizedDir(const QString &path)
{
    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty())
        return QString();
    return QDir::cleanPath(trimmed);
}

// 规范化扫描目录：去空、去重、cleanPath，保持首次出现顺序（不追加任何默认目录）。
inline QStringList normalizeScanDirs(const QStringList &dirs)
{
    QStringList result;
    for (const QString &raw : dirs) {
        const QString dir = normalizedDir(raw);
        if (!dir.isEmpty() && !result.contains(dir))
            result << dir;
    }
    return result;
}

// 镜像库实际扫描目录（唯一来源）：
// 1) 配置列表非空 → 按配置扫描（不再隐式追加默认目录）；
// 2) 用户已显式保存过（含删空，initialized=true）→ 返回空列表；
// 3) 尚未初始化 → 旧版 QSettings 遗留目录；再否则回退首次默认目录（可见行）。
inline QStringList effectiveScanDirs(const QStringList &configured,
                                     const QStringList &legacy,
                                     const QStringList &defaults,
                                     bool initialized)
{
    const QStringList explicitDirs = normalizeScanDirs(configured);
    if (!explicitDirs.isEmpty())
        return explicitDirs;
    if (initialized)
        return QStringList();
    const QStringList legacyDirs = normalizeScanDirs(legacy);
    if (!legacyDirs.isEmpty())
        return legacyDirs;
    return normalizeScanDirs(defaults);
}

// 依次合并「内置默认 → DConfig 配置 → 旧 QSettings 遗留」，去空、去重、保持首次出现顺序。
inline QStringList mergeScanDirs(const QStringList &defaults, const QStringList &configured,
                                 const QStringList &legacy)
{
    QStringList result;
    for (const QStringList *list : {&defaults, &configured, &legacy}) {
        for (const QString &raw : *list) {
            const QString dir = normalizedDir(raw);
            if (!dir.isEmpty() && !result.contains(dir))
                result << dir;
        }
    }
    return result;
}

// 配置目录存在时作为文件对话框起始目录，否则回退（通常是 home）。
inline QString isoStartDir(const QString &configured, const QString &fallback)
{
    const QString dir = normalizedDir(configured);
    if (!dir.isEmpty() && QFileInfo(dir).isDir())
        return dir;
    return fallback;
}

// 配置池可用则优先；否则 default；再否则首个可用池；无池返回空。
inline QString resolveDefaultPool(const QString &configured, const QStringList &available)
{
    const QString name = configured.trimmed();
    if (!name.isEmpty() && available.contains(name))
        return name;
    if (available.contains(QStringLiteral("default")))
        return QStringLiteral("default");
    return available.isEmpty() ? QString() : available.first();
}

// 设置页「每行一个目录」文本 → 规范化去重列表（旧版 TextArea 兼容入口）。
inline QStringList parseScanDirs(const QString &text)
{
    return normalizeScanDirs(text.split(QLatin1Char('\n')));
}

} // namespace settingslogic

#endif // KVM_ASSISTANT_SETTINGSLOGIC_H
