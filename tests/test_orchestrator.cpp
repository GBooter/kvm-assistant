#include "base/setupstate.h"
#include "base/repairplan.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonObject>
#include <QTemporaryDir>

#include <cstdio>

// 断言式单测：M1-④ 状态机/状态文件 + M1-⑤ 修复计划 + M1-⑥ 消费者检测（F2）。
// 不执行装包/改组/停服务，不碰 libvirt 与系统资产。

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

static void testStageNames()
{
    bool ok = false;
    check(setup::stageName(setup::Stage::S0_NotInstalled) == QStringLiteral("S0"), "stage S0 name");
    check(setup::stageName(setup::Stage::S6_Done) == QStringLiteral("S6"), "stage S6 name");
    check(setup::stageFromName(QStringLiteral("S2r"), ok) == setup::Stage::S2r_PendingReboot && ok,
          "stage S2r parse");
    setup::stageFromName(QStringLiteral("S99"), ok);
    check(!ok, "unknown stage rejected");
}

static void testDecisions()
{
    using namespace setup;
    check(needsReboot(true, false) && needsReboot(false, true) && needsReboot(true, true), "reboot either signal or marker");
    check(!needsReboot(false, false), "no reboot");
    check(groupsEffective(true, true), "groups effective");
    check(!groupsEffective(true, false) && !groupsEffective(false, true), "groups not effective");

    // decideNext(当前, packagesDone, rebootNeeded, groupsAdded, groupsOk, libvirtOk)
    check(decideNext(Stage::S0_NotInstalled, false, false, false, false, false).next == Stage::S1_Installing, "S0->S1");
    check(decideNext(Stage::S1_Installing, false, false, false, false, false).next == Stage::S1_Installing, "S1 stay if not done");
    check(decideNext(Stage::S1_Installing, true, true, false, false, false).next == Stage::S2r_PendingReboot, "S1->S2r on reboot");
    check(decideNext(Stage::S1_Installing, true, false, false, false, false).next == Stage::S3_AddingGroups, "S1->S3 no reboot");
    check(decideNext(Stage::S3_AddingGroups, false, false, false, false, false).next == Stage::S3_AddingGroups, "S3 stay if add-groups failed (not misled to relogin)");
    check(decideNext(Stage::S3_AddingGroups, false, false, true, false, false).next == Stage::S4_PendingRelogin, "S3->S4 added but not effective");
    check(decideNext(Stage::S3_AddingGroups, false, false, true, true, false).next == Stage::S5_ConfiguringLibvirt, "S3->S5 effective");
    check(decideNext(Stage::S4_PendingRelogin, false, false, true, false, false).next == Stage::S4_PendingRelogin, "S4 stay if still not effective");
    check(decideNext(Stage::S4_PendingRelogin, false, false, true, true, false).next == Stage::S5_ConfiguringLibvirt, "S4->S5 after relogin");
    check(decideNext(Stage::S5_ConfiguringLibvirt, false, false, true, true, false).next == Stage::S5_ConfiguringLibvirt, "S5 stay if not ready");
    check(decideNext(Stage::S5_ConfiguringLibvirt, false, false, true, true, true).next == Stage::S6_Done, "S5->S6 done");
}

static void testStateFile()
{
    setup::SetupState s;
    s.stage = setup::Stage::S3_AddingGroups;
    s.packagesDone = true;
    s.groupsAdded = true;
    s.lastError = QStringLiteral("none");
    s.updatedAt = QStringLiteral("2026-11-22T13:00:00");
    s.appVersion = QStringLiteral("0.2.0");
    const QJsonObject o = setup::toJson(s);
    check(o.value(QStringLiteral("schemaVersion")).toInt() == setup::SCHEMA_VERSION, "state schema version");
    check(o.value(QStringLiteral("stage")).toString() == QStringLiteral("S3"), "state stage serialized");

    bool ok = false;
    const setup::SetupState r = setup::fromJson(o, ok);
    check(ok, "state round-trip ok");
    check(r.stage == setup::Stage::S3_AddingGroups && r.packagesDone && r.groupsAdded, "state fields round-trip");
    check(setup::isIncomplete(r), "S3 incomplete");
    check(!setup::isIncomplete(setup::SetupState{}), "S0 is not incomplete");

    setup::SetupState done;
    done.stage = setup::Stage::S6_Done;
    check(!setup::isIncomplete(done), "S6 complete");

    QJsonObject bad = o;
    bad.insert(QStringLiteral("schemaVersion"), setup::SCHEMA_VERSION + 1);
    setup::fromJson(bad, ok);
    check(!ok, "schema mismatch rejected (discard & rebuild)");

    QJsonObject badStage = o;
    badStage.insert(QStringLiteral("stage"), QStringLiteral("S99"));
    setup::fromJson(badStage, ok);
    check(!ok, "bad stage rejected");

    QJsonObject badType = o;
    badType.insert(QStringLiteral("packagesDone"), QStringLiteral("true"));  // 字符串冒充 bool
    setup::fromJson(badType, ok);
    check(!ok, "wrong boolean type rejected (discard & rebuild)");

    check(setup::stateFileName() == QStringLiteral("setup-state.json"), "state file name");
}

