#include "helper/helperguard.h"
#include "base/helperclient.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <cstdio>

// 断言式单测：helper 安全判定层 + HelperClient 纯函数层。
// 不执行任何真实提权、不改组、不停起服务、不读日志。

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

static void testOperationWhitelist()
{
    using namespace helperguard;
    check(operationName(Operation::AddGroups) == QStringLiteral("add-groups"), "op name add");
    check(operationName(Operation::BridgeCtl) == QStringLiteral("bridge-ctl"), "op name bridge");
    check(operationName(Operation::AptPrefetch) == QStringLiteral("apt-prefetch"),
          "op name apt-prefetch");
    Operation op;
    check(parseOperation(QStringLiteral("apt-prefetch"), op) && op == Operation::AptPrefetch
              && isAllowedOperation(op),
          "parse and allow apt-prefetch");
    check(parseOperation(QStringLiteral("read-vm-log"), op) && op == Operation::ReadVmLog, "parse read-vm-log");
    check(!parseOperation(QStringLiteral("rm-rf"), op), "reject unknown op");
    check(isAllowedOperation(Operation::AddGroups), "allow add-groups");
    check(isAllowedOperation(Operation::RemoveGroups), "allow remove-groups");
    check(isAllowedOperation(Operation::ServiceCtl), "allow service-ctl");
    check(isAllowedOperation(Operation::ReadVmLog), "allow read-vm-log");
    check(!isAllowedOperation(Operation::BridgeCtl), "DENY bridge-ctl in phase 1 (v4.2)");
}

static void testUserGroupValidation()
{
    using namespace helperguard;
    check(validUserName(QStringLiteral("Another")), "valid user");
    check(validUserName(QStringLiteral("user_1")), "valid user underscore");
    check(!validUserName(QStringLiteral("root;id")), "reject shell metachar");
    check(!validUserName(QStringLiteral("../etc")), "reject path in user");
    check(!validUserName(QString()), "reject empty user");
    check(validGroupName(QStringLiteral("libvirt")), "group libvirt");
    check(validGroupName(QStringLiteral("kvm")), "group kvm");
    check(!validGroupName(QStringLiteral("root")), "reject other group");
    check(uidAtLeast1000(1000), "uid 1000 allowed");
    check(!uidAtLeast1000(0), "uid 0 (root) rejected");
    check(!uidAtLeast1000(999), "system uid rejected");
}

static void testDomainAndLogPath()
{
    using namespace helperguard;
    check(validDomainName(QStringLiteral("linux2022")), "valid domain");
    check(validDomainName(QStringLiteral("win-11_test")), "valid domain with -_");
    check(!validDomainName(QStringLiteral("..")), "reject ..");
    check(!validDomainName(QStringLiteral(".")), "reject .");
    check(!validDomainName(QStringLiteral("a/b")), "reject slash");
    check(!validDomainName(QStringLiteral("a\\b")), "reject backslash");
    check(!validDomainName(QStringLiteral("../etc/passwd")), "reject traversal");
    check(!validDomainName(QString()), "reject empty domain");
    const QString path = safeLogPath(QStringLiteral("linux2022"));
    check(path == QStringLiteral("/var/log/libvirt/qemu/linux2022.log"), "safe log path");
    check(path.startsWith(QStringLiteral("/var/log/libvirt/qemu/")), "log path within whitelist prefix");
    check(safeLogPath(QStringLiteral("..")).isEmpty(), "unsafe domain yields empty path");
}

