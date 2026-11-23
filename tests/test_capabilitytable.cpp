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

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testInternalSnapshot();
    testFirmwareSupport();
    std::printf("%s: capabilitytable %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
