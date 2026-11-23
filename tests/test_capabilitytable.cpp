#include "base/capabilitytable.h"

#include <QCoreApplication>

#include <cstdio>

using namespace capability;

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

static void testInternalSnapshot()
{
    check(internalSnapshot(FirmwareKind::Bios, PowerState::Shutoff).allowed,
          "BIOS shutoff snapshot allowed");
    check(internalSnapshot(FirmwareKind::Bios, PowerState::Running).allowed,
          "BIOS running snapshot allowed");
    check(internalSnapshot(FirmwareKind::Bios, PowerState::Paused).allowed,
          "BIOS paused snapshot allowed");
    check(internalSnapshot(FirmwareKind::UefiPflash, PowerState::Shutoff).allowed,
          "UEFI shutoff snapshot allowed");

    const SnapshotRule running = internalSnapshot(FirmwareKind::UefiPflash, PowerState::Running);
    check(!running.allowed && running.needShutdown, "UEFI running snapshot denied + need shutdown");
    check(running.reason.contains(QStringLiteral("关机")), "UEFI running denial mentions shutdown");

    const SnapshotRule paused = internalSnapshot(FirmwareKind::UefiPflash, PowerState::Paused);
    check(!paused.allowed && paused.needShutdown, "UEFI paused snapshot denied");
}

static void testFirmwareSupport()
{
    const FirmwareSupport none = firmwareSupport(false, false);
    check(none.bios && !none.uefiPflash && !none.tpm2, "no OVMF: BIOS only");
    check(firmwareChoices(none) == QStringList{QStringLiteral("BIOS")},
          "choices: BIOS only");

    const FirmwareSupport uefi = firmwareSupport(true, false);
    check(uefi.uefiPflash && !uefi.tpm2, "OVMF only: UEFI without TPM");
    check(firmwareChoices(uefi) == (QStringList{QStringLiteral("BIOS"), QStringLiteral("UEFI")}),
          "choices: BIOS + UEFI");

    const FirmwareSupport full = firmwareSupport(true, true);
    check(full.uefiPflash && full.tpm2, "OVMF + swtpm: UEFI + TPM2");
    check(firmwareChoices(full).contains(QStringLiteral("UEFI + TPM 2.0")),
          "choices includes UEFI + TPM 2.0");

    const FirmwareSupport tpmOnly = firmwareSupport(false, true);
    check(!tpmOnly.tpm2, "swtpm without OVMF is not a usable TPM combo");
}

static void testThreeLayerGate()
{
    SnapshotFacts bios;
    check(snapshotCapability(bios).allowed, "BIOS shutoff static allows");
    check(snapshotCapability(bios).source == GateSource::StaticTable, "static source");

    SnapshotFacts raw;
    raw.hasRawDisk = true;
    const SnapshotCapability rawCap = snapshotCapability(raw);
    check(!rawCap.allowed && rawCap.reason.contains(QStringLiteral("raw")), "raw disk denied");

    SnapshotFacts hostdev;
    hostdev.hasHostdev = true;
    check(!snapshotCapability(hostdev).allowed, "hostdev denied");

    SnapshotFacts uefiRunning;
    uefiRunning.firmware = FirmwareKind::UefiPflash;
    uefiRunning.state = PowerState::Running;
    const SnapshotCapability runningCap = snapshotCapability(uefiRunning);
    check(!runningCap.allowed && runningCap.needShutdown, "UEFI running needs shutdown");

    SnapshotFacts uefiShutoff;
    uefiShutoff.firmware = FirmwareKind::UefiPflash;
    check(snapshotCapability(uefiShutoff).probeRecommended,
          "UEFI shutoff suggests explicit probe");

    // L1 探测为权威：允许时覆盖静态拒绝。
    const SnapshotCapability probed =
        snapshotCapability(uefiRunning, Probe::Allowed);
    check(probed.allowed && !probed.needShutdown, "probe allowed overrides static");
    check(probed.source == GateSource::RuntimeProbe, "probe source recorded");

    // L1 探测拒绝时带原因。
    const SnapshotCapability denied =
        snapshotCapability(uefiShutoff, Probe::Denied, QStringLiteral("探测失败原因"));
    check(!denied.allowed && denied.reason == QStringLiteral("探测失败原因"),
          "probe denied reason propagated");
    check(denied.source == GateSource::RuntimeProbe, "denied probe source");
}

static void testErrorFallback()
{
    const QString pflash =
        QStringLiteral("internal snapshots of a VM with pflash based firmware are not supported");
    check(isKnownSnapshotError(pflash), "pflash error recognized");
    check(snapshotErrorText(pflash).contains(QStringLiteral("关机")),
          "pflash error maps to shutdown guidance");

    const QString raw = QStringLiteral("snapshot of raw disk is not supported");
    check(isKnownSnapshotError(raw), "raw snapshot error recognized");
    check(snapshotErrorText(raw).contains(QStringLiteral("raw")), "raw error localized");

    check(!isKnownSnapshotError(QStringLiteral("connection closed")), "unrelated error ignored");
    check(snapshotErrorText(QStringLiteral("connection closed")).isEmpty(),
          "unrelated error has no mapping");
}

static void testResizeGate()
{
    check(resizeRule(0, 10, 20).allowed, "resize growth allowed without snapshots");

    const ResizeRule shrink = resizeRule(0, 10, 10);
    check(!shrink.allowed && shrink.reason.contains(QStringLiteral("大于")),
          "resize rejects same/shrink");

    const ResizeRule snap = resizeRule(2, 10, 20);
    check(!snap.allowed && snap.reason.contains(QStringLiteral("快照")),
          "resize blocked by snapshots");

    const QString detail = QStringLiteral("Can't resize a v2 image which has snapshots");
    check(isKnownResizeError(detail), "known resize error recognized");
    check(resizeErrorText(detail).contains(QStringLiteral("快照")),
          "resize error localized");
    check(!isKnownResizeError(QStringLiteral("permission denied")),
          "unrelated resize error ignored");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testInternalSnapshot();
    testFirmwareSupport();
    testThreeLayerGate();
    testErrorFallback();
    testResizeGate();
    std::printf("%s: capabilitytable %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
