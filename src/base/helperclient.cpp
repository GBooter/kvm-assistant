#include "helperclient.h"

#include "base/prefetchlogic.h"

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
    // QProcess::start() 指向不存在的程序（如 pkexec/helper 未安装）时只发 errorOccurred(FailedToStart)，
    // 不发 finished() → 调用方会永久挂起。这里补一个出口。FailedToStart 不伴随 finished，不会重复发射。
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            emit finished(Result::Failed, QString(),
                          QStringLiteral("无法启动 pkexec：请确认 policykit-1 与 helper 已安装"));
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

bool HelperClient::listLibvirtClients(int excludePid)
{
    return invoke(QStringLiteral("list-libvirt-clients"),
                  {QString::number(excludePid)});
}

bool HelperClient::purgeLibvirtConfig()
{
    return invoke(QStringLiteral("purge-libvirt-config"), {});
}

bool HelperClient::aptPackages(bool install, const QStringList &packages)
{
    return invoke(install ? QStringLiteral("apt-install") : QStringLiteral("apt-remove"),
                  packages);
}

bool HelperClient::aptUpgrade(const QStringList &packages)
{
    return invoke(QStringLiteral("apt-upgrade"), packages);
}

bool HelperClient::aptPrefetch(const QStringList &packages)
{
    const QString listArg = prefetchlogic::packageListArg(packages);
    if (listArg.isEmpty())
        return false;
    return invoke(QStringLiteral("apt-prefetch"), {listArg});
}

bool HelperClient::grantIsoAccess(const QString &path)
{
    return invoke(QStringLiteral("grant-iso-access"), QStringList{path});
}

