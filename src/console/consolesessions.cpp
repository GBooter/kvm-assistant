#include "consolesessions.h"

namespace console {

ConsoleSessionManager::ConsoleSessionManager(QObject *parent)
    : QObject(parent)
{
}

int ConsoleSessionManager::indexOf(const QString &domainName) const
{
    for (int i = 0; i < m_sessions.size(); ++i) {
        if (m_sessions.at(i).info.name == domainName)
            return i;
    }
    return -1;
}

bool ConsoleSessionManager::open(const QString &domainName, const QString &host,
                                 int port, bool connected)
{
    if (domainName.trimmed().isEmpty())
        return false;
    const int i = indexOf(domainName);
    if (i >= 0) {
        // 幂等：同名会话只刷新端点/状态，不追加，不重建连接。
        m_sessions[i].info.host = host;
        m_sessions[i].info.port = port;
        m_sessions[i].info.connected = connected;
        return false;
    }
    ConsoleSessionInfo info;
    info.name = domainName;
    info.host = host;
    info.port = port;
    info.connected = connected;
    m_sessions.append(Session{info});
    emit sessionsChanged();
    if (m_current.isEmpty())
        setCurrent(domainName);
    return true;
}

bool ConsoleSessionManager::setConnected(const QString &domainName, bool connected)
{
    const int i = indexOf(domainName);
    if (i < 0)
        return false;
    if (m_sessions[i].info.connected == connected)
        return true;
    m_sessions[i].info.connected = connected;
    emit sessionsChanged();
    return true;
}

bool ConsoleSessionManager::close(const QString &domainName)
{
    const int i = indexOf(domainName);
    if (i < 0)
        return false;
    m_sessions.removeAt(i);
    emit sessionsChanged();

    if (m_current == domainName) {
        // 关闭当前标签后自动切到相邻标签；集合为空则清空选中。
        const QString next = m_sessions.isEmpty()
            ? QString()
            : m_sessions.at(qMin(i, m_sessions.size() - 1)).info.name;
        setCurrent(next);
    }
    return true;
}

void ConsoleSessionManager::closeAll()
{
    if (m_sessions.isEmpty())
        return;
    m_sessions.clear();
    emit sessionsChanged();
    clearCurrent();
}

QVector<ConsoleSessionInfo> ConsoleSessionManager::sessions() const
{
    QVector<ConsoleSessionInfo> result;
    result.reserve(m_sessions.size());
    for (const Session &s : m_sessions)
        result.append(s.info);
    return result;
}

QStringList ConsoleSessionManager::sessionNames() const
{
    QStringList names;
    for (const Session &s : m_sessions)
        names << s.info.name;
    return names;
}

bool ConsoleSessionManager::contains(const QString &domainName) const
{
    return indexOf(domainName) >= 0;
}

int ConsoleSessionManager::count() const
{
    return m_sessions.size();
}

void ConsoleSessionManager::setCurrent(const QString &domainName)
{
    if (m_current == domainName)
        return;
    if (!domainName.isEmpty() && !contains(domainName))
        return;
    m_current = domainName;
    emit currentChanged(domainName);
}

QString ConsoleSessionManager::current() const
{
    return m_current;
}

void ConsoleSessionManager::clearCurrent()
{
    setCurrent(QString());
}

} // namespace console
