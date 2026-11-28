#include "mirrorprobe.h"

#include "mirrorlogic.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

MirrorProbe::MirrorProbe(QObject *parent)
    : QObject(parent)
    , m_manager(new QNetworkAccessManager(this))
{
}

MirrorProbe::~MirrorProbe() = default;

int MirrorProbe::timeoutMs()
{
    return 8000;
}

bool MirrorProbe::isRunning() const
{
    return m_running;
}

void MirrorProbe::probe()
{
    if (m_running)
        return;

    const QVector<mirrorlogic::MirrorInfo> mirrors = mirrorlogic::candidateMirrors();
    m_results.clear();
    m_results.reserve(mirrors.size());
    m_remaining.clear();
    for (const mirrorlogic::MirrorInfo &mirror : mirrors) {
        MirrorProbeResult result;
        result.id = mirror.id;
        m_results << result;
        m_remaining << 2;   // 每个镜像两个 HEAD 请求
    }

    m_pending = mirrors.size() * 2;
    if (m_pending == 0) {
        emit finished(m_results);
        return;
    }

    m_running = true;
    m_timer.start();

    for (int i = 0; i < mirrors.size(); ++i) {
        const QString base = mirrors.at(i).baseUrl;
        for (int k = 0; k < 2; ++k) {
            const bool metadata = (k == 0);
            const QString url = metadata ? mirrorlogic::inReleaseUrl(base)
                                         : mirrorlogic::packagesIndexUrl(base);
            QNetworkRequest request{QUrl(url)};
            request.setTransferTimeout(timeoutMs());
            request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                                 QNetworkRequest::NoLessSafeRedirectPolicy);
            request.setHeader(QNetworkRequest::UserAgentHeader,
                              QStringLiteral("kvm-assistant"));

            QNetworkReply *reply = m_manager->head(request);
            connect(reply, &QNetworkReply::finished, this, [this, reply, i, metadata] {
                reply->deleteLater();
                if (!m_running)
                    return;

                const int status =
                    reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                const bool ok = reply->error() == QNetworkReply::NoError
                                && status >= 200 && status < 300;
                if (ok) {
                    if (metadata)
                        m_results[i].metadataOk = true;
                    else
                        m_results[i].packageIndexOk = true;
                }

                if (i >= 0 && i < m_remaining.size() && m_remaining[i] > 0)
                    --m_remaining[i];
                if (i >= 0 && i < m_remaining.size() && m_remaining[i] == 0)
                    m_results[i].latencyMs = static_cast<int>(m_timer.elapsed());

                if (--m_pending > 0)
                    return;

                // 全部请求结束（含超时/失败）：统一收尾并回传，不抛异常。
                m_running = false;
                const QVector<MirrorProbeResult> results = m_results;
                m_remaining.clear();
                emit finished(results);
            });
        }
    }
}
