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

// ---- F3 三层门控（M3a-D2）----
// L1 运行时探测为权威；L2 静态表仅首屏预填充；L3 错误串兜底。
// 本机 libvirt 9.10 无 dirty bitmap 查询 API，故门控不宣称覆盖位图。

enum class Probe {
    NotRun,    // 尚未探测，用静态表占位
    Allowed,   // 关机态显式探测成功
    Denied,    // 关机态显式探测失败（probeError 为原因）
};

enum class GateSource {
    StaticTable,
    RuntimeProbe,
    ErrorFallback,
};

struct SnapshotFacts {
    FirmwareKind firmware = FirmwareKind::Bios;
    PowerState state = PowerState::Shutoff;
    bool hasRawDisk = false;
    bool hasHostdev = false;
};

struct SnapshotCapability {
    bool allowed = false;
    bool needShutdown = false;
    QString reason;
    GateSource source = GateSource::StaticTable;
    bool probeRecommended = false;
};

SnapshotCapability snapshotCapability(const SnapshotFacts &facts,
                                      Probe probe = Probe::NotRun,
                                      const QString &probeError = QString());

// L3：命中 pflash / raw 等已知快照限制错误串。
bool isKnownSnapshotError(const QString &detail);
// 命中已知错误串时返回中文兜底文案，否则空串。
QString snapshotErrorText(const QString &detail);

// ---- 扩容门控（M3a-D3 / T-09）----
// 本机 libvirt 9.10 无 dirty bitmap 查询 API；判据为内部快照数 + 错误串兜底，
// 不宣称已覆盖 dirty bitmap。
struct ResizeRule {
    bool allowed = true;
    QString reason;
};

ResizeRule resizeRule(int snapshotCount, qint64 currentGiB, qint64 newGiB);
bool isKnownResizeError(const QString &detail);
QString resizeErrorText(const QString &detail);

} // namespace capability

#endif // CAPABILITYTABLE_H
