#include "base/packagekitservice.h"
#include "base/envdetector.h"

#include <QCoreApplication>

#include <cstdio>

// 断言式单元测试：PackageKitService 的纯函数层。
// 不触发真实 D-Bus（当前会话 PackageKit 服务激活超时），只测可确定性判定的映射/归一逻辑。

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

static void testMethodNames()
{
    check(PackageKitService::methodName(PackageKitService::Method::InstallPackages) == QStringLiteral("InstallPackages"), "method install");
    check(PackageKitService::methodName(PackageKitService::Method::RemovePackages) == QStringLiteral("RemovePackages"), "method remove");
    check(PackageKitService::methodName(PackageKitService::Method::UpdatePackages) == QStringLiteral("UpdatePackages"), "method update");
    check(PackageKitService::methodName(PackageKitService::Method::GetUpdates) == QStringLiteral("GetUpdates"), "method getupdates");
    check(PackageKitService::methodName(PackageKitService::Method::Resolve) == QStringLiteral("Resolve"), "method resolve (not ResolvePackages)");
    check(PackageKitService::methodName(PackageKitService::Method::RepairSystem) == QStringLiteral("RepairSystem"), "method repair");
}

static void testProgress()
{
    const auto normal = PackageKitService::progressFromPercentage(42, QStringLiteral("ovmf"));
    check(normal.percentage == 42 && normal.packageName == QStringLiteral("ovmf"), "progress normal");
    const auto indet = PackageKitService::progressFromPercentage(-1);
    check(indet.percentage == -1 && PackageKitService::isIndeterminate(indet.percentage), "progress -1 indeterminate (C7)");
    check(!PackageKitService::isIndeterminate(0) && !PackageKitService::isIndeterminate(100), "progress 0/100 determinate");
    check(PackageKitService::isIndeterminate(101), "progress 101 indeterminate (PackageKit unknown progress)");
    check(PackageKitService::transactionTimeoutMs() > 0, "watchdog timeout positive");
    check(PackageKitService::transactionTimeoutMs(PackageKitService::Method::Resolve)
              < PackageKitService::transactionTimeoutMs(PackageKitService::Method::InstallPackages),
          "resolve timeout shorter than install timeout");
    check(PackageKitService::transactionTimeoutMs(PackageKitService::Method::InstallPackages)
              == PackageKitService::transactionTimeoutMs(),
          "no-arg timeout matches default install timeout");
}

static void testSignalOwnership()
{
    // 事务结束/超时后路径被清空 → 晚到信号必须丢弃，否则会二次发 finished。
    check(!PackageKitService::isSignalForTransaction(QString(), QStringLiteral("/tx/1")),
          "no current transaction -> late signal dropped");
    // 旧事务路径与新事务不同 → 丢弃，避免把旧终态串到新事务。
    check(!PackageKitService::isSignalForTransaction(QStringLiteral("/tx/2"), QStringLiteral("/tx/1")),
          "stale transaction path dropped");
    // 当前事务路径匹配 → 正常处理。
    check(PackageKitService::isSignalForTransaction(QStringLiteral("/tx/1"), QStringLiteral("/tx/1")),
          "current transaction path accepted");
}

static void testBusyError()
{
    // M1-⑭：只分析 apt 的 E: 错误行；W: 告警与包名中的 lock/block 不得误判为忙。
    check(!PackageKitService::isBusyError(
              0,
              QStringLiteral(
                  "W: Not using locking for read only lock file /var/lib/dpkg/lock-frontend\n"
                  "E: Failed to fetch https://community-packages.deepin.com/beige/"
                  "pool/main/q/qemu/qemu-block-extra_7.2_amd64.deb  404 Not Found")),
          "E: 404 missing package not busy despite W: lock warning and qemu-block-extra");
    check(PackageKitService::isBusyError(
              0, QStringLiteral("E: Could not get lock /var/lib/dpkg/lock-frontend")),
          "busy by E: could not get lock");
    check(PackageKitService::isBusyError(
              0, QStringLiteral("E: dpkg was interrupted, you must manually run "
                                "'dpkg --configure -a' to correct the problem.")),
          "busy by E: dpkg was interrupted");
    check(PackageKitService::isBusyError(
              0, QStringLiteral("E: Unable to acquire the dpkg frontend lock "
                                "(/var/lib/dpkg/lock-frontend), is another process using it?")),
          "busy by dpkg frontend lock phrase");
    check(!PackageKitService::isBusyError(
              0, QStringLiteral("W: Not using locking for read only lock file "
                                "/var/lib/dpkg/lock-frontend")),
          "warning-only detail not busy");
    // 没有 E: 行的 detail（即使含 lock/busy 字面量）一律非忙。
    check(!PackageKitService::isBusyError(0, QStringLiteral("packagekit is locked by another process")),
          "non-E: locked detail not busy");
    check(!PackageKitService::isBusyError(0, QStringLiteral("daemon busy")), "non-E: daemon busy not busy");
    check(!PackageKitService::isBusyError(0, QStringLiteral("no network")), "no-network not busy");
    check(!PackageKitService::isBusyError(0, QString()), "empty detail not busy");
}

