#include "base/envdetector.h"

#include <QCoreApplication>
#include <QMap>
#include <QThread>

#include <cstdio>

using namespace env;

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

static QMap<QString, QString> allInstalled()
{
    QMap<QString, QString> m;
    for (const QString &pkg : EnvDetector::installSet())
        m.insert(pkg, QStringLiteral("install ok installed"));
    return m;
}

static void testCpuVirt()
{
    check(EnvDetector::cpuVirt(QStringLiteral("flags : fpu vmx ept")).state == State::Green, "cpu vmx green");
    check(EnvDetector::cpuVirt(QStringLiteral("flags : fpu svm")).state == State::Green, "cpu svm green");
    const auto none = EnvDetector::cpuVirt(QStringLiteral("flags : fpu ept"));
    check(none.state == State::Yellow && none.guidance == Guidance::BiosEnable, "cpu no virt yellow+bios");
}

static void testKvmModule()
{
    check(EnvDetector::kvmModule(QStringLiteral("kvm_intel 303104 0\nkvm 1146880 1 kvm_intel")).state == State::Green, "module intel green");
    check(EnvDetector::kvmModule(QStringLiteral("kvm_amd 167936 0")).state == State::Green, "module amd green");
    const auto none = EnvDetector::kvmModule(QStringLiteral("vboxdrv 565248 0"));
    check(none.state == State::Red && none.guidance == Guidance::ReloadModule, "module missing red");
}

static void testDevKvmTwoStates()
{
    const auto missing = EnvDetector::devKvm(false, false, false);
    check(missing.state == State::Red && missing.guidance == Guidance::PassthroughOrNested, "F1 node missing -> passthrough guidance");
    const auto noaccess = EnvDetector::devKvm(true, false, false);
    check(noaccess.state == State::Red && noaccess.guidance == Guidance::AddGroups, "F1 node present no access -> groups guidance");
    check(EnvDetector::devKvm(true, true, false).guidance == Guidance::AddGroups, "F1 write-only denied -> groups guidance");
    check(EnvDetector::devKvm(true, true, true).state == State::Green, "F1 node rw green");
    check(missing.guidance != noaccess.guidance, "F1 two states distinguishable");
}

static void testPackages()
{
    check(EnvDetector::packages(allInstalled()).state == State::Green, "packages all installed green");
    auto m = allInstalled();
    m.remove(QStringLiteral("ovmf"));
    const auto missing = EnvDetector::packages(m);
    check(missing.state == State::Red && missing.guidance == Guidance::InstallPackages, "packages missing red");
    check(missing.detail.contains(QStringLiteral("ovmf")), "packages missing detail names ovmf");
    m = allInstalled();
    m.insert(QStringLiteral("swtpm"), QStringLiteral("deinstall ok config-files"));
    const auto removed = EnvDetector::packages(m);
    check(removed.state == State::Red && removed.guidance == Guidance::InstallPackages,
          "packages rc (config-files) treated as not installed");
    m = allInstalled();
    m.insert(QStringLiteral("swtpm"), QStringLiteral("install ok half-configured"));
    const auto broken = EnvDetector::packages(m);
    check(broken.state == State::Yellow && broken.guidance == Guidance::RepairPackages, "packages half-configured yellow+repair");
}

static void testGroups()
{
    check(EnvDetector::groups(true, true).state == State::Green, "groups effective green");
    const auto pending = EnvDetector::groups(true, false);
    check(pending.state == State::Yellow && pending.guidance == Guidance::Relogin, "groups added not effective -> relogin");
    const auto absent = EnvDetector::groups(false, false);
    check(absent.state == State::Red && absent.guidance == Guidance::AddGroups, "groups absent -> add");
}

static void testSessionGroups()
{
    // 纯函数：/etc/group 成员 + 会话补充组快照的两种布尔通道。
    SessionGroupInfo effective;
    effective.libvirtInEtc = true;
    effective.libvirtEffective = true;
    effective.kvmInEtc = true;
    effective.kvmEffective = true;
    check(effective.inEtc() && effective.effective(), "session groups both effective");

    SessionGroupInfo pending;
    pending.libvirtInEtc = true;
    pending.kvmInEtc = true;
    check(pending.inEtc() && !pending.effective(), "session groups in /etc but not effective");

    SessionGroupInfo absent;
    check(!absent.inEtc() && !absent.effective(), "session groups absent");

    // 诊断文案：未生效时明确提示"重启/重新打开"；已生效时引导"重新检测"；未加组时提示"重新加组"。
    const QString pendingText = EnvDetector::describeSessionGroups(pending);
    check(pendingText.contains(QStringLiteral("重启"))
              && pendingText.contains(QStringLiteral("重新打开")),
          "pending diagnostic advises reboot and reopen");
    check(EnvDetector::describeSessionGroups(effective).contains(QStringLiteral("重新检测")),
          "effective diagnostic advises recheck");
    check(EnvDetector::describeSessionGroups(absent).contains(QStringLiteral("加组")),
          "absent diagnostic advises add-groups");
}

