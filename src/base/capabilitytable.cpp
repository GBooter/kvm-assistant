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

SnapshotCapability snapshotCapability(const SnapshotFacts &facts, Probe probe,
                                      const QString &probeError)
{
    SnapshotCapability result;

    // L2 静态表：保守占位。
    if (facts.hasRawDisk) {
        result.reason = QStringLiteral("含 raw 磁盘的虚拟机不支持内部快照，建议改用克隆备份");
        return result;
    }
    if (facts.hasHostdev) {
        result.reason = QStringLiteral("含直通设备的虚拟机不支持内部快照");
        return result;
    }

    const SnapshotRule rule = internalSnapshot(facts.firmware, facts.state);
    result.allowed = rule.allowed;
    result.needShutdown = rule.needShutdown;
    result.reason = rule.reason;
    result.probeRecommended = rule.allowed && facts.firmware == FirmwareKind::UefiPflash;

    // L1 运行时探测：结果权威，可放开或收紧静态结论。
    if (probe == Probe::Allowed) {
        result.allowed = true;
        result.needShutdown = false;
        result.reason.clear();
        result.source = GateSource::RuntimeProbe;
        result.probeRecommended = false;
    } else if (probe == Probe::Denied) {
        result.allowed = false;
        result.needShutdown = false;
        result.reason = probeError.isEmpty()
            ? QStringLiteral("运行时能力探测未通过，已禁用快照")
            : probeError;
        result.source = GateSource::RuntimeProbe;
        result.probeRecommended = false;
    }

    return result;
}

bool isKnownSnapshotError(const QString &detail)
{
    const QString text = detail.toLower();
    return text.contains(QStringLiteral("pflash"))
           || (text.contains(QStringLiteral("snapshot"))
               && text.contains(QStringLiteral("not supported")))
           || (text.contains(QStringLiteral("raw"))
               && text.contains(QStringLiteral("snapshot")));
}

QString snapshotErrorText(const QString &detail)
{
    const QString text = detail.toLower();
    if (text.contains(QStringLiteral("pflash")))
        return QStringLiteral("UEFI 虚拟机不支持运行中的内部快照，请先关机再创建");
    if (text.contains(QStringLiteral("raw")) && text.contains(QStringLiteral("snapshot")))
        return QStringLiteral("含 raw 磁盘的虚拟机不支持快照，建议改用克隆备份");
    return QString();
}

ResizeRule resizeRule(int snapshotCount, qint64 currentGiB, qint64 newGiB)
{
    ResizeRule rule;
    if (newGiB <= currentGiB) {
        rule.allowed = false;
        rule.reason = QStringLiteral("新容量必须大于当前容量，不支持缩小");
        return rule;
    }
    if (snapshotCount > 0) {
        rule.allowed = false;
        rule.reason = QStringLiteral("该虚拟机含 %1 个内部快照，扩容前请先删除快照")
                          .arg(snapshotCount);
        return rule;
    }
    return rule;
}

bool isKnownResizeError(const QString &detail)
{
    const QString text = detail.toLower();
    return text.contains(QStringLiteral("resize"))
           && text.contains(QStringLiteral("snapshot"));
}

QString resizeErrorText(const QString &detail)
{
    if (isKnownResizeError(detail))
        return QStringLiteral("该磁盘含内部快照，无法扩容，请先删除快照");
    return QString();
}

} // namespace capability