static void testStateFileIO()
{
    QTemporaryDir dir;
    check(dir.isValid(), "temp dir for state file");

    // 首次加载：文件不存在 → ok=false，状态为默认 S0。
    bool ok = true;
    const setup::SetupState fresh = setup::loadState(dir.path(), ok);
    check(!ok && fresh.stage == setup::Stage::S0_NotInstalled, "load missing -> default S0, ok=false");

    // 保存 → 加载往返（真实磁盘，QSaveFile 原子写）。
    setup::SetupState s;
    s.stage = setup::Stage::S4_PendingRelogin;
    s.packagesDone = true;
    s.groupsAdded = true;
    s.pendingRelogin = true;
    s.appVersion = QStringLiteral("0.2.0");
    check(setup::saveState(dir.path(), s), "save state ok");
    const setup::SetupState loaded = setup::loadState(dir.path(), ok);
    check(ok, "load saved state ok");
    check(loaded.stage == setup::Stage::S4_PendingRelogin && loaded.packagesDone
          && loaded.groupsAdded && loaded.pendingRelogin, "state round-trip on disk");
    check(setup::isIncomplete(loaded), "S4 incomplete");

    // 损坏文件（截断 JSON）→ 丢弃重建，不崩溃。
    const QString path = dir.path() + QLatin1Char('/') + setup::stateFileName();
    QFile f(path);
    check(f.open(QIODevice::WriteOnly), "open state file to corrupt");
    f.write("{ \"schemaVersion\" : 1, \"stage\"");   // 截断
    f.close();
    const setup::SetupState broken = setup::loadState(dir.path(), ok);
    check(!ok && broken.stage == setup::Stage::S0_NotInstalled, "truncated JSON -> discard & rebuild");
}

