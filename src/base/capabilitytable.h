#ifndef CAPABILITYTABLE_H
#define CAPABILITYTABLE_H

// M2 能力判定层（方案 §4.2 能力表 / T-12）。
// 纯逻辑：把"固件类型 + 电源状态"映射为快照是否允许，不调用 libvirt。
// 版本相关的实测回归结果留 D4 批次补；本层先固化设计已确认的 UEFI pflash 规则。

#include <QString>
#include <QStringList>

namespace capability {

enum class FirmwareKind {
    Bios,
    UefiPflash,
};

enum class PowerState {
    Shutoff,
    Running,
    Paused,
};

struct SnapshotRule {
    bool allowed = false;
    bool needShutdown = false;
    QString reason;   // 不允许时的中文原因
};

// BIOS：任意状态允许内部快照（方案 §2.4.4）。
// UEFI(pflash)：仅关机态允许；运行/暂停态禁用并引导先关机。
SnapshotRule internalSnapshot(FirmwareKind firmware, PowerState state);

struct FirmwareSupport {
    bool bios = true;       // SeaBIOS 恒可用
    bool uefiPflash = false; // 依赖 OVMF 4M 固件
    bool tpm2 = false;       // 依赖 OVMF + swtpm
};

FirmwareSupport firmwareSupport(bool ovmfPresent, bool swtpmPresent);

// 供向导/设置页展示的固件选项，顺序稳定。
QStringList firmwareChoices(const FirmwareSupport &support);

} // namespace capability

#endif // CAPABILITYTABLE_H
