#include "aria2engine.h"

#include "aria2client.h"
#include "downloadlogic.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QProcess>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QUuid>
#include <QUrl>

namespace {
constexpr int START_TIMEOUT_MS = 3000;
constexpr int RPC_WAIT_MS = 5000;
constexpr int TERMINATE_WAIT_MS = 3000;
} // namespace

Aria2Engine::Aria2Engine(QObject *parent)
    : QObject(parent)
    , m_client(new Aria2Client(this))
{
    // 应用退出兜底：即使页面未析构，也不留下 aria2c 残留进程。
    if (QCoreApplication *app = QCoreApplication::instance())
        connect(app, &QCoreApplication::aboutToQuit, this, &Aria2Engine::stop);
}

Aria2Engine::~Aria2Engine()
{
    stop();
}

QString Aria2Engine::tempRootDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::TempLocation)
           + QStringLiteral("/kvm-assistant-dl");
}

bool Aria2Engine::available() const
{
    return !QStandardPaths::findExecutable(QStringLiteral("aria2c")).isEmpty();
}

int Aria2Engine::pickFreePort() const
{
    QTcpServer server;
    if (server.listen(QHostAddress::LocalHost, 0) && server.serverPort() > 0) {
        const int port = server.serverPort();
        server.close();
        return port;
    }
    for (int candidate = 6800; candidate <= 6860; ++candidate) {
        QTcpServer probe;
        if (probe.listen(QHostAddress::LocalHost, static_cast<quint16>(candidate))) {
            probe.close();
            return candidate;
        }
    }
    return 0;
}

bool Aria2Engine::start(QString *error, const QString &checksumSha256)
{
    if (m_running)
        return true;

    stop();

    if (!available()) {
        if (error)
            *error = QStringLiteral("未检测到 aria2c，请先安装 aria2 软件包");
        return false;
    }

    const int port = pickFreePort();
    if (port <= 0) {
        if (error)
            *error = QStringLiteral("找不到可用的本地 RPC 端口");
        return false;
    }

    const QString uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString dir = tempRootDir() + QLatin1Char('/') + uuid;
    if (dir.isEmpty() || !QDir().mkpath(dir)) {
        if (error)
            *error = QStringLiteral("无法创建下载临时目录");
        return false;
    }

    downloadlogic::DownloadOptions options;
    options.dir = dir;
    options.rpcPort = port;
    options.rpcSecret = QUuid::createUuid().toString(QUuid::WithoutBraces).remove(QLatin1Char('-'));
    options.checksumSha256 = checksumSha256;

    const QStringList args = downloadlogic::buildAria2Args(options);
    if (args.isEmpty()) {
        if (error)
            *error = QStringLiteral("SHA-256 校验值格式无效（需 64 位十六进制）");
        return false;
    }

    auto *process = new QProcess(this);
    process->setProgram(QStringLiteral("aria2c"));
    process->setArguments(args);

    connect(process, &QProcess::finished, this,
            [this, process](int exitCode, QProcess::ExitStatus status) {
                if (process == m_process) {
                    m_running = false;
                    qWarning("aria2c 异常退出：exit=%d status=%d stderr=%s", exitCode,
                             int(status),
                             process->readAllStandardError().constData());
                }
            });

    process->start();
    if (!process->waitForStarted(START_TIMEOUT_MS)) {
        if (error)
            *error = QStringLiteral("无法启动 aria2c：%1").arg(process->errorString());
        process->deleteLater();
        QDir(dir).removeRecursively();
        return false;
    }

    QElapsedTimer timer;
    timer.start();
    bool ready = false;
    while (timer.elapsed() < RPC_WAIT_MS) {
        if (process->state() != QProcess::Running)
            break;
        QTcpSocket probe;
        probe.connectToHost(QHostAddress::LocalHost, static_cast<quint16>(port));
        if (probe.waitForConnected(200)) {
            ready = true;
            probe.disconnectFromHost();
            break;
        }
        QThread::msleep(100);
    }

    if (!ready) {
        if (error)
            *error = QStringLiteral("aria2c 启动后未能监听 RPC 端口");
        process->terminate();
        if (!process->waitForFinished(TERMINATE_WAIT_MS))
            process->kill();
        process->deleteLater();
        QDir(dir).removeRecursively();
        return false;
    }

    m_process = process;
    m_downloadDir = dir;
    m_secret = options.rpcSecret;
    m_rpcPort = port;
    m_running = true;
    m_client->setEndpoint(
        QUrl(QStringLiteral("http://127.0.0.1:%1/jsonrpc").arg(port)), m_secret);
    return true;
}

void Aria2Engine::stop()
{
    m_running = false;
    if (m_client)
        m_client->setEndpoint(QUrl(), QString());
    m_downloadDir.clear();
    m_secret.clear();
    m_rpcPort = 0;

    if (!m_process)
        return;

    QProcess *process = m_process;
    m_process = nullptr;
    if (process->state() != QProcess::NotRunning) {
        process->terminate();
        if (!process->waitForFinished(TERMINATE_WAIT_MS)) {
            process->kill();
            process->waitForFinished(1000);
        }
    }
    process->deleteLater();
}

QString Aria2Engine::downloadDir() const
{
    return m_downloadDir;
}

int Aria2Engine::rpcPort() const
{
    return m_rpcPort;
}

QString Aria2Engine::secret() const
{
    return m_secret;
}

bool Aria2Engine::isRunning() const
{
    return m_running;
}

Aria2Client *Aria2Engine::client() const
{
    return m_client;
}
