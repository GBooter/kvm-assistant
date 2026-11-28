#ifndef ARIA2CLIENT_H
#define ARIA2CLIENT_H

// aria2c JSON-RPC 2.0 客户端：纯 HTTP POST，不链接 aria2 任何库。
// 所有调用异步，单次调用 8 秒超时后回调失败。

#include <QByteArray>
#include <QJsonArray>
#include <QJsonValue>
#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>

class QNetworkAccessManager;

class Aria2Client : public QObject
{
    Q_OBJECT

public:
    using GidCallback = std::function<void(bool ok, QString gid, QString error)>;
    using JsonCallback = std::function<void(bool ok, QByteArray json, QString error)>;
    using StatusCallback = std::function<void(bool ok, QString error)>;

    explicit Aria2Client(QObject *parent = nullptr);

    void setEndpoint(const QUrl &rpcUrl, const QString &secret);
    QUrl endpoint() const;
    bool hasEndpoint() const;

    void addUri(const QString &url, const QString &fileName, GidCallback callback);
    void tellStatus(const QString &gid, JsonCallback callback);
    void pause(const QString &gid, StatusCallback callback);
    void unpause(const QString &gid, StatusCallback callback);
    void removeDownload(const QString &gid, StatusCallback callback);

private:
    using RawCallback =
        std::function<void(bool ok, const QJsonValue &result, const QString &error)>;

    void call(const QString &method, const QJsonArray &params, RawCallback callback);

    QNetworkAccessManager *m_manager = nullptr;
    QUrl m_endpoint;
    QString m_secret;
    int m_nextId = 1;
};

#endif // ARIA2CLIENT_H
