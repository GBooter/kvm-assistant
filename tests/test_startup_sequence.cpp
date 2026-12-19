// 2.0.0 P7：启动序列源码级断言随入口切换到 main_qml.cpp。
// 锁定 QML 组合根的关键顺序约束：GUI 应用先建 → libvirt 启动 → 控制器装配 →
// QML 引擎加载 AppShell → 环境检测/续装在加载后执行；禁止回退到 Widgets 启动画面、
// 裸 window.show() 或在引擎加载前触发环境检测。
#include <QFile>
#include <QString>

#include <cstdio>

static int checks = 0;
static int failures = 0;

static void check(bool ok, const char *what)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what);
    }
}

int main(int, char **)
{
    QFile file(QStringLiteral(KVM_ASSISTANT_SOURCE_DIR "/src/main_qml.cpp"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        std::printf("FAIL: cannot open src/main_qml.cpp\n");
        return 1;
    }
    const QString src = QString::fromUtf8(file.readAll());

    const int app = src.indexOf(QStringLiteral("QGuiApplication app(argc, argv)"));
    const int libvirtStart = src.indexOf(QStringLiteral("libvirt.start()"));
    const int engineLoad = src.indexOf(QStringLiteral("qrc:/qml/AppShell.qml"));
    const int loadedGuard = src.indexOf(QStringLiteral("[QML] AppShell loaded, backend=qml"));
    const int envRefresh = src.indexOf(QStringLiteral("envController.refresh()"));
    const int appExec = src.indexOf(QStringLiteral("app.exec()"));

    check(app >= 0, "QGuiApplication created (widgets entry removed)");
    check(libvirtStart > app, "libvirt starts after GUI app exists");
    check(engineLoad > libvirtStart, "QML engine loads AppShell after backend init");
    check(loadedGuard > engineLoad, "load failure is checked before success path");
    check(envRefresh > loadedGuard, "env detection runs only after AppShell is loaded");
    check(appExec > envRefresh, "event loop starts after startup wiring");

    // 旧 Widgets 启动画面与入口不得回退。
    check(!src.contains(QStringLiteral("splash.show()")), "no widgets splash in QML entry");
    check(!src.contains(QStringLiteral("window.show()")), "no bare window.show() in QML entry");
    check(!src.contains(QStringLiteral("QTimer::singleShot(0")), "no fake 0-tick reveal");

    // 2.0.0 保留 --smoke 离屏退出，便于 CI 首帧验证。
    check(src.contains(QStringLiteral("smoke")), "--smoke option present for offscreen CI");

    std::printf("%s: startup-sequence %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
