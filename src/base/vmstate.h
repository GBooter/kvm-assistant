#ifndef VMSTATE_H
#define VMSTATE_H

// M2-②/③ 列表与生命周期展示语义（方案 §2.2）。
// 纯映射：libvirt 状态 → 中文/排序/可用动作/批量动作目标；不含 UI 与 libvirt 调用。

#include <QString>
#include <QVector>

namespace vmstate {

enum class PowerState {
    Shutoff,
    Running,
    Paused,
    Pmsuspended,
    Crashed,
    Unknown,
};

QString text(PowerState state);
// 列表排序：运行中优先，其次暂停/休眠，关机靠后，未知最后。
int sortRank(PowerState state);

bool canStart(PowerState state);
bool canShutdown(PowerState state);
bool canPause(PowerState state);
bool canSave(PowerState state);
// 打开显示：运行中/已暂停的域仍有图形通道；其余需先启动。
bool canOpenDisplay(PowerState state);

enum class BatchAction {
    Start,
    Shutdown,
    ForceOff,
};

// 返回可执行该批量动作的行下标，顺序与输入一致。
QVector<int> batchTargets(const QVector<PowerState> &states, BatchAction action);

QString memoryText(int memoryMiB);
QString vcpuText(int vcpu);

} // namespace vmstate

#endif // VMSTATE_H
