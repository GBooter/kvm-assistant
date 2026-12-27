// P5：EnvController 逻辑测试（envdetector/envmanagerlogic/setuporchestrator/packagekit 信号 + 动作下发）。
#include "view/envcontroller.h"

#include "base/helperclient.h"
#include "base/libvirtservice.h"
#include "base/packagekitservice.h"
#include "base/repairplan.h"
#include "base/setuporchestrator.h"
#include "view/shellstate.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QVariantList>
#include <QVariantMap>

class TestEnvController : public QObject
{
    Q_OBJECT

private slots:
    void test_cardsAndCounts();
    void test_libvirtDerivedCards();
    void test_installRepairSignalsAndLogs();
    void test_packageHelperAndUninstall();
    void test_rejectionsAndCardActions();

private:
    static env::CardResult makeCard(env::Card card, env::State state, env::Guidance guidance,
                                    const QString &detail = QString());
    static QVector<env::CardResult> localGreen();
    static QVector<env::CardResult> libvirtGreen();
    static QVector<env::CardResult> localMixed(env::State targetState, env::Card targetCard,
                                               env::Guidance targetGuidance,
                                               const QString &detail = QString());
    static QVariantMap cardByKey(const QVariantList &cards, const QString &key);
};

env::CardResult TestEnvController::makeCard(env::Card card, env::State state,
                                            env::Guidance guidance, const QString &detail)
{
    env::CardResult result;
    result.card = card;
    result.state = state;
    result.guidance = guidance;
    result.detail = detail;
    return result;
}

QVector<env::CardResult> TestEnvController::localGreen()
{
    return {
        makeCard(env::Card::CpuVirt, env::State::Green, env::Guidance::None),
        makeCard(env::Card::KvmModule, env::State::Green, env::Guidance::None),
        makeCard(env::Card::DevKvm, env::State::Green, env::Guidance::None),
        makeCard(env::Card::Packages, env::State::Green, env::Guidance::None),
        makeCard(env::Card::Groups, env::State::Green, env::Guidance::None),
        makeCard(env::Card::Win11Ready, env::State::Green, env::Guidance::None),
    };
}

QVector<env::CardResult> TestEnvController::libvirtGreen()
{
    return {
        makeCard(env::Card::Libvirtd, env::State::Green, env::Guidance::None),
        makeCard(env::Card::DefaultNet, env::State::Green, env::Guidance::None),
        makeCard(env::Card::DefaultPool, env::State::Green, env::Guidance::None),
    };
}

QVector<env::CardResult> TestEnvController::localMixed(env::State targetState, env::Card targetCard,
                                                       env::Guidance targetGuidance,
                                                       const QString &detail)
{
    QVector<env::CardResult> cards = localGreen();
    for (env::CardResult &card : cards) {
        if (card.card == targetCard) {
            card.state = targetState;
            card.guidance = targetGuidance;
            card.detail = detail;
        }
    }
    return cards;
}

QVariantMap TestEnvController::cardByKey(const QVariantList &cards, const QString &key)
{
    for (const QVariant &value : cards) {
        const QVariantMap map = value.toMap();
        if (map.value(QStringLiteral("key")).toString() == key)
            return map;
    }
    return {};
}