static void testLibvirtObject()
{
    const auto missing = EnvDetector::libvirtObject(false, false, false, Card::DefaultNet);
    check(missing.state == State::Red && missing.guidance == Guidance::DefineNet, "net missing red+define");
    const auto inactive = EnvDetector::libvirtObject(true, false, false, Card::DefaultNet);
    check(inactive.state == State::Yellow, "net inactive yellow");
    const auto noautoNet = EnvDetector::libvirtObject(true, true, false, Card::DefaultNet);
    check(noautoNet.state == State::Yellow && noautoNet.guidance == Guidance::DefineNet, "net no autostart yellow+definenet");
    // 存储池已激活即视为就绪，开机自启与否不应阻塞环境检查。
    check(EnvDetector::libvirtObject(true, true, false, Card::DefaultPool).state == State::Green,
          "pool active without autostart green");
    check(EnvDetector::libvirtObject(true, true, true, Card::DefaultPool).state == State::Green, "pool full green");
    const auto inactivePool = EnvDetector::libvirtObject(true, false, true, Card::DefaultPool);
    check(inactivePool.state == State::Yellow && inactivePool.guidance == Guidance::DefinePool,
          "pool inactive yellow+definepool");
}

static void testWin11()
{
    check(EnvDetector::win11Ready(true, true).state == State::Green, "win11 ready green");
    // 缺件用界面显示名（OVMF / vTPM），不是 dpkg 包名（ovmf / swtpm）。
    const auto noSwtpm = EnvDetector::win11Ready(true, false);
    check(noSwtpm.state == State::Red && noSwtpm.detail.contains(QStringLiteral("vTPM")),
          "win11 missing names vTPM");
    const auto noOvmf = EnvDetector::win11Ready(false, true);
    check(noOvmf.state == State::Red && noOvmf.detail.contains(QStringLiteral("OVMF")),
          "win11 missing names OVMF");
    check(EnvDetector::win11Ready(false, false).detail.contains(QStringLiteral("OVMF"))
              && EnvDetector::win11Ready(false, false).detail.contains(QStringLiteral("vTPM")),
          "win11 missing lists both");
}

static void testRealHost()
{
    EnvDetector detector;
    const auto cards = detector.detectAll();
    check(cards.size() == 9, "nine cards");
    // 逐卡校验顺序，与方案 §2.1.1 九卡清单一致；只测首尾会漏掉中间两卡互换（曾发生 libvirtd/groups 错位）。
    const Card expected[] = {Card::CpuVirt, Card::KvmModule, Card::DevKvm, Card::Packages,
                             Card::Libvirtd, Card::Groups, Card::DefaultNet, Card::DefaultPool,
                             Card::Win11Ready};
    const char *names[] = {"cpu-virt", "kvm-module", "dev-kvm", "packages", "libvirtd",
                           "groups", "default-net", "default-pool", "win11-ready"};
    const char *states[] = {"GREEN", "YELLOW", "RED"};
    for (int i = 0; i < cards.size() && i < 9; ++i) {
        check(cards[i].card == expected[i], names[i]);  // 顺序断言：名字即卡 id
        std::printf("INFO: host card %s = %s (%s)\n", names[i],
                    states[static_cast<int>(cards[i].state)],
                    cards[i].detail.toUtf8().constData());
    }

    const HostInfo host = detector.hostInfo();
    check(host.threads == QThread::idealThreadCount() && host.threads > 0, "host threads");
    check(host.memTotalKiB > 0, "host memory");
    for (const PoolSpace &p : host.pools)
        std::printf("INFO: host pool %s path=%s available=%llu bytes\n",
                    p.name.toUtf8().constData(), p.path.toUtf8().constData(),
                    static_cast<unsigned long long>(p.availableBytes));
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testCpuVirt();
    testKvmModule();
    testDevKvmTwoStates();
    testPackages();
    testGroups();
    testSessionGroups();
    testLibvirtObject();
    testWin11();
    testRealHost();
    std::printf("%s: envdetector %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}