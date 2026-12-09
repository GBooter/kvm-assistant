#include "base/viewersession.h"

#include <QCoreApplication>
#include <QString>

#include <cstdio>

namespace {

int checks = 0;
int failures = 0;

void check(bool ok, const char *what)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what);
    }
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    // 窗口 ID 解析：过滤空行、非数字错误文本、重复项。
    const QStringList ids = viewer::ViewerSessionManager::parseWindowIds(
        QByteArray("  4194305  \n\n0x1234\n4194306\nerror: no window\n4194305\n"));
    check(ids.size() == 2, "parseWindowIds keeps only numeric unique ids");
    check(ids.value(0) == QStringLiteral("4194305"), "parseWindowIds trims whitespace");
    check(ids.value(1) == QStringLiteral("4194306"), "parseWindowIds keeps second id");
    check(viewer::ViewerSessionManager::parseWindowIds(QByteArray("")).isEmpty(),
          "parseWindowIds empty output");

    viewer::ViewerSessionManager manager;

    int changes = 0;
    QObject::connect(&manager, &viewer::ViewerSessionManager::sessionsChanged,
                     &app, [&changes] { ++changes; });

    check(manager.count() == 0, "manager starts empty");
    check(!manager.contains(QStringLiteral("vm1")), "manager does not contain unknown vm");
    check(manager.pidOf(QStringLiteral("vm1")) == 0, "unknown vm has no pid");
    check(!manager.close(QStringLiteral("vm1")), "close unknown vm fails");

    QString activateError = QStringLiteral("unset");
    check(!manager.activate(QStringLiteral("vm1"), &activateError), "activate unknown vm fails");
    check(activateError.contains(QStringLiteral("尚无打开")), "activate failure explains why");

    // 注入置前函数，避免测试依赖真实 X11/xdotool。
    int activateCalls = 0;
    qint64 activatedPid = 0;
    manager.setWindowActivator([&](qint64 pid, QString *error) {
        ++activateCalls;
        activatedPid = pid;
        if (error)
            error->clear();
        return true;
    });

    manager.registerSession(QStringLiteral("vm1"), 12345);
    check(manager.count() == 1, "register adds a session");
    check(manager.contains(QStringLiteral("vm1")), "registered vm is present");
    check(manager.pidOf(QStringLiteral("vm1")) == 12345, "registered pid is readable");
    check(manager.sessionNames() == QStringList{QStringLiteral("vm1")}, "session names readable");
    check(changes == 1, "register emits sessionsChanged once");

    check(manager.activate(QStringLiteral("vm1"), &activateError), "activate registered vm");
    check(activateCalls == 1, "activator called exactly once");
    check(activatedPid == 12345, "activator receives the session pid");

    // 同名重复登记覆盖而不是追加。
    manager.registerSession(QStringLiteral("vm1"), 54321);
    check(manager.count() == 1, "re-register does not duplicate session");
    check(manager.pidOf(QStringLiteral("vm1")) == 54321, "re-register overwrites pid");

    manager.registerSession(QStringLiteral("vm2"), 22222);
    check(manager.count() == 2, "second session added");
    check(manager.sessionNames().size() == 2, "two session names");

    check(manager.close(QStringLiteral("vm1")), "close a registered session");
    check(!manager.contains(QStringLiteral("vm1")), "closed session removed");
    check(manager.contains(QStringLiteral("vm2")), "closing one session keeps the other");

    manager.closeAll();
    check(manager.count() == 0, "closeAll removes every session");

    std::printf("%s: viewersession %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
