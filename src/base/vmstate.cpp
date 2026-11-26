#include "vmstate.h"

namespace vmstate {

QString text(PowerState state)
{
    switch (state) {
    case PowerState::Shutoff:    return QStringLiteral("已关机");
    case PowerState::Running:    return QStringLiteral("运行中");
    case PowerState::Paused:     return QStringLiteral("已暂停");
    case PowerState::Pmsuspended:return QStringLiteral("已休眠");
    case PowerState::Crashed:    return QStringLiteral("已崩溃");
    case PowerState::Unknown:
    default:                     return QStringLiteral("未知");
    }
}

int sortRank(PowerState state)
{
    switch (state) {
    case PowerState::Running:    return 0;
    case PowerState::Paused:     return 1;
    case PowerState::Pmsuspended:return 2;
    case PowerState::Crashed:    return 3;
    case PowerState::Shutoff:    return 4;
    case PowerState::Unknown:
    default:                     return 5;
    }
}

bool canStart(PowerState state)
{
    return state == PowerState::Shutoff;
}

bool canShutdown(PowerState state)
{
    return state == PowerState::Running;
}

bool canPause(PowerState state)
{
    return state == PowerState::Running;
}

bool canSave(PowerState state)
{
    return state == PowerState::Running || state == PowerState::Paused;
}

bool canOpenDisplay(PowerState state)
{
    return state == PowerState::Running || state == PowerState::Paused;
}

QVector<int> batchTargets(const QVector<PowerState> &states, BatchAction action)
{
    QVector<int> targets;
    for (int i = 0; i < states.size(); ++i) {
        const PowerState state = states.at(i);
        bool hit = false;
        switch (action) {
        case BatchAction::Start:
            hit = canStart(state);
            break;
        case BatchAction::Shutdown:
            hit = canShutdown(state);
            break;
        case BatchAction::ForceOff:
            hit = state != PowerState::Shutoff && state != PowerState::Unknown;
            break;
        }
        if (hit)
            targets << i;
    }
    return targets;
}

QString memoryText(int memoryMiB)
{
    if (memoryMiB > 0 && memoryMiB % 1024 == 0)
        return QStringLiteral("%1 GiB").arg(memoryMiB / 1024);
    return QStringLiteral("%1 MiB").arg(memoryMiB);
}

QString vcpuText(int vcpu)
{
    return QStringLiteral("%1 vCPU").arg(vcpu);
}

} // namespace vmstate