static void testServiceCtl()
{
    using namespace helperguard;
    ServiceAction a;
    check(parseServiceAction(QStringLiteral("start"), a) && a == ServiceAction::Start, "parse start");
    check(parseServiceAction(QStringLiteral("disable"), a) && a == ServiceAction::Disable, "parse disable");
    check(!parseServiceAction(QStringLiteral("restart"), a), "reject restart action");
    check(isAllowedServiceAction(ServiceAction::Stop), "allow stop");
    check(fixedServiceName() == QStringLiteral("libvirtd"), "fixed service name");
    const QStringList argv = serviceCtlArgv(ServiceAction::Start);
    check(argv.size() == 3 && argv.at(1) == QStringLiteral("start")
          && argv.at(2) == QStringLiteral("libvirtd"), "systemctl start libvirtd argv");
}

static void testArgvNoShell()
{
    using namespace helperguard;
    const QStringList add = addGroupsArgv(QStringLiteral("Another"));
    check(add.at(0) == QStringLiteral("/usr/sbin/usermod")
          && add.at(1) == QStringLiteral("-aG")
          && add.at(2) == QStringLiteral("libvirt,kvm")
          && add.at(3) == QStringLiteral("Another"), "usermod argv exact");
    const QStringList rm = removeGroupsArgv(QStringLiteral("Another"), QStringLiteral("kvm"));
    check(rm.at(0) == QStringLiteral("/usr/bin/gpasswd")
          && rm.at(2) == QStringLiteral("Another")
          && rm.at(3) == QStringLiteral("kvm"), "gpasswd argv exact");
    const QStringList log = readVmLogArgv(QStringLiteral("linux2022"));
    check(log.at(0) == QStringLiteral("/usr/bin/cat")
          && log.at(1) == QStringLiteral("/var/log/libvirt/qemu/linux2022.log"), "cat argv exact");
    // 所有 argv 均不含 shell 元字符（不经 shell，这是纵深防御断言）
    const QStringList all = add + rm + log;
    for (const QString &s : all)
        check(!s.contains(QLatin1Char(';')) && !s.contains(QLatin1Char('|'))
              && !s.contains(QLatin1Char('&')) && !s.contains(QLatin1Char('`')), "argv no shell meta");
}

static void testHelperClient()
{
    check(HelperClient::resultFromExitCode(0) == HelperClient::Result::Success, "exit 0 success");
    check(HelperClient::resultFromExitCode(126) == HelperClient::Result::Cancelled, "exit 126 cancelled");
    check(HelperClient::resultFromExitCode(127) == HelperClient::Result::Cancelled, "exit 127 cancelled");
    check(HelperClient::resultFromExitCode(2) == HelperClient::Result::Failed, "exit 2 failed");
    const QStringList argv = HelperClient::buildPkexecArgv(
                QStringLiteral("/usr/lib/kvm-assistant/setup-helper"),
                QStringLiteral("add-groups"), {QStringLiteral("Another")});
    check(argv.size() == 4 && argv.at(0) == QStringLiteral("pkexec")
          && argv.at(1) == QStringLiteral("/usr/lib/kvm-assistant/setup-helper")
          && argv.at(2) == QStringLiteral("add-groups")
          && argv.at(3) == QStringLiteral("Another"), "pkexec argv exact");
    check(HelperClient::defaultHelperPath() == QStringLiteral("/usr/lib/kvm-assistant/setup-helper"),
          "default helper path");
}

