#include "prefetchlogic.h"

#include <QRegularExpression>

namespace prefetchlogic {

namespace {

bool isHttpUri(const QString &uri)
{
    const QString lower = uri.toLower();
    return lower.startsWith(QLatin1String("http://"))
           || lower.startsWith(QLatin1String("https://"));
}

} // namespace

QVector<PrefetchItem> parsePrintUris(const QString &stdout)
{
    QVector<PrefetchItem> items;
    const QStringList lines = stdout.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        // apt 会夹带 "Need to get ..." / "WARNING: ..." 等非 URI 行，只认单引号开头的。
        if (!line.startsWith(QLatin1Char('\'')))
            continue;
        const int close = line.indexOf(QLatin1Char('\''), 1);
        if (close <= 1)
            continue;
        const QString uri = line.mid(1, close - 1);
        if (!isHttpUri(uri))
            continue;

        const QStringList fields =
            line.mid(close + 1).trimmed().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (fields.isEmpty())
            continue;
        const QString fileName = fields.at(0);
        // 只允许裸文件名写入缓存目录；`/` 与 `.`/`..` 一律丢弃（纵深防御）。
        if (fileName.isEmpty() || fileName.contains(QLatin1Char('/'))
            || fileName == QLatin1String(".") || fileName == QLatin1String(".."))
            continue;

        PrefetchItem item;
        item.uri = uri;
        item.fileName = fileName;
        if (fields.size() >= 2) {
            bool ok = false;
            const qint64 size = fields.at(1).toLongLong(&ok);
            item.size = ok ? size : 0;
        }
        if (fields.size() >= 3)
            item.hash = fields.at(2);
        items << item;
    }
    return items;
}

bool shouldSkip(const QString &fileName, qint64 size, bool existsInCache)
{
    Q_UNUSED(size)
    if (fileName.isEmpty())
        return true;   // 无文件名无法定位缓存
    return existsInCache;
}

QString renderAria2Input(const QVector<PrefetchItem> &items, const QString &cacheDir)
{
    // cacheDir 由 aria2c 的 --dir 提供；输入文件只写文件名，避免可写任意路径。
    Q_UNUSED(cacheDir)
    QStringList blocks;
    for (const PrefetchItem &item : items) {
        blocks << item.uri + QLatin1Char('\n') + QStringLiteral("  out=") + item.fileName;
    }
    if (blocks.isEmpty())
        return QString();
    return blocks.join(QLatin1String("\n\n")) + QLatin1Char('\n');
}

QStringList buildPrefetchArgs(const QString &cacheDir, const QString &inputFile)
{
    return {
        QStringLiteral("--no-conf=true"),
        QStringLiteral("--dir=%1").arg(cacheDir),
        QStringLiteral("-i"), inputFile,
        QStringLiteral("--split=5"),
        QStringLiteral("--max-connection-per-server=5"),
        QStringLiteral("--min-split-size=1M"),
        QStringLiteral("--max-concurrent-downloads=5"),
        QStringLiteral("--file-allocation=none"),
        QStringLiteral("--auto-file-renaming=false"),
        QStringLiteral("--allow-overwrite=false"),
        QStringLiteral("--continue=true"),
        QStringLiteral("--summary-interval=0"),
        QStringLiteral("--console-log-level=warn"),
    };
}

QString packageListArg(const QStringList &packages)
{
    if (packages.isEmpty())
        return QString();
    static const QRegularExpression re(QStringLiteral("^[a-z0-9][a-z0-9+.-]*$"));
    QStringList valid;
    for (const QString &pkg : packages) {
        if (!re.match(pkg).hasMatch())
            return QString();
        valid << pkg;
    }
    return valid.join(QLatin1Char(' '));
}

} // namespace prefetchlogic
