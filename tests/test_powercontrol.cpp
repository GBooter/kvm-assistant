// 阶段 3 / 2.0.0 P1：电源控制纯逻辑单测（不依赖 spice / libvirt / QWidget）。
// 覆盖：九项菜单定义（前六项 1.5.0 + 后三项 Q1）、状态门控、暂停态语义切换、
//       保存状态门控（hasSavedState）、危险项判定、命令映射与确认文案。
#include "console/powercontrol.h"

#include <QCoreApplication>
#include <QString>
#include <QStringList>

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

using console::PowerAction;
using console::PowerCommand;
using vmstate::PowerState;

bool enabled(PowerAction action, PowerState state)
{
    return console::isActionEnabled(action, state);
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    // ---- 九项菜单定义与效果图逐项对应（前六项 index 不变，后三项 Q1 追加）----
    const auto specs = console::powerActions();
    check(specs.size() == 9, "power menu has exactly 9 items");
    const QStringList expectedIds{
        QStringLiteral("start"), QStringLiteral("shutdown"), QStringLiteral("reboot"),
        QStringLiteral("pause"), QStringLiteral("forceoff"), QStringLiteral("forcereboot"),
        QStringLiteral("savestate"), QStringLiteral("restorestate"), QStringLiteral("abortstate"),
    };
    const QStringList expectedLabels{
        QStringLiteral("开机"), QStringLiteral("关机"), QStringLiteral("重启"),
        QStringLiteral("暂停"), QStringLiteral("强制关机"), QStringLiteral("强制重启"),
        QStringLiteral("保存状态"), QStringLiteral("恢复状态"), QStringLiteral("放弃状态"),
    };
    for (int i = 0; i < specs.size() && i < expectedIds.size(); ++i) {
        check(specs.at(i).id == expectedIds.at(i), "power item id/order");
        check(specs.at(i).label == expectedLabels.at(i), "power item label");
    }
    check(specs.at(4).separatorBefore, "separator before force group");
    check(!specs.at(3).separatorBefore, "no separator before pause");
    check(!specs.at(0).danger && !specs.at(1).danger && !specs.at(2).danger
          && !specs.at(3).danger, "normal items are not dangerous");
    check(specs.at(4).danger && specs.at(5).danger, "force items are dangerous");
    check(!specs.at(6).danger && !specs.at(7).danger && specs.at(8).danger,
          "save/restore normal, abort dangerous");
    check(specs.at(8).separatorBefore, "separator before abort state");
    check(console::actionId(PowerAction::ForceReboot) == QStringLiteral("forcereboot"),
          "actionId roundtrip");

    // ---- 门控矩阵：Shutoff 只有开机 ----
    check(enabled(PowerAction::Start, PowerState::Shutoff), "shutoff: start enabled");
    check(!enabled(PowerAction::Shutdown, PowerState::Shutoff), "shutoff: shutdown disabled");
    check(!enabled(PowerAction::Reboot, PowerState::Shutoff), "shutoff: reboot disabled");
    check(!enabled(PowerAction::Pause, PowerState::Shutoff), "shutoff: pause disabled");
    check(!enabled(PowerAction::ForceOff, PowerState::Shutoff), "shutoff: forceoff disabled");
    check(!enabled(PowerAction::ForceReboot, PowerState::Shutoff), "shutoff: forcereboot disabled");

    // ---- 门控矩阵：Running 全项可用（开机除外） ----
    check(!enabled(PowerAction::Start, PowerState::Running), "running: start disabled");
    check(enabled(PowerAction::Shutdown, PowerState::Running), "running: shutdown enabled");
    check(enabled(PowerAction::Reboot, PowerState::Running), "running: reboot enabled");
    check(enabled(PowerAction::Pause, PowerState::Running), "running: pause enabled");
    check(enabled(PowerAction::ForceOff, PowerState::Running), "running: forceoff enabled");
    check(enabled(PowerAction::ForceReboot, PowerState::Running), "running: forcereboot enabled");
    check(console::actionLabel(PowerAction::Pause, PowerState::Running) == QStringLiteral("暂停"),
          "running: pause label");

    // ---- 门控矩阵：Paused 第 4 项变为继续 ----
    check(!enabled(PowerAction::Shutdown, PowerState::Paused), "paused: shutdown disabled");
    check(!enabled(PowerAction::Reboot, PowerState::Paused), "paused: reboot disabled");
    check(enabled(PowerAction::Pause, PowerState::Paused), "paused: resume slot enabled");
    check(console::actionLabel(PowerAction::Pause, PowerState::Paused) == QStringLiteral("继续"),
          "paused: label switches to resume");
    check(console::toCommand(PowerAction::Pause, PowerState::Paused) == PowerCommand::Resume,
          "paused: pause maps to Resume");
    check(enabled(PowerAction::ForceOff, PowerState::Paused), "paused: forceoff enabled");
    check(enabled(PowerAction::ForceReboot, PowerState::Paused), "paused: forcereboot enabled");

    // ---- 门控矩阵：休眠/崩溃只保留强制项 ----
    for (PowerState state : {PowerState::Pmsuspended, PowerState::Crashed}) {
        check(!enabled(PowerAction::Start, state), "sleep/crash: start disabled");
        check(!enabled(PowerAction::Shutdown, state), "sleep/crash: shutdown disabled");
        check(!enabled(PowerAction::Reboot, state), "sleep/crash: reboot disabled");
        check(!enabled(PowerAction::Pause, state), "sleep/crash: pause disabled");
        check(enabled(PowerAction::ForceOff, state), "sleep/crash: forceoff enabled");
        check(enabled(PowerAction::ForceReboot, state), "sleep/crash: forcereboot enabled");
    }

    // ---- 门控矩阵：Unknown 全禁用（安全兜底） ----
    for (PowerAction action : {PowerAction::Start, PowerAction::Shutdown, PowerAction::Reboot,
                               PowerAction::Pause, PowerAction::ForceOff, PowerAction::ForceReboot,
                               PowerAction::SaveState, PowerAction::RestoreState,
                               PowerAction::AbortState}) {
        check(!enabled(action, PowerState::Unknown), "unknown: every action disabled");
        check(console::toCommand(action, PowerState::Unknown) == PowerCommand::None,
              "unknown: every command None");
    }

    // ---- Q1 新增三项门控：保存/恢复/放弃状态 ----
    // 保存状态：仅运行中可用。
    check(enabled(PowerAction::SaveState, PowerState::Running), "running: savestate enabled");
    check(!enabled(PowerAction::SaveState, PowerState::Shutoff), "shutoff: savestate disabled");
    check(!enabled(PowerAction::SaveState, PowerState::Paused), "paused: savestate disabled");
    // 恢复/放弃：关机动且有保存快照才可用（2 参数兼容版默认无快照→不可用）。
    check(!enabled(PowerAction::RestoreState, PowerState::Shutoff),
          "shutoff without snapshot: restore disabled (compat overload)");
    check(!enabled(PowerAction::AbortState, PowerState::Shutoff),
          "shutoff without snapshot: abort disabled (compat overload)");
    check(console::isActionEnabled(PowerAction::RestoreState, PowerState::Shutoff, true),
          "shutoff with snapshot: restore enabled");
    check(console::isActionEnabled(PowerAction::AbortState, PowerState::Shutoff, true),
          "shutoff with snapshot: abort enabled");
    check(!console::isActionEnabled(PowerAction::RestoreState, PowerState::Running, true),
          "running even with snapshot: restore disabled");
    check(!console::isActionEnabled(PowerAction::AbortState, PowerState::Paused, true),
          "paused even with snapshot: abort disabled");

    // ---- 危险项判定与确认文案 ----
    check(console::isDangerous(PowerAction::ForceOff), "forceoff dangerous");
    check(console::isDangerous(PowerAction::ForceReboot), "forcereboot dangerous");
    check(console::isDangerous(PowerAction::AbortState), "abortstate dangerous");
    check(!console::isDangerous(PowerAction::Reboot), "normal reboot not dangerous");
    check(!console::isDangerous(PowerAction::SaveState), "savestate not dangerous");
    check(!console::isDangerous(PowerAction::RestoreState), "restorestate not dangerous");
    check(console::confirmationTitle(PowerAction::ForceOff) == QStringLiteral("强制关机"),
          "forceoff confirm title");
    check(console::confirmationText(PowerAction::ForceOff, QStringLiteral("vm1"))
              .contains(QStringLiteral("vm1")), "forceoff confirm text has domain");
    check(console::confirmationText(PowerAction::ForceReboot, QStringLiteral("vm2"))
              .contains(QStringLiteral("vm2")), "forcereboot confirm text has domain");
    check(console::confirmationTitle(PowerAction::AbortState) == QStringLiteral("放弃保存状态"),
          "abortstate confirm title");
    check(console::confirmationText(PowerAction::AbortState, QStringLiteral("vm3"))
              .contains(QStringLiteral("vm3")), "abortstate confirm text has domain");
    check(console::confirmationTitle(PowerAction::Start).isEmpty(),
          "non-danger has no confirm title");

    // ---- 命令映射 ----
    check(console::toCommand(PowerAction::Start, PowerState::Shutoff) == PowerCommand::Start,
          "start maps to Start");
    check(console::toCommand(PowerAction::Shutdown, PowerState::Running) == PowerCommand::Shutdown,
          "shutdown maps to Shutdown");
    check(console::toCommand(PowerAction::Reboot, PowerState::Running) == PowerCommand::Reboot,
          "reboot maps to Reboot");
    check(console::toCommand(PowerAction::Pause, PowerState::Running) == PowerCommand::Pause,
          "pause maps to Pause");
    check(console::toCommand(PowerAction::ForceOff, PowerState::Crashed) == PowerCommand::ForceOff,
          "forceoff maps to ForceOff");
    check(console::toCommand(PowerAction::ForceReboot, PowerState::Running) == PowerCommand::ForceReboot,
          "forcereboot maps to ForceReboot");
    check(console::toCommand(PowerAction::SaveState, PowerState::Running) == PowerCommand::SaveState,
          "savestate maps to SaveState");
    // 恢复/放弃需 hasSavedState，toCommand 用兼容版（无快照）→ None。
    check(console::toCommand(PowerAction::RestoreState, PowerState::Shutoff) == PowerCommand::None,
          "restore without snapshot maps to None");
    check(console::toCommand(PowerAction::AbortState, PowerState::Shutoff) == PowerCommand::None,
          "abort without snapshot maps to None");
    check(console::toCommand(PowerAction::Shutdown, PowerState::Shutoff) == PowerCommand::None,
          "gated action maps to None");

    std::printf("powercontrol pure-logic: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