void TestEnvController::test_cardsAndCounts()
{
    LibvirtService libvirt;
    ShellState shell;
    PackageKitService packageKit;
    HelperClient helper;
    QTemporaryDir dir;
    SetupOrchestrator orchestrator(nullptr, nullptr, nullptr, dir.path());
    EnvController env(&libvirt, &orchestrator, &packageKit, &helper, &shell);

    env::HostInfo host;
    host.threads = 16;
    host.memTotalKiB = 30ull * 1024 * 1024;
    env.applyLibvirtCards(libvirtGreen());
    env.setLocalOverride(localMixed(env::State::Red, env::Card::Packages,
                                    env::Guidance::InstallPackages, QStringLiteral("缺少 swtpm")),
                         host);
    env.refresh();

    QVERIFY(env.loaded());
    QCOMPARE(env.cardCount(), 9);
    QCOMPARE(env.greenCount(), 8);
    QCOMPARE(env.yellowCount(), 0);
    QCOMPARE(env.redCount(), 1);
    QCOMPARE(env.missingCount(), 1);
    QVERIFY(!env.envReady());
    QCOMPARE(env.badgeText(), QStringLiteral("8 / 9 项就绪"));
    QCOMPARE(env.summaryText(), QStringLiteral("九项检测：正常 8 · 注意 0 · 需处理 1"));
    QCOMPARE(env.missingTitles(), QStringList({QStringLiteral("组件包")}));
    QVERIFY(env.hostText().contains(QStringLiteral("16 线程")));
    QVERIFY(env.hostText().contains(QStringLiteral("30.0 GiB")));
    QVERIFY(env.installListText().contains(QStringLiteral("qemu-system-x86")));
    QVERIFY(!shell.envReady());
    QCOMPARE(shell.envMissingCount(), 1);

    const QVariantList cards = env.cards();
    const QVariantMap cpu = cardByKey(cards, QStringLiteral("cpuVirt"));
    QCOMPARE(cpu.value(QStringLiteral("title")).toString(), QStringLiteral("CPU 虚拟化"));
    QCOMPARE(cpu.value(QStringLiteral("stateKey")).toString(), QStringLiteral("green"));
    QCOMPARE(cpu.value(QStringLiteral("stateText")).toString(), QStringLiteral("正常"));
    QVERIFY(cpu.value(QStringLiteral("detail")).toString().contains(QStringLiteral("硬件虚拟化")));
    QVERIFY(cpu.value(QStringLiteral("actionLabel")).toString().isEmpty());
    QVERIFY(!cpu.value(QStringLiteral("actionEnabled")).toBool());

    const QVariantMap packages = cardByKey(cards, QStringLiteral("packages"));
    QCOMPARE(packages.value(QStringLiteral("stateKey")).toString(), QStringLiteral("red"));
    QCOMPARE(packages.value(QStringLiteral("stateText")).toString(), QStringLiteral("需处理"));
    QCOMPARE(packages.value(QStringLiteral("detail")).toString(), QStringLiteral("缺少 swtpm"));
    QVERIFY(packages.value(QStringLiteral("guidance")).toString().contains(QStringLiteral("一键安装")));
    QCOMPARE(packages.value(QStringLiteral("actionLabel")).toString(), QStringLiteral("一键安装"));
    QVERIFY(packages.value(QStringLiteral("actionEnabled")).toBool());

    // 全部就绪 → envReady=9/9，Shell chip/库/主页状态同步。
    env.setLocalOverride(localGreen(), host);
    env.refresh();
    QVERIFY(env.envReady());
    QCOMPARE(env.missingCount(), 0);
    QCOMPARE(env.summaryText(), QStringLiteral("九项检测全部正常"));
    QCOMPARE(env.badgeText(), QStringLiteral("9 / 9 项就绪"));
    QVERIFY(env.missingTitles().isEmpty());
    QVERIFY(shell.envReady());
    QCOMPARE(shell.envMissingCount(), 0);

    // F1：/dev/kvm 缺失（PassthroughOrNested）不得出现加组/一键按钮；黄色项有修复建议。
    QVector<env::CardResult> f1 = localGreen();
    for (env::CardResult &card : f1) {
        if (card.card == env::Card::DevKvm) {
            card.state = env::State::Red;
            card.guidance = env::Guidance::PassthroughOrNested;
            card.detail = QStringLiteral("/dev/kvm 不存在");
        }
        if (card.card == env::Card::Groups) {
            card.state = env::State::Yellow;
            card.guidance = env::Guidance::Relogin;
            card.detail = QStringLiteral("权限已写入，当前会话未生效");
        }
    }
    env.setLocalOverride(f1, host);
    env.refresh();
    QCOMPARE(env.greenCount(), 7);
    QCOMPARE(env.yellowCount(), 1);
    QCOMPARE(env.redCount(), 1);
    const QVariantList f1Cards = env.cards();
    const QVariantMap devKvm = cardByKey(f1Cards, QStringLiteral("devKvm"));
    QVERIFY(devKvm.value(QStringLiteral("guidance")).toString().contains(QStringLiteral("/dev/kvm")));
    QVERIFY(devKvm.value(QStringLiteral("guidance")).toString().contains(QStringLiteral("透传")));
    QVERIFY(devKvm.value(QStringLiteral("actionLabel")).toString().isEmpty());
    QVERIFY(!devKvm.value(QStringLiteral("actionEnabled")).toBool());
    const QVariantMap groups = cardByKey(f1Cards, QStringLiteral("groups"));
    QCOMPARE(groups.value(QStringLiteral("stateKey")).toString(), QStringLiteral("yellow"));
    QCOMPARE(groups.value(QStringLiteral("stateText")).toString(), QStringLiteral("注意"));
    QVERIFY(groups.value(QStringLiteral("guidance")).toString().contains(QStringLiteral("重启")));
    QCOMPARE(groups.value(QStringLiteral("actionLabel")).toString(), QStringLiteral("重启生效"));
    QVERIFY(groups.value(QStringLiteral("actionEnabled")).toBool());
}

