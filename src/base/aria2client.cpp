#include "aria2client.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

#include <memory>

namespace {
constexpr int RPC_TIMEOUT_MS = 8000;
}

Aria2Client::Aria2Client(QObject *parent)
    : QObject(parent)
    , m_manager(new QNetworkAccessManager(this))
{
}

void Aria2Client::setEndpoint(const QUrl &rpcUrl, const QString &secret)
{
    m_endpoint = rpcUrl;
    m_secret = secret;
}

QUrl Aria2Client::endpoint() const
{
    return m_endpoint;
}

bool Aria2Client::hasEndpoint() const
{
    return m_endpoint.isValid() && !m_endpoint.isEmpty();
}

void Aria2Client::addUri(const QString &url, const QString &fileName, GidCallback callback)
{
    QJsonArray params{url};
    QJsonObject options;
    if (!fileName.isEmpty())
        options.insert(QStringLiteral("out"), fileName);
    params.append(options);

    call(QStringLiteral("aria2.addUri"), params,
         [callback](bool ok, const QJsonValue &result, const QString &error) {
             if (!callback)
                 return;
             if (!ok) {
                 callback(false, QString(), error);
                 return;
             }
             callback(true, result.toString(), QString());
         });
}

void Aria2Client::tellStatus(const QString &gid, JsonCallback callback)
{
    call(QStringLiteral("aria2.tellStatus"), QJsonArray{gid},
         [callback](bool ok, const QJsonValue &result, const QString &error) {
             if (!callback)
                 return;
             if (!ok) {
                 callback(false, QByteArray(), error);
                 return;
             }
             if (!result.isObject()) {
                 callback(false, QByteArray(), QStringLiteral("ARIA2 RPC 响应格式错误"));
                 return;
             }
             const QByteArray json =
                 QJsonDocument(result.toObject()).toJson(QJsonDocument::Compact);
             callback(true, json, QString());
         });
}

void Aria2Client::pause(const QString &gid, StatusCallback callback)
{
    call(QStringLiteral("aria2.pause"), QJsonArray{gid},
         [callback](bool ok, const QJsonValue &, const QString &error) {
             if (callback)
                 callback(ok, error);
         });
}

void Aria2Client::unpause(const QString &gid, StatusCallback callback)
{
    call(QStringLiteral("aria2.unpause"), QJsonArray{gid},
         [callback](bool ok, const QJsonValue &, const QString &error) {
             if (callback)
                 callback(ok, error);
         });
}

void Aria2Client::removeDownload(const QString &gid, StatusCallback callback)
{
    call(QStringLiteral("aria2.remove"), QJsonArray{gid},
         [callback](bool ok, const QJsonValue &, const QString &error) {
             if (callback)
                 callback(ok, error);
         });
}

void Aria2Client::call(const QString &method, const QJsonArray &params, RawCallback callback)
{
    if (!hasEndpoint()) {
        if (callback)
            callback(false, QJsonValue(), QStringLiteral("ARIA2 RPC 地址未配置"));
        return;
    }

    QJsonArray withToken;
    if (!m_secret.isEmpty())
        withToken.append(QStringLiteral("token:%1").arg(m_secret));
    for (const QJsonValue &value : params)
        withToken.append(value);

    const QJsonObject payload{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), m_nextId++},
        {QStringLiteral("method"), method},
        {QStringLiteral("params"), withToken},
    };

    QNetworkRequest request(m_endpoint);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setTransferTimeout(RPC_TIMEOUT_MS);

    QNetworkReply *reply =
        m_manager->post(request, QJsonDocument(payload).toJson(QJsonDocument::Compact));

    // 一次调用只回调一次：超时与 finished 可能同时到达。
    auto done = std::make_shared<bool>(false);
    auto complete = [done, callback](bool ok, const QJsonValue &result, const QString &error) {
        if (*done)
            return;
        *done = true;
        if (callback)
            callback(ok, result, error);
    };

    auto *timer = new QTimer(reply);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, reply, [reply, complete] {
        reply->abort();
        complete(false, QJsonValue(), QStringLiteral("ARIA2 RPC 调用超时"));
    });
    timer->start(RPC_TIMEOUT_MS);

    connect(reply, &QNetworkReply::finished, this, [reply, complete] {
        const QString networkError = reply->errorString();
        const QByteArray body = reply->readAll();
        reply->deleteLater();

        if (reply->error() == QNetworkReply::OperationCanceledError) {
            complete(false, QJsonValue(), QStringLiteral("ARIA2 RPC 调用超时"));
            return;
        }

        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            complete(false, QJsonValue(),
                     reply->error() == QNetworkReply::NoError
                         ? QStringLiteral("ARIA2 RPC 响应无法解析")
                         : networkError);
            return;
        }

        const QJsonObject root = document.object();
        const QJsonValue error = root.value(QStringLiteral("error"));
        if (error.isObject()) {
            const QJsonObject detail = error.toObject();
            QString message = detail.value(QStringLiteral("message")).toString();
            if (message.isEmpty())
                message = networkError;
            complete(false, QJsonValue(), message);
            return;
        }

        complete(true, root.value(QStringLiteral("result")), QString());
    });
}
