#include "base/viewerlauncher.h"

#include <QCoreApplication>
#include <QFileInfo>

#include <cstdio>

using namespace viewer;

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char *what)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what);
    }
}

static void testArguments()
{
    check(programName() == QLatin1String("virt-viewer"), "program name");

    // 主题映射（DGuiApplicationHelper::ColorType: 1=Light, 2=Dark）。
    check(gtkThemeName(1) == QLatin1String("Adwaita"), "light theme maps to Adwaita");
    check(gtkThemeName(2) == QLatin1String("Adwaita:dark"), "dark theme maps to Adwaita:dark");
    check(gtkThemeName(0).isEmpty(), "unknown theme not injected");
    check(gtkThemeName(99).isEmpty(), "invalid theme not injected");

    // 主题提供者：未注册时为空；注册后返回注入值。
    setThemeProvider(ThemeProvider());
    check(currentGtkTheme().isEmpty(), "no provider -> no theme injected");
    setThemeProvider([] { return QStringLiteral("Adwaita:dark"); });
    check(currentGtkTheme() == QLatin1String("Adwaita:dark"), "provider supplies theme");
    setThemeProvider(ThemeProvider()); // 复位，避免影响后续启动测试。

    const QStringList plain = buildArguments(QStringLiteral("m2-test-vm"), false);
    check(plain.size() == 3 && plain.at(0) == QLatin1String("-c")
          && plain.at(1) == QLatin1String("qemu:///system")
          && plain.at(2) == QLatin1String("m2-test-vm"),
          "args: -c qemu:///system <domain>");
    check(!plain.contains(QStringLiteral("--wait")), "no --wait by default");

    const QStringList waiting = buildArguments(QStringLiteral("m2-test-vm"), true);
    check(waiting.contains(QStringLiteral("--wait")), "--wait when requested");
    check(waiting.last() == QLatin1String("m2-test-vm"), "domain stays last");

    const QStringList shared = buildArguments(QStringLiteral("m2-test-vm"), false,
                                               QStringLiteral("/tmp/m2 share"));
    check(shared.contains(QStringLiteral("--spice-shared-dir=/tmp/m2 share")),
          "shared dir option emitted");
    check(shared.last() == QLatin1String("m2-test-vm"), "domain stays last with shared dir");

    check(isValidDomainName(QStringLiteral("vm-1")), "valid domain name");
    check(!isValidDomainName(QString()), "empty domain name rejected");
    check(!isValidDomainName(QStringLiteral("   ")), "blank domain name rejected");
}

static void testLaunchFailures()
{
    QString error;
    check(!launchWithProgram(QStringLiteral("/nonexistent/virt-viewer"),
                             QStringLiteral("m2-test-vm"), false, &error),
          "missing program fails");
    check(error.contains(QStringLiteral("virt-viewer")), "missing program error mentions virt-viewer");

    error.clear();
    check(!launchWithProgram(QStringLiteral("/bin/sh"), QString(), false, &error),
          "empty domain fails");
    check(error.contains(QStringLiteral("域名")), "empty domain error");
}

static void testDetachedLaunch()
{
    // /bin/true 作为真实可执行文件验证 detached 启动成功路径，不依赖 virt-viewer。
    const QString program = QStringLiteral("/bin/true");
    check(QFileInfo(program).isExecutable(), "detached launch fixture exists");

    QString error;
    check(launchWithProgram(program, QStringLiteral("m2-test-vm"), false, &error),
          "detached launch succeeds");
    check(error.isEmpty(), "no error on success");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testArguments();
    testLaunchFailures();
    testDetachedLaunch();
    std::printf("%s: viewerlauncher %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
