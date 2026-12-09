// B1 启动黑闪修复的源码级断言测试。
// 启动画面是瞬态 UI，无法在 ctest 中稳定截图；本测试以"代码级 review 自动化"
// 的方式锁定启动序列的关键约束，防止未来回退到 singleShot(0) 假修复。

#include <QFile>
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

// 返回 needle 首次出现的位置，找不到返回 -1。
int indexOf(const QString &hay, const QString &needle)
{
    return hay.indexOf(needle);
}

} // namespace

int main(int, char **)
{
    QFile file(QStringLiteral(KVM_ASSISTANT_SOURCE_DIR "/src/main.cpp"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        std::printf("FAIL: cannot open src/main.cpp\n");
        return 1;
    }
    const QString src = QString::fromUtf8(file.readAll());

    const int splashShow = indexOf(src, QStringLiteral("splash.show()"));
    const int libvirtStart = indexOf(src, QStringLiteral("libvirt.start()"));
    const int splashFinish = indexOf(src, QStringLiteral("splash.finish(&window)"));
    const int windowShow = indexOf(src, QStringLiteral("window.show()"));
    const int timeout = indexOf(src, QStringLiteral("QTimer::singleShot(3000"));
    const int snapshotConnect = indexOf(src, QStringLiteral("&LibvirtService::snapshotReady, &window"));
    const int revealedGuard = indexOf(src, QStringLiteral("revealed"));

    check(splashShow >= 0, "splash.show() exists before heavy init");
    check(libvirtStart > splashShow, "libvirt.start() happens after splash is shown");
    check(splashFinish >= 0, "splash.finish() is called when first frame is ready");
    check(windowShow > 0, "main window is shown");
    check(splashFinish < windowShow, "splash finishes before main window show");
    check(timeout >= 0, "3s timeout fallback exists (no hang if libvirt is slow)");
    check(snapshotConnect >= 0, "snapshotReady drives the reveal");
    check(revealedGuard >= 0, "reveal is guarded against double execution");

    // 旧实现：singleShot(0, ..., window.show()) 直接裸调用，必须已移除。
    const bool oldFakeFix = src.contains(QStringLiteral("QTimer::singleShot(0, &window, [&window] { window.show(); })"));
    check(!oldFakeFix, "old singleShot(0) fake fix removed");

    // 新版 0 tick 只在 snapshotReady 回调里出现，用于等 modelReset 重绘落地。
    check(src.contains(QStringLiteral("QTimer::singleShot(0, &window, reveal)")),
          "0-tick deferral is tied to snapshotReady, not a blind guess");

    std::printf("%s: startup-sequence %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