void TestEnvController::test_libvirtDerivedCards()
{
    LibvirtService libvirt;
    ShellState shell;
    QTemporaryDir dir;
    SetupOrchestrator orchestrator(nullptr, nullptr, nullptr, dir.path());
    EnvController env(&libvirt, &orchestrator, nullptr, nullptr, &shell);

    env.setLocalOverride(localGreen());
    env.refresh();
    // 未连接：Libvirtd / default 网络 / default 池 三卡红。
    QCOMPARE(env.cardCount(), 9);
    QCOMPARE(env.greenCount(), 6);
    QCOMPARE(env.redCount(), 3);
    QVariantList cards = env.cards();
    QCOMPARE(cardByKey(cards, QStringLiteral("libvirtd")).value(QStringLiteral("stateKey")).toString(),
             QStringLiteral("red"));
    QCOMPARE(cardByKey(cards, QStringLiteral("defaultNet")).value(QStringLiteral("stateKey")).toString(),
             QStringLiteral("red"));

    // 已连接但无快照：libvirtd 绿；网络/池黄（等待快照）。
    libvirt.connectionChanged(true, QString());
    cards = env.cards();
    QCOMPARE(cardByKey(cards, QStringLiteral("libvirtd")).value(QStringLiteral("stateKey")).toString(),
             QStringLiteral("green"));
    QCOMPARE(cardByKey(cards, QStringLiteral("defaultNet")).value(QStringLiteral("stateKey")).toString(),
             QStringLiteral("yellow"));
    QVERIFY(cardByKey(cards, QStringLiteral("defaultNet")).value(QStringLiteral("detail")).toString()
                .contains(QStringLiteral("等待")));

    // 快照：default 网络活动+自启 → 绿；default 池活动（即使未设自启）→ 绿（自启不阻塞就绪）。
    libvirtdata::Snapshot snapshot;
    libvirtdata::NetworkInfo network;
    network.name = QStringLiteral("default");
    network.active = true;
    network.autostart = true;
    snapshot.networks << network;
    libvirtdata::PoolInfo pool;
    pool.name = QStringLiteral("default");
    pool.active = true;
    pool.autostart = false;
    snapshot.pools << pool;
    libvirt.snapshotReady(snapshot);
    cards = env.cards();
    QCOMPARE(cardByKey(cards, QStringLiteral("defaultNet")).value(QStringLiteral("stateKey")).toString(),
             QStringLiteral("green"));
    QVariantMap poolCard = cardByKey(cards, QStringLiteral("defaultPool"));
    QCOMPARE(poolCard.value(QStringLiteral("stateKey")).toString(), QStringLiteral("green"));
    QVERIFY(poolCard.value(QStringLiteral("actionLabel")).toString().isEmpty());
    QCOMPARE(env.yellowCount(), 0);
    QCOMPARE(env.greenCount(), 9);

    // 池停用 → 黄（DefinePool 指引）。
    pool.active = false;
    snapshot.pools.clear();
    snapshot.pools << pool;
    libvirt.snapshotReady(snapshot);
    cards = env.cards();
    poolCard = cardByKey(cards, QStringLiteral("defaultPool"));
    QCOMPARE(poolCard.value(QStringLiteral("stateKey")).toString(), QStringLiteral("yellow"));
    QCOMPARE(poolCard.value(QStringLiteral("actionLabel")).toString(), QStringLiteral("自动补齐"));
    QVERIFY(poolCard.value(QStringLiteral("guidance")).toString().contains(QStringLiteral("自动定义")));
    QCOMPARE(env.yellowCount(), 1);
    QCOMPARE(env.greenCount(), 8);

    // 连接断开：错误详情透出到三卡。
    libvirt.connectionChanged(false, QStringLiteral("无法连接 libvirt：权限不足"));
    cards = env.cards();
    const QVariantMap libvirtd = cardByKey(cards, QStringLiteral("libvirtd"));
    QCOMPARE(libvirtd.value(QStringLiteral("stateKey")).toString(), QStringLiteral("red"));
    QVERIFY(libvirtd.value(QStringLiteral("detail")).toString().contains(QStringLiteral("无法连接")));
    QCOMPARE(env.redCount(), 3);
}

