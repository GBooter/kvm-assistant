#include "view/consolecontroller.h"

#include "base/appconfig.h"
#include "base/libvirtservice.h"
#include "base/sharelogic.h"
#include "base/viewerlauncher.h"
#include "console/powercontrol.h"
#include "console/spicegraphics.h"
#include "view/shellstate.h"
#include "view/spicedisplaysession.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

ConsoleController::ConsoleController(LibvirtService *libvirt, AppConfig *config,
                                     ShellState *shell, QObject *parent)
    : QObject(parent)
    , m_libvirt(libvirt)
    , m_config(config)
    , m_shell(shell)
{
    setObjectName(QStringLiteral("consoleController"));
    if (m_libvirt) {
        connect(m_libvirt, &LibvirtService::domainDetailReady,
                this, &ConsoleController::onDomainDetailReady);
        connect(m_libvirt, &LibvirtService::domainStateChanged,
                this, &ConsoleController::onDomainStateChanged);
    }
    if (m_config) {
        // 首选项切换显示后端（builtin/external）时通知 QML（ConsoleToolbar/ConsoleView 绑定刷新）。
        connect(m_config, &AppConfig::changed, this, [this](const QString &key) {
            if (key == QLatin1String("consoleBackend")) {
                if (!externalRunning())
                    m_runtimeBackend.clear();
                emit backendChanged();
            }
        });
    }
}

ConsoleController::~ConsoleController()
{
    // 在成员对象析构前显式销毁子会话：会话析构会调用 spice_session_disconnect，
    // 若留给 ~QObject 处理，届时 m_manager/m_sessions 等成员已析构，回调会访问失效内存。
    if (m_externalProcess) {
        m_externalProcess->disconnect(this);
        stopExternalProcess();
    }
    const QList<SpiceDisplaySession *> sessions = m_sessions.values();
    m_sessions.clear();
    for (SpiceDisplaySession *session : sessions) {
        if (!session)
            continue;
        QObject::disconnect(session, nullptr, this, nullptr);
        delete session;
    }
}

bool ConsoleController::spiceAvailable() const
{
#ifdef KVM_HAVE_SPICE_GLIB
    return true;
#else
    return false;
#endif
}

QString ConsoleController::backend() const
{
    // 运行期切换优先（外部窗口打开/关闭、手动切回内置）；否则遵循首选项。
    if (!m_runtimeBackend.isEmpty())
        return m_runtimeBackend;
    if (m_config && m_config->consoleBackend() == QLatin1String("external"))
        return QStringLiteral("external");
    return spiceAvailable() ? QStringLiteral("builtin") : QStringLiteral("external");
}

bool ConsoleController::externalRunning() const
{
    return m_externalProcess && m_externalProcess->state() != QProcess::NotRunning;
}

bool ConsoleController::connected() const
{
    if (m_activeDomain.isEmpty())
        return false;
    const SpiceDisplaySession *session = sessionFor(m_activeDomain);
    return session && session->isConnected();
}

QString ConsoleController::peer() const
{
    if (m_activeDomain.isEmpty())
        return QString();
    const SpiceDisplaySession *session = sessionFor(m_activeDomain);
    return session ? session->peer() : QString();
}

QSize ConsoleController::frameSize() const
{
    if (m_activeDomain.isEmpty())
        return QSize();
    const SpiceDisplaySession *session = sessionFor(m_activeDomain);
    return session ? session->frameSize() : QSize();
}

QString ConsoleController::stats() const
{
    if (m_activeDomain.isEmpty())
        return QString();
    const SpiceDisplaySession *session = sessionFor(m_activeDomain);
    return session ? session->stats() : QString();
}

QVariantList ConsoleController::sessions() const
{
    QVariantList result;
    for (const console::ConsoleSessionInfo &info : m_manager.sessions()) {
        QVariantMap map;
        map.insert(QStringLiteral("name"), info.name);
        map.insert(QStringLiteral("host"), info.host);
        map.insert(QStringLiteral("port"), info.port);
        map.insert(QStringLiteral("connected"), info.connected);
        result << map;
    }
    return result;
}