static void testUninstallSupport()
{
    using namespace helperguard;
    check(operationName(Operation::ListLibvirtClients) == QStringLiteral("list-libvirt-clients"),
          "op name list-libvirt-clients");
    check(operationName(Operation::PurgeConfig) == QStringLiteral("purge-libvirt-config"),
          "op name purge");
    Operation op = Operation::BridgeCtl;
    check(parseOperation(QStringLiteral("list-libvirt-clients"), op)
              && op == Operation::ListLibvirtClients, "parse list-libvirt-clients");
    check(parseOperation(QStringLiteral("purge-libvirt-config"), op)
              && op == Operation::PurgeConfig, "parse purge");
    check(isAllowedOperation(Operation::ListLibvirtClients), "allow list-libvirt-clients");
    check(isAllowedOperation(Operation::PurgeConfig), "allow purge-libvirt-config");

    qint64 pid = 0;
    check(validPidArg(QStringLiteral("1234"), pid) && pid == 1234, "valid pid");
    check(!validPidArg(QStringLiteral("0"), pid), "reject pid 0");
    check(!validPidArg(QStringLiteral("-5"), pid), "reject negative pid");
    check(!validPidArg(QStringLiteral("12a"), pid), "reject non-numeric pid");
    check(!validPidArg(QString(), pid), "reject empty pid");

    const QStringList purge = purgeConfigArgv();
    check(purge.size() == 4 && purge.at(0) == QStringLiteral("/usr/bin/rm")
              && purge.at(1) == QStringLiteral("-rf")
              && purge.at(2) == QStringLiteral("--")
              && purge.at(3) == QStringLiteral("/etc/libvirt"), "purge argv fixed path");
    check(binaryFor(Operation::ListLibvirtClients).isEmpty(), "list op has no external binary");
}

static void testAptFallback()
{
    using namespace helperguard;
    check(operationName(Operation::AptInstall) == QStringLiteral("apt-install"), "op name apt-install");
    check(operationName(Operation::AptRemove) == QStringLiteral("apt-remove"), "op name apt-remove");
    Operation op = Operation::BridgeCtl;
    check(parseOperation(QStringLiteral("apt-install"), op) && op == Operation::AptInstall,
          "parse apt-install");
    check(parseOperation(QStringLiteral("apt-remove"), op) && op == Operation::AptRemove,
          "parse apt-remove");
    check(isAllowedOperation(Operation::AptInstall), "allow apt-install");
    check(isAllowedOperation(Operation::AptRemove), "allow apt-remove");
    check(binaryFor(Operation::AptInstall) == QStringLiteral("/usr/bin/apt-get"), "apt binary");

    // 白名单必须与 envdetector 的安装集一致（6 个）。
    const QStringList fixed{QStringLiteral("qemu-system-x86"), QStringLiteral("qemu-utils"),
                            QStringLiteral("libvirt-daemon-system"), QStringLiteral("libvirt-clients"),
                            QStringLiteral("ovmf"), QStringLiteral("swtpm")};
    check(kvmPackageSet() == fixed, "kvm package set matches install set");
    check(isKvmPackage(QStringLiteral("ovmf")), "ovmf in set");
    check(!isKvmPackage(QStringLiteral("bash")), "bash not in set");
    check(validAptPackages({}), "empty list = whole set");
    check(validAptPackages({QStringLiteral("ovmf")}), "single whitelisted ok");
    check(!isKvmPackage(QStringLiteral("virt-viewer")), "viewer is not in core install set");
    check(validAptPackages({QStringLiteral("virt-viewer")}), "viewer whitelisted for auto install");
    check(!validAptPackages({QStringLiteral("bash")}), "reject non-whitelisted");
    check(!validAptPackages({QStringLiteral("ovmf"), QStringLiteral("bash")}),
          "reject mixed list");

    const QStringList install = aptArgv(true, {});
    check(install.size() == 6 + fixed.size(), "apt install argv length");
    check(install.at(0) == QStringLiteral("/usr/bin/apt-get") && install.at(1) == QStringLiteral("-y")
              && install.at(4) == QStringLiteral("install") && install.at(5) == QStringLiteral("--"),
          "apt install argv prefix");
    const QStringList viewerInstall = aptArgv(true, {QStringLiteral("virt-viewer")});
    check(viewerInstall.last() == QStringLiteral("virt-viewer"), "viewer reaches apt argv");
    const QStringList remove = aptArgv(false, {QStringLiteral("ovmf")});
    check(remove.at(4) == QStringLiteral("remove") && remove.last() == QStringLiteral("ovmf")
              && remove.size() == 7, "apt remove target");
    // 注入类包名不进入 argv（argv 直传，且双重白名单过滤）。
    const QStringList injected = aptArgv(true, {QStringLiteral("ovmf;rm -rf /")});
    check(!injected.contains(QStringLiteral("ovmf;rm -rf /")), "reject injected package");
}

