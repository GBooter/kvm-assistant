#include "mirrorlogic.h"

#include <QRegularExpression>
#include <QStringList>

namespace mirrorlogic {

QVector<MirrorInfo> candidateMirrors()
{
    return {
        {QStringLiteral("official"), QStringLiteral("官方源"),
         QStringLiteral("https://community-packages.deepin.com/beige")},
        {QStringLiteral("ustc"), QStringLiteral("中科大"),
         QStringLiteral("https://mirrors.ustc.edu.cn/deepin/beige")},
        {QStringLiteral("huawei"), QStringLiteral("华为云"),
         QStringLiteral("https://repo.huaweicloud.com/deepin/beige")},
        {QStringLiteral("tuna"), QStringLiteral("清华 TUNA"),
         QStringLiteral("https://mirrors.tuna.tsinghua.edu.cn/deepin/beige")},
    };
}

bool isAllowedMirrorBase(const QString &base)
{
    // 严格全等匹配：https、无空格、无查询参数的约束由固定字面量天然满足，
    // 同时杜绝 "https://evil.example/beige" 或大小写/尾斜杠变体进入写入路径。
    for (const MirrorInfo &mirror : candidateMirrors()) {
        if (mirror.baseUrl == base)
            return true;
    }
    return false;
}

QString inReleaseUrl(const QString &base)
{
    return base + QStringLiteral("/dists/crimson/InRelease");
}

QString packagesIndexUrl(const QString &base)
{
    return base + QStringLiteral("/dists/crimson/main/binary-amd64/Packages.gz");
}

QString rewriteSourcesList(const QString &text, const QString &newBase)
{
    if (!isAllowedMirrorBase(newBase))
        return QString();

    static const QRegularExpression whitespace(QStringLiteral("\\s+"));
    const QString replacement = newBase + QLatin1Char('/');

    QStringList lines = text.split(QLatin1Char('\n'));
    bool changed = false;
    for (QString &line : lines) {
        const QString trimmed = line.trimmed();
        // 注释行与空行原样保留。
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#')))
            continue;

        const QStringList fields = trimmed.split(whitespace, Qt::SkipEmptyParts);
        // 至少需要 type url suite 三段；只处理 deb / deb-src。
        if (fields.size() < 3)
            continue;
        if (fields.at(0) != QLatin1String("deb") && fields.at(0) != QLatin1String("deb-src"))
            continue;
        // 只改 crimson（deepin 25）源，其它发行版/源行保持原样。
        if (fields.at(2) != QLatin1String("crimson"))
            continue;

        QStringList rewritten = fields;
        rewritten[1] = replacement;
        const int indent = qMax(0, static_cast<int>(line.indexOf(trimmed)));
        line = line.left(indent) + rewritten.join(QLatin1Char(' '));
        changed = true;
    }
    return changed ? lines.join(QLatin1Char('\n')) : QString();
}

} // namespace mirrorlogic