static void testRepairPlan()
{
    using namespace repair;
    env::CardResult c;
    c.card = env::Card::Packages;
    c.guidance = env::Guidance::InstallPackages;
    c.state = env::State::Red;
    check(planForCard(c).action == Action::InstallPackages && planForCard(c).automatable, "missing packages -> install");

    c.card = env::Card::Packages;
    c.guidance = env::Guidance::RepairPackages;
    check(planForCard(c).action == Action::RepairPackages, "half-configured -> repair system");

    c.card = env::Card::DevKvm;
    c.guidance = env::Guidance::PassthroughOrNested;
    const RepairStep f1 = planForCard(c);
    check(f1.action == Action::PassthroughGuidance && !f1.automatable, "F1 node missing -> passthrough guidance, NOT add-groups");

    c.card = env::Card::Groups;
    c.guidance = env::Guidance::AddGroups;
    check(planForCard(c).action == Action::AddGroups, "groups missing -> add-groups");

    c.guidance = env::Guidance::Relogin;
    check(planForCard(c).action == Action::Relogin && !planForCard(c).automatable, "relogin is guidance only");

    c.card = env::Card::DefaultNet;
    c.guidance = env::Guidance::DefineNet;
    check(planForCard(c).action == Action::DefineNetwork, "net -> define network");

    // buildPlan 跳过绿卡，顺序稳定
    QVector<env::CardResult> cards;
    env::CardResult green; green.state = env::State::Green; green.card = env::Card::CpuVirt;
    env::CardResult red1; red1.state = env::State::Red; red1.card = env::Card::Packages; red1.guidance = env::Guidance::InstallPackages;
    env::CardResult red2; red2.state = env::State::Red; red2.card = env::Card::DefaultNet; red2.guidance = env::Guidance::DefineNet;
    cards << green << red1 << red2;
    const QVector<RepairStep> plan = buildPlan(cards);
    check(plan.size() == 2, "buildPlan skips green");
    check(plan.at(0).card == env::Card::Packages && plan.at(1).card == env::Card::DefaultNet, "buildPlan stable order");

    check(repairSystemText(true).contains(QStringLiteral("修复")), "verified -> repair completed text");
    check(!repairSystemText(true).contains(QStringLiteral("未获验证")), "verified -> no downgrade warning");
    check(repairSystemText(false).contains(QStringLiteral("dpkg --configure -a")), "unverified -> manual dpkg guidance (F4)");

    // orderPlan：自动项去重 + 依赖排序（装包→包修复→服务→加组→网络→池），手动项置后。
    env::CardResult pkgs; pkgs.state = env::State::Red; pkgs.card = env::Card::Packages; pkgs.guidance = env::Guidance::InstallPackages;
    env::CardResult win; win.state = env::State::Red; win.card = env::Card::Win11Ready; win.guidance = env::Guidance::InstallOvmfSwtpm;
    env::CardResult half; half.state = env::State::Red; half.card = env::Card::Packages; half.guidance = env::Guidance::RepairPackages;
    env::CardResult svc; svc.state = env::State::Red; svc.card = env::Card::Libvirtd; svc.guidance = env::Guidance::StartService;
    env::CardResult grp; grp.state = env::State::Red; grp.card = env::Card::Groups; grp.guidance = env::Guidance::AddGroups;
    env::CardResult net; net.state = env::State::Yellow; net.card = env::Card::DefaultNet; net.guidance = env::Guidance::DefineNet;
    env::CardResult pool; pool.state = env::State::Yellow; pool.card = env::Card::DefaultPool; pool.guidance = env::Guidance::DefinePool;
    env::CardResult cpu; cpu.state = env::State::Red; cpu.card = env::Card::CpuVirt; cpu.guidance = env::Guidance::BiosEnable;
    QVector<env::CardResult> messy;
    messy << net << cpu << win << pool << grp << svc << half << pkgs;
    const QVector<RepairStep> ordered = orderPlan(buildPlan(messy));
    const auto indexOf = [&ordered](Action action) {
        for (int i = 0; i < ordered.size(); ++i) {
            if (ordered.at(i).action == action)
                return i;
        }
        return -1;
    };
    int installCount = 0;
    for (const RepairStep &step : ordered) {
        if (step.action == Action::InstallPackages)
            ++installCount;
    }
    check(installCount == 1, "orderPlan dedupes install-packages");
    check(indexOf(Action::InstallPackages) == 0, "install packages first");
    check(indexOf(Action::RepairPackages) == 1, "repair packages second");
    check(indexOf(Action::StartService) < indexOf(Action::AddGroups), "service before groups");
    check(indexOf(Action::AddGroups) < indexOf(Action::DefineNetwork), "groups before network");
    check(indexOf(Action::DefineNetwork) < indexOf(Action::DefinePool), "network before pool");
    check(ordered.last().action == Action::BiosGuidance, "manual guidance last");

    const Action allActions[] = {Action::InstallPackages, Action::RepairPackages, Action::AddGroups,
                                 Action::Relogin, Action::StartService, Action::DefineNetwork,
                                 Action::DefinePool, Action::BiosGuidance, Action::PassthroughGuidance,
                                 Action::ManualOnly};
    for (Action action : allActions)
        check(!actionTitle(action).isEmpty(), "actionTitle non-empty");
}

static void testUnloadConsumers()
{
    using namespace repair;
    ConsumerCheck none;
    const UnloadDecision d0 = decideUnload(none);
    check(d0.disableService && d0.removeGroups, "no consumer -> disable service + remove groups");
    check(d0.removePackages, "no consumer -> remove packages");

    ConsumerCheck vm;
    vm.virtManagerInstalled = true;
    const UnloadDecision d1 = decideUnload(vm);
    check(!d1.disableService && !d1.removeGroups, "virt-manager installed -> keep service + groups (F2)");
    check(!d1.removePackages, "virt-manager installed -> keep packages (F2)");
    check(d1.explain.contains(QStringLiteral("virt-manager")), "F2 explain mentions virt-manager");

    ConsumerCheck conn;
    conn.activeNonSelfConnections = 1;
    const UnloadDecision d2 = decideUnload(conn);
    check(!d2.disableService && !d2.removeGroups, "active connection -> keep service + groups (F2)");
}