void TestEnvController::test_installRepairSignalsAndLogs()
{
    LibvirtService libvirt;
    ShellState shell;
    QTemporaryDir dir;
    // 编排器不接 PackageKit/Helper/Libvirt：动作只走信号与内存态，不触发真实系统副作用。
    SetupOrchestrator orchestrator(nullptr, nullptr, nullptr, dir.path());
    EnvController env(&libvirt, &orchestrator, nullptr, nullptr, &shell);
    env.applyLibvirtCards(libvirtGreen());
    env.setLocalOverride(localMixed(env::State::Red, env::Card::Packages,
                                    env::Guidance::InstallPackages, QStringLiteral("缺少组件")));
    env.refresh();

    QSignalSpy dispatched(&env, &EnvController::actionDispatched);
    QSignalSpy rejected(&env, &EnvController::actionRejected);

    // 一键安装：下发 + 同步阶段/进度态。
    env.install();
    QCOMPARE(dispatched.count(), 1);
    QCOMPARE(dispatched.at(0).at(0).toString(), QStringLiteral("install"));
    QCOMPARE(env.stageKey(), QStringLiteral("S1"));
    QVERIFY(env.progressVisible());
    QVERIFY(env.busy());
    QVERIFY(env.canCancel());
    QVERIFY(env.logText().contains(QStringLiteral("开始一键安装缺失项")));

    // 进度与错误（errorl10n 映射为中文指引）。
    orchestrator.progressChanged(42, QStringLiteral("qemu-system-x86"));
    QCOMPARE(env.progressPercent(), 42);
    QVERIFY(env.progressText().contains(QStringLiteral("qemu-system-x86")));
    orchestrator.errorOccurred(QStringLiteral("Permission denied"));
    QVERIFY(env.errorText().contains(QStringLiteral("权限不足")));
    QVERIFY(!env.progressVisible());
    QVERIFY(!env.busy());
    QVERIFY(rejected.count() >= 1);

    // 取消路径（授权取消/用户取消 → 中性提示，不标红）。
    orchestrator.errorOccurred(QStringLiteral("安装已取消。"));
    QVERIFY(env.noticeText().contains(QStringLiteral("已取消")));
    QVERIFY(env.errorText().isEmpty());

    // 一键修复：步骤进度 + 失败结果 + notes 日志。
    env.repair();
    QCOMPARE(dispatched.last().at(0).toString(), QStringLiteral("repair"));
    orchestrator.repairStarted(3);
    orchestrator.repairProgress(2, 3, QStringLiteral("加入 libvirt/kvm 用户组"));
    QCOMPARE(env.progressPercent(), 33);
    QVERIFY(env.progressText().contains(QStringLiteral("2/3")));
    QVERIFY(env.logText().contains(QStringLiteral("加入 libvirt/kvm 用户组")));
    orchestrator.repairFinished(false, QStringLiteral("加入用户组失败"),
                                {QStringLiteral("note-A")});
    QVERIFY(env.errorText().contains(QStringLiteral("加入用户组失败")));
    QVERIFY(env.errorText().contains(QStringLiteral("note-A")));
    QVERIFY(env.logText().contains(QStringLiteral("note-A")));
    QVERIFY(!env.busy());

    // 修复软件包入口。
    env.repairPackages();
    QCOMPARE(dispatched.last().at(0).toString(), QStringLiteral("repairPackages"));
    orchestrator.repairStarted(1);
    orchestrator.repairFinished(true, QStringLiteral("修复完成"), {QStringLiteral("已自动修复")});
    QVERIFY(env.noticeText().contains(QStringLiteral("修复完成")));
    QVERIFY(env.noticeText().contains(QStringLiteral("已自动修复")));
    QVERIFY(env.errorText().isEmpty());

    // 重启/重登横幅 + 完成态。
    orchestrator.rebootRequired();
    QVERIFY(env.bannerVisible());
    QCOMPARE(env.bannerKind(), QStringLiteral("reboot"));
    QVERIFY(env.bannerText().contains(QStringLiteral("重启")));
    env.dismissBanner();
    QVERIFY(!env.bannerVisible());

    orchestrator.reloginRequired();
    QCOMPARE(env.bannerKind(), QStringLiteral("relogin"));
    QVERIFY(env.bannerText().contains(QStringLiteral("权限已写入")));
    orchestrator.setupNotice(QStringLiteral("default 网络改用备用网段"));
    QVERIFY(env.noticeText().contains(QStringLiteral("备用网段")));
    orchestrator.completed();
    QCOMPARE(env.stageKey(), QStringLiteral("S6"));
    QVERIFY(env.noticeText().contains(QStringLiteral("环境已就绪")));
    QVERIFY(!env.bannerVisible());
    QVERIFY(!env.progressVisible());
    QVERIFY(env.logText().contains(QStringLiteral("环境已就绪")));
}

