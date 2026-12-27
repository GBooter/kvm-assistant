#ifndef ARIA2ENGINE_H
#define ARIA2ENGINE_H

// aria2c sidecar 生命周期管理：选本地端口、生成 RPC secret、启动/停止 QProcess。
// 只做进程调用，不链接 aria2 任何库。

#include <QObject>
#include <QString>

class Aria2Client;
class QProcess;

class Aria2Engine : public QObject
{
    Q_OBJECT

public:
    explicit Aria2Engine(QObject *parent = nullptr);
    ~Aria2Engine() override;

    static QString tempRootDir();
    bool available() const;
    // 启动 sidecar 并等待 RPC 端口可连（最多 5 秒）。checksumSha256 可空。
    bool start(QString *error, const QString &checksumSha256 = QString());
    void stop();

    QString downloadDir() const;
    int rpcPort() const;
    QString secret() const;
    bool isRunning() const;

    Aria2Client *client() const;

private:
    int pickFreePort() const;

    QProcess *m_process = nullptr;
    Aria2Client *m_client = nullptr;
    QString m_downloadDir;
    QString m_secret;
    int m_rpcPort = 0;
    bool m_running = false;
};

#endif // ARIA2ENGINE_H
