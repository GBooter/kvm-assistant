#include "isodownloader.h"

#include "aria2client.h"
#include "aria2engine.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

namespace {

QString errorCodeText(const QJsonObject &status)
{
    const QJsonValue value = status.value(QStringLiteral("errorCode"));
    if (value.isDouble())
        return QString::number(static_cast<qint64>(value.toDouble()));
    return value.toString();
}

} // namespace

IsoDownloader::IsoDownloader(QObject *parent)
    : QObject(parent)
    , m_engine(new Aria2Engine(this))
    , m_pollTimer(new QTimer(this))
{
    m_pollTimer->setInterval(500);
    connect(m_pollTimer, &QTimer::timeout, this, &IsoDownloader::poll);
}

IsoDownloader::~IsoDownloader()
{
    m_pollTimer->stop();
    if (m_engine)
        m_engine->stop();
}

bool IsoDownloader::isRunning() const
{
    return m_active;
}

bool IsoDownloader::aria2Available() const
{
    return m_engine && m_engine->available();
}

QString IsoDownloader::downloadDir() const
{
    return m_engine ? m_engine->downloadDir() : QString();
}

QString IsoDownloader::filePath() const
{
    return m_filePath;
}

void IsoDownloader::start(const QString &url, const QString &sha256, const QString &fileName)
{
    if (m_active)
        return;

    m_pollTimer->stop();
    m_polling = false;
    m_cancelled = false;
    m_gid.clear();
    m_filePath.clear();
    m_url = url.trimmed();
    m_sha256 = sha256.trimmed();

    if (!downloadlogic::isSupportedUrl(m_url)) {
        emit finished(false, QString(), QStringLiteral("仅支持 http:// 或 https:// 下载地址"));
        return;
    }

    QString name = fileName.trimmed();
    if (name.isEmpty())
        name = downloadlogic::suggestedFileName(m_url);
    name = QFileInfo(name).fileName();
    if (name.isEmpty() || name.contains(QLatin1String("..")))
        name = downloadlogic::suggestedFileName(m_url);
    m_fileName = name;

    QString error;
    if (!m_engine->start(&error, m_sha256)) {
        emit finished(false, QString(), error);
        return;
    }

    m_filePath = m_engine->downloadDir() + QLatin1Char('/') + m_fileName;
    m_active = true;

    m_engine->client()->addUri(m_url, m_fileName, [this](bool ok, QString gid, QString err) {
        if (!m_active || m_cancelled)
            return;
        if (!ok) {
            fail(err);
            return;
        }
        if (gid.isEmpty()) {
            fail(QStringLiteral("aria2 未返回任务 ID"));
            return;
        }
        m_gid = gid;
        m_pollTimer->start();
        poll();
    });
}

void IsoDownloader::poll()
{
    if (!m_active || m_cancelled || m_gid.isEmpty() || m_polling)
        return;

    m_polling = true;
    m_engine->client()->tellStatus(m_gid, [this](bool ok, QByteArray json, QString err) {
        m_polling = false;
        if (!m_active || m_cancelled)
            return;
        if (!ok) {
            fail(err);
            return;
        }

        const downloadlogic::DownloadProgress progress = downloadlogic::parseTellStatus(json);
        emit this->progress(progress);

        if (progress.status == QLatin1String("complete")) {
            complete();
            return;
        }
        if (progress.status == QLatin1String("error")
            || progress.status == QLatin1String("removed")) {
            const QJsonObject status = QJsonDocument::fromJson(json).object();
            fail(downloadlogic::mapDownloadError(
                errorCodeText(status),
                status.value(QStringLiteral("errorMessage")).toString()));
        }
    });
}

void IsoDownloader::complete()
{
    m_active = false;
    m_pollTimer->stop();
    m_gid.clear();

    const QString path = m_filePath;
    m_engine->stop();
    emit finished(true, path, QString());
}

void IsoDownloader::fail(const QString &error)
{
    m_active = false;
    m_pollTimer->stop();
    m_polling = false;

    const QString gid = m_gid;
    m_gid.clear();
    if (!gid.isEmpty() && m_engine->isRunning())
        m_engine->client()->removeDownload(gid, nullptr);
    m_engine->stop();

    // 失败保留临时文件：UI 会展示路径，便于排查。
    qWarning("ISO 下载失败：%s（文件：%s）", qUtf8Printable(error),
             qUtf8Printable(m_filePath));
    emit finished(false, m_filePath, error);
}

void IsoDownloader::cancel()
{
    if (!m_active) {
        m_engine->stop();
        return;
    }

    m_cancelled = true;
    m_active = false;
    m_pollTimer->stop();
    m_polling = false;

    const QString gid = m_gid;
    m_gid.clear();
    if (!gid.isEmpty() && m_engine->isRunning()) {
        m_engine->client()->pause(gid, nullptr);
        m_engine->client()->removeDownload(gid, nullptr);
    }
    m_engine->stop();
    cleanupDir();

    emit finished(false, m_filePath, QStringLiteral("已取消下载"));
}

void IsoDownloader::cleanupDir()
{
    const QString dir = m_engine->downloadDir();
    if (!dir.isEmpty() && QDir(dir).exists())
        QDir(dir).removeRecursively();
}
