#include "viewerlauncher.h"

#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>

namespace viewer {

namespace {
ThemeProvider s_themeProvider; // 默认空：不注入 GTK_THEME，行为与旧版一致。
}

QString gtkThemeName(int themeType)
{
    // 与 DGuiApplicationHelper::ColorType 对齐：1=LightType, 2=DarkType。
    switch (themeType) {
    case 1:
        return QStringLiteral("Adwaita");
    case 2:
        return QStringLiteral("Adwaita:dark");
    default:
        return QString();
    }
}

void setThemeProvider(ThemeProvider provider)
{
    s_themeProvider = std::move(provider);
}

QString currentGtkTheme()
{
    return s_themeProvider ? s_themeProvider() : QString();
}

QString programName()
{
    return QStringLiteral("virt-viewer");
}

QStringList buildArguments(const QString &domainName, bool wait, const QString &sharedDir)
{
    // 必须显式 -c qemu:///system：本机 virsh/virt-viewer 默认 URI 是 qemu:///session（P0 #10）。
    QStringList args;
    args << QStringLiteral("-c") << QStringLiteral("qemu:///system");
    if (wait)
        args << QStringLiteral("--wait");
    if (!sharedDir.isEmpty())
        args << QStringLiteral("--spice-shared-dir=%1").arg(sharedDir);
    if (!domainName.isEmpty())
        args << domainName;
    return args;
}

bool isValidDomainName(const QString &domainName)
{
    return !domainName.trimmed().isEmpty();
}

bool launchWithProgram(const QString &program, const QString &domainName, bool wait,
                       QString *error, const QString &sharedDir)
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

    // virt-viewer 是外部 GTK 进程，不继承主程序样式。注入 GTK_THEME 让其
    // 跟随 DTK 亮/暗主题；无 GUI 应用或未知主题时不注入，交由系统默认。
    QProcess process;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString gtkTheme = currentGtkTheme();
    if (!gtkTheme.isEmpty())
        env.insert(QStringLiteral("GTK_THEME"), gtkTheme);
    process.setProcessEnvironment(env);
    process.setProgram(program);
    process.setArguments(buildArguments(domainName, wait, sharedDir));
    if (!process.startDetached())
        return fail(QStringLiteral("启动 virt-viewer 失败"));

    if (error)
        error->clear();
    return true;
}

QProcess *startTracked(const QString &program, const QString &domainName,
                       const QString &sharedDir, QString *error)
{
    const auto fail = [error](const QString &message) -> QProcess * {
        if (error)
            *error = message;
        return nullptr;
    };

    if (!isValidDomainName(domainName))
        return fail(QStringLiteral("域名不能为空"));
    if (program.isEmpty() || !QFileInfo(program).isExecutable())
        return fail(QStringLiteral("未找到 virt-viewer，请先安装"));

    auto *process = new QProcess;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString gtkTheme = currentGtkTheme();
    if (!gtkTheme.isEmpty())
        env.insert(QStringLiteral("GTK_THEME"), gtkTheme);
    process->setProcessEnvironment(env);
    process->setProgram(program);
    process->setArguments(buildArguments(domainName, false, sharedDir));
    process->start();
    if (!process->waitForStarted(5000)) {
        process->kill();
        process->deleteLater();
        return fail(QStringLiteral("启动 virt-viewer 失败"));
    }
    if (error)
        error->clear();
    return process;
}

bool launch(const QString &domainName, bool wait, QString *error, const QString &sharedDir)
{
    const QString program = QStandardPaths::findExecutable(programName());
    return launchWithProgram(program, domainName, wait, error, sharedDir);
}

} // namespace viewer