void TestEnvController::test_packageHelperAndUninstall()
{
    LibvirtService libvirt;
    ShellState shell;
    PackageKitService packageKit;
    HelperClient helper;
    QTemporaryDir dir;
    SetupOrchestrator orchestrator(nullptr, nullptr, nullptr, dir.path());
    EnvController env(&libvirt, &orchestrator, &packageKit, &helper, &shell);
    env.setLocalOverride(localGreen());
    env.applyLibvirtCards(libvirtGreen());
    env.refresh();

    // PackageKit 5 信号 → packageStatus + 日志。
    packageKit.package(QStringLiteral("qemu-system-x86;8.2.0;amd64;deepin"), 1u);
    QVERIFY(env.packageStatus().contains(QStringLiteral("qemu-system-x86")));
    packageKit.progressChanged(PackageKitService::Progress{50, QStringLiteral("libvirt-daemon-system")});
    QVERIFY(env.packageStatus().contains(QStringLiteral("正在处理")));
    QVERIFY(env.packageStatus().contains(QStringLiteral("libvirt-daemon-system")));
    packageKit.details(QStringLiteral("ovmf;2024;all;deepin"), 10u * 1024u * 1024u);
    QVERIFY(env.packageStatus().contains(QStringLiteral("ovmf")));
    QVERIFY(env.packageStatus().contains(QStringLiteral("MiB")));
    packageKit.finished(PackageKitService::Exit::Success, QString());
    QCOMPARE(env.packageStatus(), QStringLiteral("组件操作完成"));
    packageKit.errorOccurred(0, QStringLiteral("not authorized"));
    QVERIFY(env.packageStatus().contains(QStringLiteral("授权已取消")));
    QVERIFY(env.logText().contains(QStringLiteral("PackageKit")));

    // HelperClient::finished → 授权状态 + 日志。
    helper.finished(HelperClient::Result::Cancelled, QString(), QString());
    QCOMPARE(env.helperStatus(), QStringLiteral("授权已取消"));
    QVERIFY(env.logText().contains(QStringLiteral("特权助手")));
    helper.finished(HelperClient::Result::Failed, QString(), QStringLiteral("gpasswd failed"));
    QVERIFY(env.helperStatus().contains(QStringLiteral("gpasswd failed")));

    // 卸载预检：运行中域阻止确认。
    repair::UninstallPrecheck pre;
    pre.libvirtAvailable = true;
    pre.volumeCount = 2;
    pre.volumeGiB = 15;
    pre.runningDomains << QStringLiteral("win10");
    pre.decision.removePackages = true;
    pre.decision.explain = QStringLiteral("保留说明");
    orchestrator.uninstallPrecheckReady(pre);
    QVERIFY(env.precheckVisible());
    QVERIFY(env.precheckBlocked());
    QVERIFY(env.precheckBlockReason().contains(QStringLiteral("win10")));
    QVERIFY(env.precheckSummary().contains(QStringLiteral("2")));
    QVERIFY(env.precheckSummary().contains(QStringLiteral("15")));
    QCOMPARE(env.precheckExplain(), QStringLiteral("保留说明"));
    QVERIFY(env.precheckCanDeleteData());
    env.dismissUninstall();
    QVERIFY(!env.precheckVisible());

    // 合法预检 → 确认下发（编排器无依赖，步骤安全跳过并同步收尾）。
    QSignalSpy dispatched(&env, &EnvController::actionDispatched);
    pre.runningDomains.clear();
    orchestrator.uninstallPrecheckReady(pre);
    QVERIFY(env.precheckVisible());
    QVERIFY(!env.precheckBlocked());
    const QString problem = env.confirmUninstall(true, true);
    QCOMPARE(problem, QString());
    QVERIFY(!env.precheckVisible());
    QCOMPARE(dispatched.last().at(0).toString(), QStringLiteral("uninstall"));
    const QVariantList args = dispatched.last().at(1).toList();
    QCOMPARE(args.size(), 2);
    QVERIFY(args.at(0).toBool());
    QVERIFY(args.at(1).toBool());
    QVERIFY(env.logText().contains(QStringLiteral("卸载")));
    QVERIFY(!env.noticeText().isEmpty());
    QVERIFY(!env.busy());
}

