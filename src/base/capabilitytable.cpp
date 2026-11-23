#include "capabilitytable.h"

namespace capability {

SnapshotRule internalSnapshot(FirmwareKind firmware, PowerState state)
{
    SnapshotRule rule;
    if (firmware == FirmwareKind::Bios) {
        rule.allowed = true;
        return rule;
    }
    if (state == PowerState::Shutoff) {
        rule.allowed = true;
        return rule;
    }
    rule.allowed = false;
    rule.needShutdown = true;
    rule.reason = QStringLiteral("UEFI 虚拟机请先关机再创建快照");
    return rule;
}

FirmwareSupport firmwareSupport(bool ovmfPresent, bool swtpmPresent)
{
    FirmwareSupport support;
    support.uefiPflash = ovmfPresent;
    // Win11 的 TPM 2.0 必须伴随 UEFI；缺 OVMF 时 swtpm 单独在位也不构成可用组合。
    support.tpm2 = ovmfPresent && swtpmPresent;
    return support;
}

QStringList firmwareChoices(const FirmwareSupport &support)
{
    QStringList choices;
    if (support.bios)
        choices << QStringLiteral("BIOS");
    if (support.uefiPflash)
        choices << QStringLiteral("UEFI");
    if (support.tpm2)
        choices << QStringLiteral("UEFI + TPM 2.0");
    return choices;
}

} // namespace capability
