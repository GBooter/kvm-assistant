#include "base/envmanagerlogic.h"

#include <QCoreApplication>

#include <cstdio>

using namespace envmgr;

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

static env::CardResult card(env::Card which, env::State state, env::Guidance guidance)
{
    env::CardResult result;
    result.card = which;
    result.state = state;
    result.guidance = guidance;
    return result;
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    // ---- 标题：九卡全覆盖且互不重复 ----
    const env::Card allCards[] = {
        env::Card::CpuVirt, env::Card::KvmModule, env::Card::DevKvm,
        env::Card::Packages, env::Card::Libvirtd, env::Card::Groups,
        env::Card::DefaultNet, env::Card::DefaultPool, env::Card::Win11Ready,
    };
    QStringList titles;
    for (env::Card c : allCards) {
        const QString title = cardTitle(c);
        check(!title.isEmpty(), "card title not empty");
        check(!titles.contains(title), "card title unique");
        titles << title;
    }
    check(titles.size() == 9, "nine card titles");

    // ---- 状态文案与颜色 ----
    check(stateText(env::State::Green) == QStringLiteral("正常"), "green text");
    check(stateText(env::State::Yellow) == QStringLiteral("注意"), "yellow text");
    check(stateText(env::State::Red) == QStringLiteral("需处理"), "red text");
    check(stateColor(env::State::Green) != stateColor(env::State::Yellow), "green != yellow color");
    check(stateColor(env::State::Yellow) != stateColor(env::State::Red), "yellow != red color");
    check(stateColor(env::State::Red).startsWith(QLatin1Char('#')), "color is hex");

    // ---- v3 块状状态卡片：通过项的一句复述（九项齐全、互不重复、非空）----
    QStringList passDetails;
    for (env::Card c : allCards) {
        const QString detail = passDetail(c);
        check(!detail.isEmpty(), "pass detail not empty");
        check(!passDetails.contains(detail), "pass detail unique");
        passDetails << detail;
    }
    check(passDetails.size() == 9, "nine pass details");

    // ---- F1：/dev/kvm 缺失不得引导加组 ----
    const QString passthrough = guidanceText(env::Guidance::PassthroughOrNested);
    const QString addGroups = guidanceText(env::Guidance::AddGroups);
    check(passthrough.contains(QStringLiteral("/dev/kvm")), "passthrough mentions /dev/kvm");
    check(passthrough.contains(QStringLiteral("透传")), "passthrough mentions passthrough");
    check(passthrough.contains(QStringLiteral("嵌套")), "passthrough mentions nested");
    check(passthrough != addGroups, "passthrough guidance differs from add-groups");

    // ---- 引导文案：绿色无引导，其余需要给出可读说明 ----
    check(guidanceText(env::Guidance::None).isEmpty(), "none guidance empty");
    check(!guidanceText(env::Guidance::BiosEnable).isEmpty(), "bios guidance");
    check(!guidanceText(env::Guidance::StartService).isEmpty(), "service guidance");
    check(!guidanceText(env::Guidance::DefineNet).isEmpty(), "network guidance");
    check(!guidanceText(env::Guidance::DefinePool).isEmpty(), "pool guidance");
    check(!guidanceText(env::Guidance::InstallOvmfSwtpm).isEmpty(), "win11 guidance");

    // ---- 动作文案：可自动修复项才有按钮，F1/BIOS 类只能手动 ----
    check(actionLabel(env::Guidance::InstallPackages) == QStringLiteral("一键安装"), "install label");
    check(actionLabel(env::Guidance::RepairPackages) == QStringLiteral("修复软件包"), "repair label");
    check(actionLabel(env::Guidance::AddGroups) == QStringLiteral("加入用户组"), "groups label");
    check(actionLabel(env::Guidance::DefineNet) == QStringLiteral("自动补齐"), "net label");
    check(actionLabel(env::Guidance::DefinePool) == QStringLiteral("自动补齐"), "pool label");
    check(actionLabel(env::Guidance::PassthroughOrNested).isEmpty(), "passthrough has no button");
    check(actionLabel(env::Guidance::BiosEnable).isEmpty(), "bios has no button");
    check(actionLabel(env::Guidance::None).isEmpty(), "none has no button");

    // ---- buildViews：顺序保持、详情透传、⑦a 动作全禁用 ----
    QVector<env::CardResult> cards;
    cards << card(env::Card::CpuVirt, env::State::Green, env::Guidance::None);
    cards << card(env::Card::Packages, env::State::Red, env::Guidance::InstallPackages);
    cards << card(env::Card::DevKvm, env::State::Red, env::Guidance::PassthroughOrNested);
    cards.last().detail = QStringLiteral("/dev/kvm missing");

    const QVector<CardView> readOnly = buildViews(cards, false);
    check(readOnly.size() == 3, "views count");
    check(readOnly.at(0).card == env::Card::CpuVirt, "order preserved 0");
    check(readOnly.at(1).card == env::Card::Packages, "order preserved 1");
    check(readOnly.at(2).card == env::Card::DevKvm, "order preserved 2");
    check(readOnly.at(2).detail == QStringLiteral("/dev/kvm missing"), "detail passthrough");
    check(readOnly.at(1).actionLabel == QStringLiteral("一键安装"), "action label mapped");
    for (const CardView &view : readOnly)
        check(!view.actionEnabled, "read-only batch disables actions");

    const QVector<CardView> actionable = buildViews(cards, true);
    check(actionable.at(1).actionEnabled, "install actionable when enabled");
    check(!actionable.at(0).actionEnabled, "green card not actionable");
    check(!actionable.at(2).actionEnabled, "passthrough card not actionable even when enabled");

    // ---- 汇总文案 ----
    check(summaryText({}).contains(QStringLiteral("尚未检测")), "empty summary");
    QVector<env::CardResult> allGreen;
    for (int i = 0; i < 9; ++i)
        allGreen << card(env::Card::CpuVirt, env::State::Green, env::Guidance::None);
    check(summaryText(allGreen) == QStringLiteral("九项检测全部正常"), "all green summary");

    QVector<env::CardResult> mixed;
    for (int i = 0; i < 7; ++i)
        mixed << card(env::Card::CpuVirt, env::State::Green, env::Guidance::None);
    mixed << card(env::Card::Groups, env::State::Yellow, env::Guidance::Relogin);
    mixed << card(env::Card::Packages, env::State::Red, env::Guidance::InstallPackages);
    const QString text = summaryText(mixed);
    check(text.contains(QStringLiteral("正常 7")), "summary green count");
    check(text.contains(QStringLiteral("注意 1")), "summary yellow count");
    check(text.contains(QStringLiteral("需处理 1")), "summary red count");

    // ---- 宿主资源与池文案 ----
    env::HostInfo info;
    check(hostText(info).contains(QStringLiteral("未知")), "empty host info");
    info.threads = 16;
    info.memTotalKiB = 30ull * 1024 * 1024;   // 30 GiB
    const QString host = hostText(info);
    check(host.contains(QStringLiteral("16 线程")), "host threads");
    check(host.contains(QStringLiteral("30.0 GiB")), "host memory one decimal");

    env::PoolSpace pool;
    pool.name = QStringLiteral("default");
    pool.availableBytes = 100ull * 1024 * 1024 * 1024;
    check(poolText(pool) == QStringLiteral("default：可用 100.0 GiB"), "pool text");

    std::printf("envmanagerlogic %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