static void testErrorMapping()
{
    const QString busy = PackageKitService::errorMessage(
        0, QStringLiteral("E: Could not get lock /var/lib/dpkg/lock-frontend"));
    check(busy == QStringLiteral("系统正在安装更新，稍后重试"), "busy mapped to retry hint (T-16)");
    const QString plain = PackageKitService::errorMessage(7, QStringLiteral("failed to connect to mirror"));
    check(plain == QStringLiteral("failed to connect to mirror"), "unmapped error kept as detail (B13)");
    const QString noDetail = PackageKitService::errorMessage(9, QString());
    check(noDetail.contains(QStringLiteral("9")), "no-detail error keeps code");
}

static void testExitMapping()
{
    // PkExitEnum：unknown=0, success=1, failed=2, cancelled=3, key-required=4,
    // eula-required=5, need-reboot=6（M1-⑫ 修正，旧用例按错位枚举写成 success=0）。
    check(PackageKitService::exitFromFinished(1) == PackageKitService::Exit::Success, "exit success");
    check(PackageKitService::exitFromFinished(2) == PackageKitService::Exit::Failed, "exit failed");
    check(PackageKitService::exitFromFinished(3) == PackageKitService::Exit::Cancelled, "exit cancelled");
    check(PackageKitService::exitFromFinished(6) == PackageKitService::Exit::NeedRestart, "exit need-reboot");
    check(PackageKitService::exitFromFinished(0) == PackageKitService::Exit::Failed, "exit unknown failed");
    check(PackageKitService::exitFromFinished(99) == PackageKitService::Exit::Failed, "unknown exit conservative failed");
}

static void testRestartDecision()
{
    check(PackageKitService::needsRestart(true, false), "restart by RequireRestart signal");
    check(PackageKitService::needsRestart(false, true), "restart by /var/run/reboot-required marker");
    check(PackageKitService::needsRestart(true, true), "restart by both");
    check(!PackageKitService::needsRestart(false, false), "no restart");
}

static void testInstallSetSingleSource()
{
    const QStringList a = PackageKitService::installSet();
    const QStringList b = env::EnvDetector::installSet();
    check(a == b, "install set single source with EnvDetector");
    check(a.size() == 6 && a.contains(QStringLiteral("qemu-system-x86")), "install set 6 pkgs");
}

static void testUpdateWhitelist()
{
    check(PackageKitService::packageNameFromId(
              QStringLiteral("qemu-system-x86;1:7.2;amd64;repo"))
              == QStringLiteral("qemu-system-x86"), "package name from id");
    check(PackageKitService::packageNameFromId(QString()).isEmpty(), "empty id -> empty name");

    const QStringList ids{
        QStringLiteral("qemu-system-x86;1:7.2;amd64;repo"),
        QStringLiteral("bash;5.2;amd64;repo"),
        QStringLiteral("ovmf;2023.11;amd64;repo"),
        QStringLiteral("qemu-system-x86;1:7.3;amd64;repo"),
    };
    const QStringList filtered = PackageKitService::whitelistedUpdateIds(ids);
    check(filtered.size() == 2, "update ids filtered to whitelist and deduped");
    check(filtered.at(0).startsWith(QStringLiteral("qemu-system-x86;1:7.2")),
          "first duplicate kept (order preserved)");
    check(filtered.at(1).startsWith(QStringLiteral("ovmf;")), "second whitelisted id kept");
    check(PackageKitService::whitelistedUpdateIds({QStringLiteral("bash;5.2;amd64;repo")}).isEmpty(),
          "non-whitelisted update rejected");
    check(PackageKitService::whitelist().size() == 6, "update whitelist equals install set");
}

static void testAuthorizationDenied()
{
    // M1-⑬：polkit 关闭授权框/拒绝授权 → 中性取消，不按失败处理。
    check(PackageKitService::isAuthorizationDenied(
              QStringLiteral("Failed to obtain authentication")), "obtain auth denied");
    check(PackageKitService::isAuthorizationDenied(QStringLiteral("Not authorized")), "not authorized denied");
    check(PackageKitService::isAuthorizationDenied(
              QStringLiteral("Authorization failed")), "authorization failed denied");
    check(!PackageKitService::isAuthorizationDenied(
              QStringLiteral("packagekit is locked by another process")), "lock is not auth denied");
    check(!PackageKitService::isAuthorizationDenied(QString()), "empty detail not auth denied");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testMethodNames();
    testProgress();
    testSignalOwnership();
    testBusyError();
    testAuthorizationDenied();
    testErrorMapping();
    testExitMapping();
    testRestartDecision();
    testInstallSetSingleSource();
    testUpdateWhitelist();
    std::printf("%s: packagekitservice %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
