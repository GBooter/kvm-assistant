#include "viewersession.h"

#include "viewerlauncher.h"

#include <QByteArray>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>

namespace viewer {

namespace {

constexpr int kActivateTimeoutMs = 1500;
constexpr int kTerminateGraceMs = 2000;

} // namespace

ViewerSessionManager::ViewerSessionManager(QObject *parent)
    : QObject(parent)
{
    m_activator = [](qint64 pid, QString *error) {
        return activateWindowByPid(pid, error);
    };
}

ViewerSessionManager::~ViewerSessionManager()
{
    // 不在这里逐个 terminate：closeAll 保证进程被清理；QProcess 作为子对象由 Qt 析构。
    closeAll();
}

void ViewerSessionManager::setWindowActivator(WindowActivator activator)
{
    m_activator = activator ? activator : [](qint64 pid, QString *error) {
        return activateWindowByPid(pid, error);
    };
}

int ViewerSessionManager::indexOf(const QString &domainName) const
{
    for (int i = 0; i < m_sessions.size(); ++i) {
        if (m_sessions.at(i).name == domainName)
            return i;
    }
    return -1;
}

QVector<SessionInfo> ViewerSessionManager::sessions() const
{
    QVector<SessionInfo> result;
    result.reserve(m_sessions.size());
    for (const Session &s : m_sessions)
        result.append(SessionInfo{s.name, s.pid});
    return result;
}

QStringList ViewerSessionManager::sessionNames() const
{
    QStringList names;
    for (const Session &s : m_sessions)
        names << s.name;
    return names;
}

bool ViewerSessionManager::contains(const QString &domainName) const
{
    return indexOf(domainName) >= 0;
}

int ViewerSessionManager::count() const
{
    return m_sessions.size();
}

qint64 ViewerSessionManager::pidOf(const QString &domainName) const
{
    const int i = indexOf(domainName);
    return i >= 0 ? m_sessions.at(i).pid : 0;
}

void ViewerSessionManager::registerSession(const QString &domainName, qint64 pid,
                                           QProcess *process)
{
    if (domainName.trimmed().isEmpty() || pid <= 0)
        return;
    const int i = indexOf(domainName);
    if (i >= 0) {
        m_sessions[i] = Session{domainName, pid, process};
    } else {
        m_sessions.append(Session{domainName, pid, process});
    }
    emit sessionsChanged();
}

bool ViewerSessionManager::open(const QString &domainName, const QString &sharedDir,
                                const QString &program, QString *error)
{
    if (domainName.trimmed().isEmpty()) {
        if (error)
            *error = QStringLiteral("域名不能为空");
        return false;
    }

    // 幂等：重复打开同一台只把已有窗口置前，避免起第二个进程。
    if (contains(domainName))
        return activate(domainName, error);

    const QString bin = program.isEmpty()
        ? QStandardPaths::findExecutable(programName())
        : program;
    QProcess *process = startTracked(bin, domainName, sharedDir, error);
    if (!process)
        return false;

    const qint64 pid = process->processId();
    Session session{domainName, pid, process};
    m_sessions.append(session);
    connect(process, &QProcess::finished, this, [this, pid](int, QProcess::ExitStatus) {
        onProcessFinished(pid);
    });
    emit sessionsChanged();
    return true;
}

bool ViewerSessionManager::activate(const QString &domainName, QString *error)
{
    const int i = indexOf(domainName);
    if (i < 0) {
        if (error)
            *error = QStringLiteral("该虚拟机尚无打开的显示");
        return false;
    }
    QString message;
    if (!m_activator(m_sessions.at(i).pid, &message)) {
        if (error)
            *error = message;
        emit activationFailed(domainName, message);
        return false;
    }
    if (error)
        error->clear();
    return true;
}

bool ViewerSessionManager::close(const QString &domainName)
{
    const int i = indexOf(domainName);
    if (i < 0)
        return false;

    QProcess *process = m_sessions.at(i).process;
    if (!process) {
        // 接管型会话没有进程可等 finished 信号，立即移除。
        dropSession(i);
        return true;
    }
    if (process->state() != QProcess::NotRunning) {
        process->terminate();
        // 优雅退出超时后强杀，避免标签永远留在列表里。
        QTimer::singleShot(kTerminateGraceMs, process, [process] {
            if (process->state() != QProcess::NotRunning)
                process->kill();
        });
    }
    return true;
}

void ViewerSessionManager::closeAll()
{
    // 复制名字再关：finished 信号会在事件循环里回调，直接迭代会被改。
    const QStringList names = sessionNames();
    for (const QString &name : names)
        close(name);
}

void ViewerSessionManager::onProcessFinished(qint64 pid)
{
    for (int i = 0; i < m_sessions.size(); ++i) {
        if (m_sessions.at(i).pid == pid) {
            dropSession(i);
            return;
        }
    }
}

void ViewerSessionManager::dropSession(int index)
{
    if (index < 0 || index >= m_sessions.size())
        return;
    QProcess *process = m_sessions.at(index).process;
    m_sessions.removeAt(index);
    emit sessionsChanged();
    if (process)
        process->deleteLater();
}

QStringList ViewerSessionManager::parseWindowIds(const QByteArray &output)
{
    QStringList ids;
    const QStringList lines = QString::fromUtf8(output)
        .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        bool ok = false;
        trimmed.toULongLong(&ok);
        if (ok && !ids.contains(trimmed))
            ids << trimmed;
    }
    return ids;
}

bool activateWindowByPid(qint64 pid, QString *error)
{
    if (pid <= 0) {
        if (error)
            *error = QStringLiteral("显示进程无效");
        return false;
    }

    QProcess search;
    search.start(QStringLiteral("xdotool"),
                 {QStringLiteral("search"), QStringLiteral("--pid"), QString::number(pid)});
    if (!search.waitForFinished(kActivateTimeoutMs)) {
        search.kill();
        if (error)
            *error = QStringLiteral("查找显示窗口超时");
        return false;
    }
    const QStringList ids = ViewerSessionManager::parseWindowIds(search.readAllStandardOutput());
    if (ids.isEmpty()) {
        if (error)
            *error = QStringLiteral("未找到显示窗口（当前桌面环境可能不支持）");
        return false;
    }

    // xdotool 的输出顺序不保证，取最后一个作为主窗口通常最稳；
    // 即便选错，windowactivate 也只会把其中一个窗口置前，不会造成数据损失。
    QProcess activate;
    activate.start(QStringLiteral("xdotool"),
                   {QStringLiteral("windowactivate"), QStringLiteral("--sync"), ids.last()});
    if (!activate.waitForFinished(kActivateTimeoutMs)) {
        activate.kill();
        if (error)
            *error = QStringLiteral("切换显示窗口超时");
        return false;
    }
    if (activate.exitCode() != 0) {
        if (error)
            *error = QStringLiteral("切换显示窗口失败");
        return false;
    }
    if (error)
        error->clear();
    return true;
}

} // namespace viewer