int ConsoleController::sessionCount() const { return m_manager.count(); }

QVariantMap ConsoleController::endpointFor(const QString &xml) const
{
    const console::SpiceGraphics graphics = console::spicegraphics::parse(xml);
    QVariantMap map;
    map.insert(QStringLiteral("host"), graphics.host);
    map.insert(QStringLiteral("port"), graphics.port);
    map.insert(QStringLiteral("valid"), graphics.valid());
    map.insert(QStringLiteral("hasPassword"), !graphics.password.isEmpty());
    return map;
}

SpiceDisplaySession *ConsoleController::sessionFor(const QString &domain) const
{
    const auto it = m_sessions.constFind(domain);
    return it == m_sessions.constEnd() ? nullptr : it.value();
}

SpiceDisplaySession *ConsoleController::ensureSession(const QString &domain)
{
    if (SpiceDisplaySession *existing = sessionFor(domain))
        return existing;
    auto *session = new SpiceDisplaySession(this);
    session->setObjectName(QStringLiteral("spiceSession_") + domain);
    connect(session, &SpiceDisplaySession::connectedChanged,
            this, [this, domain](bool connected, const QString &message) {
                m_manager.setConnected(domain, connected);
                if (!connected && !message.isEmpty())
                    m_lastError = message;
                if (domain == m_activeDomain)
                    emit stateChanged();
                emit sessionsChanged();
            });
    connect(session, &SpiceDisplaySession::frameSizeChanged,
            this, [this, domain] {
                if (domain == m_activeDomain)
                    emit stateChanged();
            });
    connect(session, &SpiceDisplaySession::statsChanged,
            this, [this, domain] {
                if (domain == m_activeDomain)
                    emit stateChanged();
            });
    m_sessions.insert(domain, session);
    return session;
}

QString ConsoleController::reject(const QString &message)
{
    m_lastError = message;
    emit stateChanged();
    emit actionRejected(message);
    return message;
}

QString ConsoleController::connectSession(const QString &domain, const QString &host, int port,
                                          const QString &password)
{
    SpiceDisplaySession *session = ensureSession(domain);
    const QString portText = QString::number(port);
    const QString problem = session->connectTo(host, portText, password);
    m_lastError = problem;
    if (!problem.isEmpty())
        emit actionRejected(problem);
    emit stateChanged();
    return problem;
}

QString ConsoleController::openConsole(const QString &domain, const QString &secureXml)
{
    const QString name = domain.trimmed();
    if (name.isEmpty())
        return reject(QStringLiteral("请选择要显示的虚拟机"));

    QString host;
    int port = 0;
    QString password;
    if (!secureXml.trimmed().isEmpty()) {
        const console::SpiceGraphics graphics = console::spicegraphics::parse(secureXml);
        if (!graphics.valid())
            return reject(QStringLiteral("SECURE XML 中没有有效的 SPICE 图形端点"));
        host = graphics.host;
        port = graphics.port;
        password = graphics.password;   // 只留在进程内，不进日志/属性。
    } else {
        const auto detailIt = m_details.constFind(name);
        if (detailIt == m_details.constEnd() || !detailIt.value().spice
            || detailIt.value().spicePort <= 0) {
            if (m_libvirt) {
                m_pendingOpen = name;
                m_lastError.clear();
                m_libvirt->requestDomainDetail(name);
                emit stateChanged();
                return QString();
            }
            return reject(QStringLiteral("无法读取 SPICE 图形端点"));
        }
        const libvirtdata::DomainDetail &detail = detailIt.value();
        const QString listen = detail.spiceListen.isEmpty()
                                   ? QStringLiteral("127.0.0.1") : detail.spiceListen;
        // 无 SECURE XML 时按 DomainDetail 构造等价 XML，仍走 spicegraphics::parse 单一解析口径。
        const QString xml = QStringLiteral("<graphics type='spice' port='%1' listen='%2'/>")
                                .arg(detail.spicePort).arg(listen);
        const console::SpiceGraphics graphics = console::spicegraphics::parse(xml);
        host = graphics.host;
        port = graphics.port;
    }

    m_manager.open(name, host, port, false);
    emit sessionsChanged();
    setActiveDomain(name);
    const QString problem = connectSession(name, host, port, password);
    emit actionDispatched(QStringLiteral("openConsole"), {name, host, port});
    return problem;
}

