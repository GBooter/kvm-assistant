#ifndef KVM_CONSOLE_POWERCONTROL_H
#define KVM_CONSOLE_POWERCONTROL_H

// 1.5.0 阶段3 / 2.0.0 P1：电源控制的纯逻辑层。
// 不依赖 spice / libvirt / QWidget，可无条件编译并单测。
// 前六项沿用 1.5.0：开机、关机、重启、暂停、强制关机、强制重启（顺序与 index 不变，保持既有单测）。
// 2.0.0 Q1 扩展：末尾追加「保存/恢复/放弃状态」三项，共九项（VMware 风格电源下拉）。
// 暂停态下「暂停」语义切换为「继续」（幂等占用同一菜单位）。

#include "base/vmstate.h"

#include <QString>
#include <QVector>

namespace console {

enum class PowerAction {
    Start,
    Shutdown,
    Reboot,
    Pause,
    ForceOff,
    ForceReboot,
    // 2.0.0 Q1 新增（追加在后，保持前六项 index 不变）
    SaveState,
    RestoreState,
    AbortState,
};

// 实际下发给 LibvirtService 的命令。Pause 在暂停态解析为 Resume。
enum class PowerCommand {
    None,
    Start,
    Shutdown,
    Reboot,
    Pause,
    Resume,
    ForceOff,
    ForceReboot,
    SaveState,
    RestoreState,
    AbortState,
};

struct PowerActionSpec {
    PowerAction action;
    QString id;              // 效果图 data-power 值，稳定标识
    QString label;           // 默认文案；Paused 态的 Pause 由 actionLabel 覆盖
    bool danger;             // 危险项：红色样式 + 二次确认
    bool separatorBefore;    // 强制项前加分节线
};

// 固定顺序的六项定义（与效果图从上到下一致）。
QVector<PowerActionSpec> powerActions();

QString actionId(PowerAction action);
QString actionLabel(PowerAction action, vmstate::PowerState state);

// 状态门控。禁用而非隐藏，用户仍能看到完整能力集合。
// 重载带 hasSavedState：libvirt 中「已保存状态」的域在 domstate 上表现为 Shutoff，
// 需借助「是否存在保存镜像」标志区分——恢复/放弃状态仅在 hasSavedState=true 时可用。
bool isActionEnabled(PowerAction action, vmstate::PowerState state);
bool isActionEnabled(PowerAction action, vmstate::PowerState state, bool hasSavedState);

// 危险项需二次确认：强制关机、强制重启、放弃保存状态（不可恢复）。
// 普通重启、保存/恢复状态不标危险。
bool isDangerous(PowerAction action);

// Pause + Paused → Resume；不可用状态 → None。
PowerCommand toCommand(PowerAction action, vmstate::PowerState state);

QString confirmationTitle(PowerAction action);
QString confirmationText(PowerAction action, const QString &domain);

} // namespace console

#endif // KVM_CONSOLE_POWERCONTROL_H
