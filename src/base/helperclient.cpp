#include "helperclient.h"

#include <QProcess>

HelperClient::HelperClient(QObject *parent)
    : QObject(parent)
    , m_helperPath(defaultHelperPath())
    , m_process(new QProcess(this))
{
    connect(m_process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus) {
        const QByteArray out = m_process->readAllStandardOutput();
        const QByteArray err = m_process->readAllStandardError();
        emit finished(resultFromExitCode(exitCode),
                      QString::fromUtf8(out),
                      QString::fromUtf8(err));
    });
}

HelperClient::~HelperClient() = default;

QString HelperClient::defaultHelperPath()
{
    return QStringLiteral("/usr/lib/kvm-assistant/setup-helper");
}

void HelperClient::setHelperPath(const QString &path)
{
    m_helperPath = path;
}

QString HelperClient::helperPath() const
{
    return m_helperPath;
}

bool HelperClient::isRunning() const
{
    return m_process->state() != QProcess::NotRunning;
}

HelperClient::Result HelperClient::resultFromExitCode(int exitCode)
{
    if (exitCode == 0)
        return Result::Success;
    // pkexec：126 = 授权被拒 / 127 = 用户取消或未授权 → 停留可重试（方案 §5 场景 4）
    if (exitCode == 126 || exitCode == 127)
        return Result::Cancelled;
    return Result::Failed;
}

QStringList HelperClient::buildPkexecArgv(const QString &helperPath, const QString &operation,
                                          const QStringList &args)
{
    QStringList argv{QStringLiteral("pkexec"), helperPath, operation};
    argv << args;
    return argv;
}

bool HelperClient::invoke(const QString &operation, const QStringList &args)
{
    if (isRunning())
        return false;
    const QStringList argv = buildPkexecArgv(m_helperPath, operation, args);
    // argv 直传，不经 shell（QProcess::start(program, args) 内部 execve）。
    m_process->start(argv.at(0), argv.mid(1));
    return true;
}

bool HelperClient::addGroups(const QString &user)
{
    return invoke(QStringLiteral("add-groups"), {user});
}

bool HelperClient::removeGroups(const QString &user, const QString &group)
{
    return invoke(QStringLiteral("remove-groups"), {user, group});
}

bool HelperClient::serviceCtl(const QString &action)
{
    return invoke(QStringLiteral("service-ctl"), {action});
}

bool HelperClient::readVmLog(const QString &domain)
{
    return invoke(QStringLiteral("read-vm-log"), {domain});
}