void TestEnvController::test_rejectionsAndCardActions()
{
    LibvirtService libvirt;
    ShellState shell;
    // 无编排器：卡片动作全部禁用，入口调用给出明确拒绝。
    EnvController env(&libvirt, nullptr, nullptr, nullptr, &shell);
    env.applyLibvirtCards(libvirtGreen());
    env.setLocalOverride(localMixed(env::State::Red, env::Card::Packages,
                                    env::Guidance::InstallPackages));
    env.refresh();
    QSignalSpy rejected(&env, &EnvController::actionRejected);
    QVERIFY(!env.canInstall());
    QVERIFY(!env.canRepair());
    env.install();
    QVERIFY(rejected.last().at(0).toString().contains(QStringLiteral("不可用")));
    env.requestUninstall();
    QVERIFY(rejected.last().at(0).toString().contains(QStringLiteral("不可用")));
    QCOMPARE(env.confirmUninstall(false, false), QStringLiteral("环境管家服务不可用"));

    // 手动项（F1 透传）卡片动作拒绝且不误发安装。
    QVector<env::CardResult> local = localGreen();
    for (env::CardResult &card : local) {
        if (card.card == env::Card::DevKvm) {
            card.state = env::State::Red;
            card.guidance = env::Guidance::PassthroughOrNested;
        }
    }
    env.setLocalOverride(local);
    env.refresh();
    env.runCardAction(2);
    QVERIFY(rejected.last().at(0).toString().contains(QStringLiteral("手动")));
}
QTEST_GUILESS_MAIN(TestEnvController)
#include "test_envcontroller.moc"