static void testAptUpgrade()
{
    using namespace helperguard;
    check(operationName(Operation::AptUpgrade) == QStringLiteral("apt-upgrade"),
          "op name apt-upgrade");
    Operation op = Operation::BridgeCtl;
    check(parseOperation(QStringLiteral("apt-upgrade"), op) && op == Operation::AptUpgrade,
          "parse apt-upgrade");
    check(isAllowedOperation(Operation::AptUpgrade), "allow apt-upgrade");

    const QStringList fixed = kvmPackageSet();
    const QStringList argv = aptUpgradeArgv({});
    check(argv.size() == 7 + fixed.size(), "apt upgrade argv length");
    check(argv.at(0) == QStringLiteral("/usr/bin/apt-get"), "apt upgrade binary");
    check(argv.at(1) == QStringLiteral("-y"), "apt upgrade -y");
    check(argv.at(3) == QStringLiteral("DPkg::Lock::Timeout=120"), "apt upgrade lock timeout");
    check(argv.at(4) == QStringLiteral("install"), "apt upgrade uses install subcommand");
    check(argv.at(5) == QStringLiteral("--only-upgrade"), "apt upgrade only-upgrade");
    check(argv.at(6) == QStringLiteral("--"), "apt upgrade argv separator");
    check(argv.mid(7) == fixed, "apt upgrade targets install set");

    const QStringList single = aptUpgradeArgv({QStringLiteral("libvirt-clients")});
    check(single.last() == QStringLiteral("libvirt-clients") && single.size() == 8,
          "apt upgrade single target");
    const QStringList injected = aptUpgradeArgv({QStringLiteral("ovmf;rm -rf /")});
    check(!injected.contains(QStringLiteral("ovmf;rm -rf /")), "apt upgrade rejects injected package");
    check(injected.last() == QStringLiteral("--"), "apt upgrade injected target filtered out");
    check(!validAptPackages({QStringLiteral("bash")}), "apt upgrade whitelist rejects bash");
}

static void testCountLibvirtClients()
{
    using namespace helperguard;
    // 假 proc 树：2 个连接（其中一个是待排除 PID），1 个非 libvirt fd。
    QTemporaryDir root;
    check(root.isValid(), "temp proc root");
    const QString base = root.path();

    auto makeProc = [&base](const QString &pid, const QStringList &targets) {
        QDir().mkpath(base + QLatin1Char('/') + pid + QStringLiteral("/fd"));
        int i = 3;
        for (const QString &target : targets) {
            const QString path = QStringLiteral("%1/%2/fd/%3").arg(base, pid).arg(i++);
            QFile::link(target, path);   // 目标可不存在，readlink 仍返回字符串
        }
    };
    makeProc(QStringLiteral("100"), {QStringLiteral("/run/libvirt/libvirt-sock"),
                                     QStringLiteral("/dev/null")});
    makeProc(QStringLiteral("200"), {QStringLiteral("/run/libvirt/libvirt-sock-ro")});
    makeProc(QStringLiteral("300"), {QStringLiteral("/var/lib/libvirt/images/a.qcow2")});

    check(countLibvirtClients(base, 0) == 2, "counts libvirt sockets only");
    check(countLibvirtClients(base, 200) == 1, "excludes caller pid");
    check(countLibvirtClients(base + QStringLiteral("/missing"), 0) == 0, "missing proc root -> 0");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testOperationWhitelist();
    testUserGroupValidation();
    testDomainAndLogPath();
    testServiceCtl();
    testArgvNoShell();
    testHelperClient();
    testUninstallSupport();
    testAptFallback();
    testAptUpgrade();
    testCountLibvirtClients();
    std::printf("%s: helper %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
