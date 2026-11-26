#include "base/vmstate.h"

#include <QCoreApplication>

#include <cstdio>

using namespace vmstate;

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

static void testTextAndRank()
{
    check(text(PowerState::Running) == QStringLiteral("运行中"), "running text");
    check(text(PowerState::Shutoff) == QStringLiteral("已关机"), "shutoff text");
    check(text(PowerState::Paused) == QStringLiteral("已暂停"), "paused text");
    check(text(PowerState::Pmsuspended) == QStringLiteral("已休眠"), "pmsuspended text");
    check(text(PowerState::Crashed) == QStringLiteral("已崩溃"), "crashed text");
    check(text(PowerState::Unknown) == QStringLiteral("未知"), "unknown text");

    check(sortRank(PowerState::Running) < sortRank(PowerState::Paused)
          && sortRank(PowerState::Paused) < sortRank(PowerState::Shutoff)
          && sortRank(PowerState::Shutoff) < sortRank(PowerState::Unknown),
          "sort ranks: running < paused < shutoff < unknown");
}

static void testActions()
{
    check(canStart(PowerState::Shutoff) && !canStart(PowerState::Running)
          && !canStart(PowerState::Crashed), "start only shutoff");
    check(canShutdown(PowerState::Running) && !canShutdown(PowerState::Paused)
          && !canShutdown(PowerState::Shutoff), "shutdown only running");
    check(canPause(PowerState::Running) && !canPause(PowerState::Paused), "pause only running");
    check(canSave(PowerState::Running) && canSave(PowerState::Paused)
          && !canSave(PowerState::Shutoff), "save running/paused");
    check(canOpenDisplay(PowerState::Running) && canOpenDisplay(PowerState::Paused)
          && !canOpenDisplay(PowerState::Shutoff)
          && !canOpenDisplay(PowerState::Crashed), "open display running/paused only");
}

static void testBatchTargets()
{
    const QVector<PowerState> states{
        PowerState::Shutoff,
        PowerState::Running,
        PowerState::Shutoff,
        PowerState::Paused,
    };

    check(batchTargets(states, BatchAction::Start) == (QVector<int>{0, 2}),
          "batch start targets shutoff rows");
    check(batchTargets(states, BatchAction::Shutdown) == (QVector<int>{1}),
          "batch shutdown targets running rows");
    check(batchTargets(states, BatchAction::ForceOff) == (QVector<int>{1, 3}),
          "batch force-off targets non-shutoff rows");

    const QVector<PowerState> withUnknown{PowerState::Unknown, PowerState::Shutoff};
    check(batchTargets(withUnknown, BatchAction::ForceOff).isEmpty(),
          "force-off skips unknown/shutoff");
}

static void testTexts()
{
    check(memoryText(4096) == QStringLiteral("4 GiB"), "4096 -> 4 GiB");
    check(memoryText(2048) == QStringLiteral("2 GiB"), "2048 -> 2 GiB");
    check(memoryText(512) == QStringLiteral("512 MiB"), "512 -> 512 MiB");
    check(vcpuText(2) == QStringLiteral("2 vCPU"), "vcpu text");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testTextAndRank();
    testActions();
    testBatchTargets();
    testTexts();
    std::printf("%s: vmstate %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
