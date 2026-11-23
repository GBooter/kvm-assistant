#include "viewerlauncher.h"

#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace viewer {

QString programName()
{
    return QStringLiteral("virt-viewer");
}

QStringList buildArguments(const QString &domainName, bool wait)
{
    // 必须显式 -c qemu:///system：本机 virsh/virt-viewer 默认 URI 是 qemu:///session（P0 #10）。
    QStringList args;
    args << QStringLiteral("-c") << QStringLiteral("qemu:///system");
    if (wait)
        args << QStringLiteral("--wait");
    if (!domainName.isEmpty())
        args << domainName;
    return args;
}

bool isValidDomainName(const QString &domainName)
{
    return !domainName.trimmed().isEmpty();
}

bool launchWithProgram(const QString &program, const QString &domainName, bool wait,
                       QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };

    if (!isValidDomainName(domainName))
        return fail(QStringLiteral("域名不能为空"));
    if (program.isEmpty() || !QFileInfo(program).isExecutable())
        return fail(QStringLiteral("未找到 virt-viewer，请先安装"));
    if (!QProcess::startDetached(program, buildArguments(domainName, wait)))
        return fail(QStringLiteral("启动 virt-viewer 失败"));

    if (error)
        error->clear();
    return true;
}

bool launch(const QString &domainName, bool wait, QString *error)
{
    const QString program = QStandardPaths::findExecutable(programName());
    return launchWithProgram(program, domainName, wait, error);
}

} // namespace viewer
