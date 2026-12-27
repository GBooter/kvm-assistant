#include "powercontrol.h"

namespace console {

namespace {

struct ActionDef {
    PowerAction action;
    const char *id;
    const char *label;
    bool danger;
    bool separatorBefore;
};

// 前六项与 1.5.0 完全一致（顺序/index 不变，保持既有单测）；
// 后三项为 2.0.0 Q1 扩展：保存/恢复/放弃状态。
constexpr ActionDef kActions[] = {
    {PowerAction::Start,        "start",        "开机",         false, false},
    {PowerAction::Shutdown,     "shutdown",     "关机",         false, false},
    {PowerAction::Reboot,       "reboot",       "重启",         false, false},
    {PowerAction::Pause,        "pause",        "暂停",         false, false},
    {PowerAction::ForceOff,     "forceoff",     "强制关机",     true,  true },
    {PowerAction::ForceReboot,  "forcereboot",  "强制重启",     true,  false},
    // Q1 新增（追加在后）：保存状态、恢复状态、放弃状态。
    {PowerAction::SaveState,    "savestate",    "保存状态",     false, false},
    {PowerAction::RestoreState, "restorestate", "恢复状态",     false, false},
    {PowerAction::AbortState,   "abortstate",   "放弃状态",     true,  true },
};

bool isActiveState(vmstate::PowerState state)
{
    return state == vmstate::PowerState::Running
        || state == vmstate::PowerState::Paused
        || state == vmstate::PowerState::Pmsuspended
        || state == vmstate::PowerState::Crashed;
}

} // namespace

QVector<PowerActionSpec> powerActions()
{
    QVector<PowerActionSpec> specs;
    specs.reserve(static_cast<int>(sizeof(kActions) / sizeof(kActions[0])));
    for (const auto &a : kActions) {
        specs.append(PowerActionSpec{
            a.action,
            QString::fromUtf8(a.id),
            QString::fromUtf8(a.label),
            a.danger,
            a.separatorBefore,
        });
    }
    return specs;
}

QString actionId(PowerAction action)
{
    for (const auto &a : kActions) {
        if (a.action == action)
            return QString::fromUtf8(a.id);
    }
    return QString();
}

QString actionLabel(PowerAction action, vmstate::PowerState state)
{
    if (action == PowerAction::Pause && state == vmstate::PowerState::Paused)
        return QStringLiteral("继续");
    for (const auto &a : kActions) {
        if (a.action == action)
            return QString::fromUtf8(a.label);
    }
    return QString();
}

bool isActionEnabled(PowerAction action, vmstate::PowerState state, bool hasSavedState)
{
    switch (action) {
    case PowerAction::Start:
        return vmstate::canStart(state); // 仅关机态（含已保存态，domstate 表现为 Shutoff）
    case PowerAction::Shutdown:
        return state == vmstate::PowerState::Running; // 与 vmstate::canShutdown 一致
    case PowerAction::Reboot:
        return state == vmstate::PowerState::Running; // 正常重启需客户机响应
    case PowerAction::Pause:
        // 运行中→暂停；已暂停→继续。其余状态该菜单位不可用。
        return state == vmstate::PowerState::Running
            || state == vmstate::PowerState::Paused;
    case PowerAction::ForceOff:
    case PowerAction::ForceReboot:
        // 非关机/未知态均可用：崩溃或卡死时是最后的手段。
        return isActiveState(state);
    case PowerAction::SaveState:
        // 保存状态：仅运行中可保存（保存后停止，domstate 转为 Shutoff + saved snapshot）。
        return state == vmstate::PowerState::Running;
    case PowerAction::RestoreState:
        // 恢复状态：关机动且有保存快照（libvirt 中 saved 域 domstate = Shutoff）。
        return vmstate::canStart(state) && hasSavedState;
    case PowerAction::AbortState:
        // 放弃状态：关机动且有保存快照，不可恢复，需二次确认。
        return vmstate::canStart(state) && hasSavedState;
    }
    return false;
}

bool isActionEnabled(PowerAction action, vmstate::PowerState state)
{
    // 兼容 1.5.0 既有调用：不感知保存快照，恢复/放弃状态默认不可用。
    return isActionEnabled(action, state, false);
}

bool isDangerous(PowerAction action)
{
    return action == PowerAction::ForceOff || action == PowerAction::ForceReboot
        || action == PowerAction::AbortState;
}

PowerCommand toCommand(PowerAction action, vmstate::PowerState state)
{
    if (!isActionEnabled(action, state))
        return PowerCommand::None;
    switch (action) {
    case PowerAction::Start:       return PowerCommand::Start;
    case PowerAction::Shutdown:    return PowerCommand::Shutdown;
    case PowerAction::Reboot:      return PowerCommand::Reboot;
    case PowerAction::Pause:
        return state == vmstate::PowerState::Paused ? PowerCommand::Resume
                                                    : PowerCommand::Pause;
    case PowerAction::ForceOff:    return PowerCommand::ForceOff;
    case PowerAction::ForceReboot: return PowerCommand::ForceReboot;
    case PowerAction::SaveState:   return PowerCommand::SaveState;
    case PowerAction::RestoreState:return PowerCommand::RestoreState;
    case PowerAction::AbortState:  return PowerCommand::AbortState;
    }
    return PowerCommand::None;
}

QString confirmationTitle(PowerAction action)
{
    switch (action) {
    case PowerAction::ForceOff:    return QStringLiteral("强制关机");
    case PowerAction::ForceReboot: return QStringLiteral("强制重启");
    case PowerAction::AbortState:  return QStringLiteral("放弃保存状态");
    default:                       return QString();
    }
}

QString confirmationText(PowerAction action, const QString &domain)
{
    switch (action) {
    case PowerAction::ForceOff:
        return QStringLiteral("强制关机相当于直接断电，「%1」中未保存的数据可能丢失。确定继续？")
            .arg(domain);
    case PowerAction::ForceReboot:
        return QStringLiteral("强制重启相当于先断电再开机，「%1」中未保存的数据可能丢失。"
                              "仅在系统卡死、正常重启无响应时使用。确定继续？")
            .arg(domain);
    case PowerAction::AbortState:
        return QStringLiteral("放弃「%1」已保存的状态后该状态不可恢复，虚拟机将回到已关机状态。确定继续？")
            .arg(domain);
    default:
        return QString();
    }
}

} // namespace console