static void testUninstallSteps()
{
    using namespace repair;
    UnloadDecision full;
    full.removePackages = true;
    full.disableService = true;
    full.removeGroups = true;
    UninstallOptions keep;
    const QVector<UninstallAction> plain = uninstallSteps(full, keep);
    check(plain.first() == UninstallAction::StopService, "stop service first (no data delete)");
    check(plain.last() == UninstallAction::RemovePackages, "remove packages last");
    check(plain.contains(UninstallAction::DisableService), "disable service included");
    check(plain.contains(UninstallAction::RemoveGroupLibvirt)
              && plain.contains(UninstallAction::RemoveGroupKvm), "both groups removed");
    check(!plain.contains(UninstallAction::DeleteVolumes), "keep data -> no volume delete");
    check(!plain.contains(UninstallAction::PurgeConfig), "purge off by default");

    UninstallOptions wipe;
    wipe.deleteData = true;
    wipe.purgeConfig = true;
    const QVector<UninstallAction> withData = uninstallSteps(full, wipe);
    check(withData.first() == UninstallAction::DeleteVolumes, "delete volumes first");
    check(withData.last() == UninstallAction::PurgeConfig, "purge config last");

    UnloadDecision keepAll;   // 有消费者：不删包/不停服务/不移组
    UninstallOptions opts;
    opts.deleteData = true;
    opts.purgeConfig = true;
    check(uninstallSteps(keepAll, opts).isEmpty(), "consumer present -> no destructive steps");

    for (UninstallAction action : {UninstallAction::DeleteVolumes, UninstallAction::StopService,
                                   UninstallAction::DisableService, UninstallAction::RemoveGroupLibvirt,
                                   UninstallAction::RemoveGroupKvm, UninstallAction::RemovePackages,
                                   UninstallAction::PurgeConfig})
        check(!uninstallActionTitle(action).isEmpty(), "uninstall actionTitle non-empty");
}

static void testStagePresentation()
{
    using namespace setup;
    check(stageTitle(Stage::S1_Installing).contains(QStringLiteral("安装")), "S1 title mentions install");
    check(stageTitle(Stage::S2r_PendingReboot).contains(QStringLiteral("重启")), "S2r title mentions reboot");
    check(stageTitle(Stage::S4_PendingRelogin).contains(QStringLiteral("登录")), "S4 title mentions relogin");
    check(stageTitle(Stage::S6_Done).contains(QStringLiteral("就绪")), "S6 title ready");

    check(stageActive(Stage::S1_Installing), "S1 active");
    check(stageActive(Stage::S3_AddingGroups), "S3 active");
    check(stageActive(Stage::S5_ConfiguringLibvirt), "S5 active");
    check(!stageActive(Stage::S2r_PendingReboot), "S2r not active");
    check(!stageActive(Stage::S4_PendingRelogin), "S4 not active");
    check(!stageActive(Stage::S6_Done), "S6 not active");

    check(stageWaitsReboot(Stage::S2r_PendingReboot), "S2r waits reboot");
    check(!stageWaitsReboot(Stage::S1_Installing), "S1 not wait reboot");
    check(stageWaitsRelogin(Stage::S4_PendingRelogin), "S4 waits relogin");
    check(!stageWaitsRelogin(Stage::S3_AddingGroups), "S3 not wait relogin");

    const QString prompt = installPromptText({QStringLiteral("qemu-system-x86"),
                                              QStringLiteral("libvirt-daemon-system")});
    check(prompt.contains(QStringLiteral("qemu-system-x86")), "prompt lists packages");
    check(prompt.contains(QStringLiteral("libvirt-daemon-system")), "prompt lists all packages");
    check(prompt.contains(QStringLiteral("2 次授权")), "prompt states two authorizations");
    check(prompt.contains(QStringLiteral("重启")), "prompt mentions reboot");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testStageNames();
    testDecisions();
    testStateFile();
    testStateFileIO();
    testRepairPlan();
    testUnloadConsumers();
    testUninstallSteps();
    testStagePresentation();
    std::printf("%s: orchestrator %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
