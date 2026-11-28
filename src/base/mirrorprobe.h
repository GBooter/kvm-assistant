#ifndef MIRRORPROBE_H
#define MIRRORPROBE_H

// 镜像可用性探测：对全部候选镜像并发发送 HEAD 请求（InRelease + Packages.gz），
// 8 秒超时，失败不抛异常、不崩溃；结果通过 finished 信号回主线程。

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QVector>

class QNetworkAccessManager;

struct MirrorProbeResult {
    QString id;
    bool metadataOk = false;
    bool packageIndexOk = false;
    int latencyMs = -1;
};

class MirrorProbe : public QObject
{
    Q_OBJECT

public:
    explicit MirrorProbe(QObject *parent = nullptr);
    ~MirrorProbe() override;

    static int timeoutMs();
    bool isRunning() const;
    // 发起一次全量探测；已有探测在跑时忽略。
    void probe();

signals:
    void finished(const QVector<MirrorProbeResult> &results);

private:
    QNetworkAccessManager *m_manager = nullptr;
    QElapsedTimer m_timer;
    QVector<MirrorProbeResult> m_results;
    QVector<int> m_remaining;
    int m_pending = 0;
    bool m_running = false;
};

#endif // MIRRORPROBE_H