void ConsoleController::closeSession(const QString &domain)
{
    if (SpiceDisplaySession *session = sessionFor(domain)) {
        // 先从索引移除再断开并延迟销毁：断开信号会同步回流（connectedChanged /
        // onDomainStateChanged / QML 绑定刷新），若此时 m_sessions 仍持有裸指针，
        // 重入 closeConsole 或画面刷新会拿到正在关闭的会话对象。
        m_sessions.remove(domain);
        QObject::disconnect(session, nullptr, this, nullptr);
        session->disconnect();
        session->deleteLater();
    }
    m_manager.close(domain);
}

void ConsoleController::closeConsole(const QString &domain)
{
    const QString name = domain.trimmed().isEmpty() ? m_activeDomain : domain.trimmed();
    if (name.isEmpty() || m_closingDomains.contains(name))
        return;
    // 虚拟机关机时 LibvirtService::domainStateChanged 与 ConsoleView 析构可能
    // 在同一次信号派发内重入 closeConsole；用集合去重，避免重复析构会话与重复信号。
    m_closingDomains.insert(name);
    closeSession(name);
    if (m_externalDomain == name && m_externalProcess) {
        stopExternalProcess();
        if (m_runtimeBackend == QLatin1String("external"))
            m_runtimeBackend.clear();
        emit externalChanged();
        emit backendChanged();
    }
    m_details.remove(name);
    // 关闭标签/关机时丢弃尚未返回的详情请求：否则迟到的 domainDetailReady 会
    // 在已关闭的页面上重新 openConsole，产生无主会话并在后续销毁时再次触发竞态。
    if (m_pendingOpen == name)
        m_pendingOpen.clear();
    if (m_activeDomain == name)
        m_activeDomain.clear();
    emit sessionsChanged();
    emit activeChanged(m_activeDomain);
    refreshActiveState();
    emit actionDispatched(QStringLiteral("closeConsole"), {name});
    m_closingDomains.remove(name);
}

void ConsoleController::closeAll()
{
    const QStringList names = m_sessions.keys();
    for (const QString &name : names)
        closeConsole(name);
}

QObject *ConsoleController::displayFor(const QString &domain)
{
    const QString name = domain.trimmed();
    if (name.isEmpty())
        return nullptr;
    return ensureSession(name);
}

QObject *ConsoleController::existingSession(const QString &domain) const
{
    const QString name = domain.trimmed();
    if (name.isEmpty())
        return nullptr;
    return sessionFor(name);
}

void ConsoleController::setActiveDomain(const QString &domain)
{
    if (m_activeDomain == domain)
        return;
    m_activeDomain = domain;
    m_manager.setCurrent(domain);
    for (auto it = m_sessions.constBegin(); it != m_sessions.constEnd(); ++it)
        it.value()->setActive(it.key() == domain);
    emit activeChanged(domain);
    refreshActiveState();
}

void ConsoleController::refreshActiveState()
{
    emit stateChanged();
}

void ConsoleController::sendCtrlAltDel()
{
    if (m_activeDomain.isEmpty()) {
        reject(QStringLiteral("没有打开的控制台会话"));
        return;
    }
    if (SpiceDisplaySession *session = sessionFor(m_activeDomain)) {
        session->sendCtrlAltDel();
        emit actionDispatched(QStringLiteral("sendCtrlAltDel"), {m_activeDomain});
    } else {
        reject(QStringLiteral("没有打开的控制台会话"));
    }
}

