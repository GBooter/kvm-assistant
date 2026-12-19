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
            if (key == QLatin1String("consoleBackend"))
                emit backendChanged();
        });
    }
}

ConsoleController::~ConsoleController() = default;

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
    // 首选项可强制外部 virt-viewer；默认内置优先，缺少 SPICE 组件时自动回退外部。
    if (m_config && m_config->consoleBackend() == QLatin1String("external"))
        return QStringLiteral("external");
    return spiceAvailable() ? QStringLiteral("builtin") : QStringLiteral("external");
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

void ConsoleController::closeConsole(const QString &domain)
{
    const QString name = domain.trimmed().isEmpty() ? m_activeDomain : domain.trimmed();
    if (name.isEmpty())
        return;
    if (SpiceDisplaySession *session = sessionFor(name)) {
        session->disconnect();
        m_sessions.remove(name);
        session->deleteLater();
    }
    m_details.remove(name);
    m_manager.close(name);
    if (m_activeDomain == name)
        m_activeDomain.clear();
    emit sessionsChanged();
    emit activeChanged(m_activeDomain);
    refreshActiveState();
    emit actionDispatched(QStringLiteral("closeConsole"), {name});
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
    QString error;
    const QString program = m_config ? m_config->viewerProgram().trimmed() : QString();
    const bool ok = program.isEmpty()
                        ? viewer::launch(name, false, &error, sharelogic::spiceFolder(name))
                        : viewer::launchWithProgram(program, name, false, &error,
                                                    sharelogic::spiceFolder(name));
    if (!ok)
        return reject(error.isEmpty() ? QStringLiteral("无法启动 virt-viewer") : error);
    m_screenshotStatus = QStringLiteral("已请求外部 virt-viewer 显示 %1").arg(name);
    emit stateChanged();
    emit actionDispatched(QStringLiteral("openExternal"), {name});
    return QString();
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
