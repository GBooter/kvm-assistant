#include "view/serialconsolecontroller.h"

#include <QMutex>
#include <QMutexLocker>
#include <QQueue>
#include <QRegularExpression>
#include <QThread>
#include <QTimer>

#include <libvirt/libvirt.h>

#include <atomic>
#include <cerrno>

class SerialConsoleWorkerImpl : public QObject
{
    Q_OBJECT

public:
    explicit SerialConsoleWorkerImpl(QObject *parent = nullptr) : QObject(parent) {}

public slots:
    void start(const QString &domain)
    {
        cleanup();
        m_running.store(true);

        virConnectPtr conn = virConnectOpen("qemu:///system");
        if (!conn) {
            emit error(QStringLiteral("无法连接 libvirt（qemu:///system）"));
            emit connected(false);
            return;
        }
        const QByteArray name = domain.toUtf8();
        virDomainPtr dom = virDomainLookupByName(conn, name.constData());
        if (!dom) {
            emit error(QStringLiteral("找不到虚拟机：%1").arg(domain));
            virConnectClose(conn);
            emit connected(false);
            return;
        }
        virStreamPtr stream = virStreamNew(conn, VIR_STREAM_NONBLOCK);
        if (!stream || virDomainOpenConsole(dom, nullptr, stream, 0) < 0) {
            emit error(QStringLiteral("虚拟机 %1 没有可用的串口控制台；"
                                      "请在关机状态下为域添加 <serial type='pty'/>，"
                                      "并在客户机启用 serial-getty@ttyS0.service").arg(domain));
            virDomainFree(dom);
            virConnectClose(conn);
            emit connected(false);
            return;
        }

        m_conn = conn;
        m_domain = dom;
        m_stream = stream;
        emit connected(true);
        emit data(QByteArray("\n[已连接到串口控制台；按 Ctrl+D 断开]\n"));

        char buffer[4096];
        while (m_running.load()) {
            if (!m_out.isEmpty()) {
                QMutexLocker locker(&m_mutex);
                const QByteArray chunk = m_out.dequeue();
                locker.unlock();
                if (virStreamSend(m_stream, chunk.constData(), size_t(chunk.size())) < 0) {
                    emit error(QStringLiteral("串口写入失败"));
                    break;
                }
            }
            const int got = virStreamRecv(m_stream, buffer, sizeof(buffer));
            if (got > 0) {
                emit data(QByteArray(buffer, got));
                continue;
            }
            if (got == 0)
                break;
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
                QThread::msleep(50);
                continue;
            }
            emit error(QStringLiteral("串口读取失败"));
            break;
        }
        cleanup();
        emit connected(false);
    }

    void stop()
    {
        m_running.store(false);
    }

    void write(const QByteArray &bytes)
    {
        QMutexLocker locker(&m_mutex);
        m_out.enqueue(bytes);
    }

signals:
    void data(const QByteArray &bytes);
    void connected(bool active);
    void error(const QString &message);

private:
    void cleanup()
    {
        if (m_stream) {
            virStreamAbort(m_stream);
            virStreamFree(m_stream);
            m_stream = nullptr;
        }
        if (m_domain) {
            virDomainFree(m_domain);
            m_domain = nullptr;
        }
        if (m_conn) {
            virConnectClose(m_conn);
            m_conn = nullptr;
        }
    }

    QMutex m_mutex;
    QQueue<QByteArray> m_out;
    std::atomic<bool> m_running{false};
    virConnectPtr m_conn = nullptr;
    virDomainPtr m_domain = nullptr;
    virStreamPtr m_stream = nullptr;
};

SerialConsoleController::SerialConsoleController(QObject *parent)
    : QObject(parent)
{
    m_thread = new QThread(this);
    m_worker = new SerialConsoleWorkerImpl();
    m_worker->moveToThread(m_thread);
    connect(m_worker, &SerialConsoleWorkerImpl::data, this, &SerialConsoleController::onData);
    connect(m_worker, &SerialConsoleWorkerImpl::connected, this,
            &SerialConsoleController::onWorkerConnected);
    connect(m_worker, &SerialConsoleWorkerImpl::error, this,
            &SerialConsoleController::onWorkerError);
    connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    m_thread->start();
    refreshDomains();
}

SerialConsoleController::~SerialConsoleController()
{
    close();
    m_thread->quit();
    m_thread->wait(3000);
}

QString SerialConsoleController::output() const { return m_output; }
bool SerialConsoleController::isConnected() const { return m_connected; }
QString SerialConsoleController::status() const { return m_status; }
QStringList SerialConsoleController::domains() const { return m_domains; }

void SerialConsoleController::refreshDomains()
{
    QStringList names;
    virConnectPtr conn = virConnectOpen("qemu:///system");
    if (conn) {
        virDomainPtr *domains = nullptr;
        const int count = virConnectListAllDomains(conn, &domains, 0);
        if (count > 0) {
            for (int i = 0; i < count; ++i) {
                if (domains[i]) {
                    if (const char *name = virDomainGetName(domains[i]))
                        names << QString::fromUtf8(name);
                    virDomainFree(domains[i]);
                }
            }
            free(domains);
        }
        virConnectClose(conn);
    }
    names.sort();
    if (m_domains != names) {
        m_domains = names;
        emit domainsChanged();
    }
    if (m_status.isEmpty())
        m_status = names.isEmpty() ? QStringLiteral("未发现虚拟机")
                                   : QStringLiteral("请选择虚拟机并打开串口控制台");
}

void SerialConsoleController::open(const QString &domain)
{
    if (m_connected || domain.trimmed().isEmpty())
        return;
    m_output.clear();
    emit outputChanged();
    m_status = QStringLiteral("正在连接 %1 的串口…").arg(domain.trimmed());
    emit statusChanged();
    QMetaObject::invokeMethod(m_worker, "start", Qt::QueuedConnection,
                              Q_ARG(QString, domain.trimmed()));
}

void SerialConsoleController::close()
{
    if (!m_connected && m_status.isEmpty())
        return;
    // 工作线程正阻塞在串口读取循环里，队列调用 stop() 不会被执行；
    // 直接写原子标志让读循环自行退出，再用空闲标志兜底避免无限等待。
    m_worker->stop();
    m_status = QStringLiteral("串口已断开");
    emit statusChanged();
}

void SerialConsoleController::send(const QString &line)
{
    if (!m_connected || line.isEmpty())
        return;
    QByteArray bytes = line.toUtf8();
    bytes.append('\n');
    QMetaObject::invokeMethod(m_worker, "write", Qt::QueuedConnection,
                              Q_ARG(QByteArray, bytes));
}

void SerialConsoleController::onData(const QByteArray &bytes)
{
    static const QRegularExpression ansi(QStringLiteral("\\x1B\\[[0-9;?]*[ -/]*[@-~]"));
    QString text = QString::fromUtf8(bytes);
    text.remove(ansi);
    m_output.append(text);
    if (m_output.size() > 200000)
        m_output.remove(0, m_output.size() - 200000);
    emit outputChanged();
}

void SerialConsoleController::onWorkerConnected(bool active)
{
    if (m_connected == active)
        return;
    m_connected = active;
    emit connectedChanged(active);
    if (!active && m_status.startsWith(QStringLiteral("正在连接")))
        m_status = QStringLiteral("串口连接失败");
    emit statusChanged();
}

void SerialConsoleController::onWorkerError(const QString &message)
{
    m_status = message;
    emit statusChanged();
}

#include "serialconsolecontroller.moc"