void ConsoleController::sendKey(int key, bool pressed)
{
    if (m_activeDomain.isEmpty())
        return;
    if (SpiceDisplaySession *session = sessionFor(m_activeDomain))
        session->sendKey(key, pressed);
}

void ConsoleController::sendKeyCombo(const QString &combo)
{
    const QString key = combo.trimmed();
    if (key.isEmpty()) {
        reject(QStringLiteral("按键组合不能为空"));
        return;
    }
    if (m_activeDomain.isEmpty()) {
        reject(QStringLiteral("没有打开的控制台会话"));
        return;
    }
    SpiceDisplaySession *session = sessionFor(m_activeDomain);
    if (session && session->isConnected()) {
        session->sendKeyCombo(key);
        m_statusMessage = QStringLiteral("已发送按键：%1").arg(key);
        emit stateChanged();
        emit actionDispatched(QStringLiteral("sendKey"), {m_activeDomain, key});
        return;
    }
    // 外部 virt-viewer 或内置会话未就绪时，退回 libvirt 键盘注入（不依赖显示客户端）。
    if (m_libvirt) {
        m_libvirt->sendKey(m_activeDomain, key);
        m_statusMessage = QStringLiteral("已发送按键：%1").arg(key);
        emit stateChanged();
        emit actionDispatched(QStringLiteral("sendKey"), {m_activeDomain, key});
        return;
    }
    reject(QStringLiteral("没有可用的控制台会话"));
}

QString ConsoleController::requestScreenshot(const QString &path)
{
    if (m_activeDomain.isEmpty())
        return reject(QStringLiteral("没有打开的控制台会话"));
    SpiceDisplaySession *session = sessionFor(m_activeDomain);
    if (!session)
        return reject(QStringLiteral("没有打开的控制台会话"));

    QString target = path.trimmed();
    if (target.isEmpty()) {
        QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        if (dir.isEmpty())
            dir = QDir::homePath();
        const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
        target = QDir(dir).filePath(QStringLiteral("kvm-assistant-%1-%2.png")
                                        .arg(m_activeDomain, stamp));
    }
    const QString problem = session->requestScreenshot(target);
    m_screenshotPath = problem.isEmpty() ? QFileInfo(target).absoluteFilePath() : QString();
    m_screenshotStatus = problem.isEmpty()
                             ? QStringLiteral("截图已保存：%1").arg(m_screenshotPath)
                             : problem;
    emit stateChanged();
    emit actionDispatched(QStringLiteral("screenshot"), {m_activeDomain, m_screenshotPath});
    return problem;
}

QString ConsoleController::openExternal(const QString &domain)
{
    const QString name = domain.trimmed();
    if (name.isEmpty())
        return reject(QStringLiteral("请选择要显示的虚拟机"));
    if (externalRunning() && m_externalDomain == name)
        return QString();

    QString program = m_config ? m_config->viewerProgram().trimmed() : QString();
    if (program.isEmpty())
        program = QStandardPaths::findExecutable(QStringLiteral("virt-viewer"));
    if (program.isEmpty() || !QFileInfo(program).isExecutable())
        return reject(QStringLiteral("未找到 virt-viewer，请先安装"));

    // 受管启动 virt-viewer，监听窗口关闭以自动切回内置控制台。
    QString error;
    QProcess *process = viewer::startTracked(program, name, sharelogic::spiceFolder(name), &error);
    if (!process)
        return reject(error.isEmpty() ? QStringLiteral("无法启动 virt-viewer") : error);

    stopExternalProcess();
    process->setParent(this);
    m_externalProcess = process;
    m_externalDomain = name;
    connect(process, &QProcess::finished, this, [this, process](int, QProcess::ExitStatus) {
        if (m_externalProcess == process) {
            m_externalProcess = nullptr;
            process->deleteLater();
            onExternalFinished();
        }
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError err) {
        if (m_externalProcess == process && err == QProcess::FailedToStart) {
            m_externalProcess = nullptr;
            process->deleteLater();
            onExternalFinished();
        }
    });

    // 切换外部显示时断开内置 SPICE 会话，避免同一 VM 上并发两个显示客户端。
    closeSession(name);
    if (m_activeDomain != name)
        setActiveDomain(name);
    m_runtimeBackend = QStringLiteral("external");
    m_statusMessage = QStringLiteral("已切换到外部 virt-viewer 窗口；关闭窗口后将自动返回内置控制台");
    m_screenshotStatus = m_statusMessage;
    emit sessionsChanged();
    emit externalChanged();
    emit backendChanged();
    emit stateChanged();
    emit actionDispatched(QStringLiteral("openExternal"), {name});
    return QString();
}

