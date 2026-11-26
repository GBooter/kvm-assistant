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

// 设置页「每行一个目录」文本 → 规范化去重列表。
inline QStringList parseScanDirs(const QString &text)
{
    return mergeScanDirs(QStringList(), text.split(QLatin1Char('\n')), QStringList());
}

} // namespace settingslogic

#endif // KVM_ASSISTANT_SETTINGSLOGIC_H
