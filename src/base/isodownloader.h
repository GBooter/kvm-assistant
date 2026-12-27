#ifndef ISODOWNLOADER_H
#define ISODOWNLOADER_H

// 一次 ISO 下载的编排：确保 aria2c sidecar 启动 → addUri → 轮询 tellStatus。
// 失败时保留临时文件便于排查；取消时删除任务并清理临时目录。

#include "base/downloadlogic.h"

#include <QObject>
#include <QString>

class Aria2Engine;
class QTimer;

class IsoDownloader : public QObject
{
    Q_OBJECT

public:
    explicit IsoDownloader(QObject *parent = nullptr);
    ~IsoDownloader() override;

    void start(const QString &url, const QString &sha256, const QString &fileName);
    void cancel();

    bool isRunning() const;
    bool aria2Available() const;
    QString downloadDir() const;
    QString filePath() const;

signals:
    void progress(downloadlogic::DownloadProgress progress);
    void finished(bool ok, QString filePath, QString error);

private:
    void poll();
    void complete();
    void fail(const QString &error);
    void cleanupDir(const QString &dir);
    static void cleanupStaleDownloadDirs();

    Aria2Engine *m_engine = nullptr;
    QTimer *m_pollTimer = nullptr;
    QString m_url;
    QString m_sha256;
    QString m_fileName;
    QString m_filePath;
    QString m_gid;
    bool m_active = false;
    bool m_cancelled = false;
    bool m_polling = false;
};

#endif // ISODOWNLOADER_H