void ConsoleController::stopExternalProcess()
{
    if (!m_externalProcess)
        return;
    QProcess *process = m_externalProcess;
    m_externalProcess = nullptr;
    m_externalDomain.clear();
    process->disconnect(this);
    if (process->state() != QProcess::NotRunning) {
        process->terminate();
        if (!process->waitForFinished(600)) {
            process->kill();
            process->waitForFinished(300);
        }
    }
    process->deleteLater();
}

void ConsoleController::onExternalFinished()
{
    m_externalDomain.clear();
    if (spiceAvailable()) {
        m_runtimeBackend = QStringLiteral("builtin");
        m_statusMessage = QStringLiteral("外部 virt-viewer 已关闭，已自动切回内置控制台");
    } else {
        m_runtimeBackend.clear();
        m_statusMessage = QStringLiteral("外部 virt-viewer 已关闭");
    }
    m_screenshotStatus = m_statusMessage;
    emit externalChanged();
    emit backendChanged();
    emit stateChanged();
    emit actionDispatched(QStringLiteral("externalClosed"), {});
}

QString ConsoleController::switchToBuiltin(const QString &domain)
{
    if (!spiceAvailable())
        return reject(QStringLiteral("内置 SPICE 组件不可用，请改用外部 virt-viewer"));
    stopExternalProcess();
    m_runtimeBackend = QStringLiteral("builtin");
    m_statusMessage = QStringLiteral("已切换到内置控制台");
    m_screenshotStatus = m_statusMessage;
    emit externalChanged();
    emit backendChanged();
    emit stateChanged();
    Q_UNUSED(domain);
    return QString();
}

QString ConsoleController::switchDisplayBackend(const QString &domain)
{
    const QString name = domain.trimmed().isEmpty() ? m_activeDomain : domain.trimmed();
    if (backend() == QLatin1String("external"))
        return switchToBuiltin(name);
    return openExternal(name);
}

void ConsoleController::onDomainDetailReady(const QString &name, libvirtdata::DomainDetail detail)
{
    m_details.insert(name, detail);
    if (m_pendingOpen != name)
        return;
    m_pendingOpen.clear();
    if (!detail.spice || detail.spicePort <= 0) {
        reject(QStringLiteral("虚拟机未启用 SPICE 图形设备"));
        return;
    }
    const QString listen = detail.spiceListen.isEmpty()
                               ? QStringLiteral("127.0.0.1") : detail.spiceListen;
    const QString xml = QStringLiteral("<graphics type='spice' port='%1' listen='%2'/>")
                            .arg(detail.spicePort).arg(listen);
    const console::SpiceGraphics graphics = console::spicegraphics::parse(xml);
    m_manager.open(name, graphics.host, graphics.port, false);
    emit sessionsChanged();
    setActiveDomain(name);
    connectSession(name, graphics.host, graphics.port, QString());
    emit actionDispatched(QStringLiteral("openConsole"),
                          {name, graphics.host, graphics.port});
}

void ConsoleController::onDomainStateChanged(const QString &name, int state)
{
    if (state == static_cast<int>(vmstate::PowerState::Shutoff) && sessionFor(name))
        closeConsole(name);   // 只断显示；绝不调用任何电源方法。
}
