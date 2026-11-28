#include "downloadlogic.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>
#include <QUrl>

namespace downloadlogic {

namespace {

constexpr char FALLBACK_FILE_NAME[] = "download.iso";

qint64 numberValue(const QJsonValue &value)
{
    if (value.isDouble())
        return static_cast<qint64>(value.toDouble());
    if (value.isString()) {
        bool ok = false;
        const qint64 parsed = value.toString().toLongLong(&ok);
        if (ok)
            return parsed;
    }
    return 0;
}

QString speedText(qint64 bytesPerSecond)
{
    constexpr double KiB = 1024.0;
    constexpr double MiB = 1024.0 * 1024.0;
    if (bytesPerSecond >= static_cast<qint64>(MiB))
        return QStringLiteral("%1 MiB/s").arg(bytesPerSecond / MiB, 0, 'f', 1);
    if (bytesPerSecond >= static_cast<qint64>(KiB))
        return QStringLiteral("%1 KiB/s").arg(bytesPerSecond / KiB, 0, 'f', 1);
    return QStringLiteral("%1 B/s").arg(bytesPerSecond);
}

} // namespace

bool isSupportedUrl(const QString &url)
{
    if (url.isEmpty())
        return false;
    for (const QChar character : url) {
        if (character.isSpace())
            return false;
    }
    const QString lower = url.toLower();
    return lower.startsWith(QLatin1String("http://"))
           || lower.startsWith(QLatin1String("https://"));
}

QString suggestedFileName(const QString &url)
{
    const QString fallback = QLatin1String(FALLBACK_FILE_NAME);
    if (url.isEmpty())
        return fallback;

    // 用 QUrl 的 path 取最后一段：无路径的 URL（如 https://host）直接回退。
    // 保持完全编码形态再切分，避免 %2F 被提前解码成路径分隔符。
    const QString pathPart = QUrl(url).path(QUrl::FullyEncoded);
    const int slash = pathPart.lastIndexOf(QLatin1Char('/'));
    const QString segment = slash >= 0 ? pathPart.mid(slash + 1) : pathPart;
    if (segment.isEmpty())
        return fallback;

    const QString decoded = QUrl::fromPercentEncoding(segment.toUtf8());
    if (decoded.isEmpty() || decoded.trimmed().isEmpty() || decoded.contains(QLatin1Char('/'))
        || decoded.contains(QLatin1String("..")))
        return fallback;
    return decoded;
}

QStringList buildAria2Args(const DownloadOptions &opt)
{
    QStringList args{
        QStringLiteral("--no-conf=true"),
        QStringLiteral("--enable-rpc=true"),
        QStringLiteral("--rpc-listen-all=false"),
        QStringLiteral("--rpc-allow-origin-all=false"),
        QStringLiteral("--rpc-listen-port=%1").arg(opt.rpcPort),
        QStringLiteral("--rpc-secret=%1").arg(opt.rpcSecret),
        QStringLiteral("--dir=%1").arg(opt.dir),
        QStringLiteral("--continue=true"),
        QStringLiteral("--split=5"),
        QStringLiteral("--max-connection-per-server=5"),
        QStringLiteral("--min-split-size=1M"),
        QStringLiteral("--max-concurrent-downloads=1"),
        QStringLiteral("--file-allocation=none"),
        QStringLiteral("--allow-overwrite=false"),
        QStringLiteral("--auto-file-renaming=false"),
        QStringLiteral("--remote-time=true"),
        QStringLiteral("--summary-interval=0"),
        QStringLiteral("--console-log-level=warn"),
    };

    if (!opt.checksumSha256.isEmpty()) {
        static const QRegularExpression hex64(QStringLiteral("^[0-9a-fA-F]{64}$"));
        if (!hex64.match(opt.checksumSha256).hasMatch())
            return {};
        args << QStringLiteral("--checksum=sha-256=%1").arg(opt.checksumSha256);
        args << QStringLiteral("--check-integrity=true");
    }
    return args;
}

DownloadProgress parseTellStatus(const QByteArray &json)
{
    DownloadProgress progress;
    const QJsonDocument document = QJsonDocument::fromJson(json);
    if (!document.isObject())
        return progress;

    const QJsonObject root = document.object();
    const QJsonValue result = root.value(QStringLiteral("result"));
    const QJsonObject status = result.isObject() ? result.toObject() : root;

    progress.completed = numberValue(status.value(QStringLiteral("completedLength")));
    progress.total = numberValue(status.value(QStringLiteral("totalLength")));
    progress.speed = speedText(numberValue(status.value(QStringLiteral("downloadSpeed"))));
    progress.status = status.value(QStringLiteral("status")).toString();

    if (progress.total > 0) {
        const double ratio = static_cast<double>(progress.completed) * 100.0
                             / static_cast<double>(progress.total);
        progress.percent = qBound(0, static_cast<int>(qRound(ratio)), 100);
    }
    return progress;
}

QJsonArray addUriParams(const QString &url, const QString &fileName)
{
    QJsonArray params{QJsonArray{url}};
    QJsonObject options;
    if (!fileName.isEmpty())
        options.insert(QStringLiteral("out"), fileName);
    params.append(options);
    return params;
}

QString mapDownloadError(const QString &aria2ErrorCode, const QString &message)
{
    if (aria2ErrorCode == QLatin1String("3"))
        return QStringLiteral("资源不存在或地址无效（HTTP 404），请检查下载地址。");
    if (aria2ErrorCode == QLatin1String("9"))
        return QStringLiteral("磁盘空间不足，请清理临时目录或更换存储位置。");
    if (aria2ErrorCode == QLatin1String("13"))
        return QStringLiteral("目标文件已存在，请更换文件名后重试。");
    if (aria2ErrorCode == QLatin1String("19"))
        return QStringLiteral("域名解析失败，请检查网络连接与 DNS 设置。");
    if (aria2ErrorCode == QLatin1String("22"))
        return QStringLiteral("服务器返回异常响应（HTTP 错误），请稍后重试或更换源。");
    if (aria2ErrorCode == QLatin1String("24"))
        return QStringLiteral("鉴权失败，请检查访问权限或 RPC 密钥。");
    if (message.isEmpty())
        return QStringLiteral("下载失败：未知错误");
    return QStringLiteral("下载失败：%1").arg(message);
}

} // namespace downloadlogic
