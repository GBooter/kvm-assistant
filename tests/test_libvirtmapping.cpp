#include "base/libvirttypes.h"

#include <QCoreApplication>

#include <cstdio>

using namespace libvirtdata;
using vmstate::PowerState;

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

static void testStateMapping()
{
    check(stateFromLibvirt(1) == PowerState::Running, "RUNNING -> running");
    check(stateFromLibvirt(2) == PowerState::Running, "BLOCKED -> running");
    check(stateFromLibvirt(3) == PowerState::Paused, "PAUSED -> paused");
    check(stateFromLibvirt(4) == PowerState::Shutoff, "SHUTDOWN -> shutoff");
    check(stateFromLibvirt(5) == PowerState::Shutoff, "SHUTOFF -> shutoff");
    check(stateFromLibvirt(6) == PowerState::Crashed, "CRASHED -> crashed");
    check(stateFromLibvirt(7) == PowerState::Pmsuspended, "PMSUSPENDED -> pmsuspended");
    check(stateFromLibvirt(0) == PowerState::Unknown, "NOSTATE -> unknown");
    check(stateFromLibvirt(99) == PowerState::Unknown, "unknown code -> unknown");
}

static void testErrorClassification()
{
    check(classifyOpenError(QStringLiteral("no connection driver available for qemu:///system"))
          == ConnectionProblem::UriUnsupported, "uri unsupported");
    check(classifyOpenError(QStringLiteral("Failed to connect socket to '/var/run/libvirt/libvirt-sock': Connection refused"))
          == ConnectionProblem::ServiceUnavailable, "service unavailable");
    check(classifyOpenError(QStringLiteral("authentication unavailable: no polkit agent available"))
          == ConnectionProblem::PermissionDenied, "permission denied");
    check(classifyOpenError(QStringLiteral("some unexpected failure")) == ConnectionProblem::Unknown,
          "unknown error");
    check(classifyOpenError(QString()) == ConnectionProblem::Unknown, "empty error -> unknown");

    check(!connectionMessage(ConnectionProblem::None, QString()).size(),
          "none -> empty message");
    check(connectionMessage(ConnectionProblem::ServiceUnavailable, QString()).contains(QStringLiteral("libvirtd")),
          "service message mentions libvirtd");
    check(connectionMessage(ConnectionProblem::PermissionDenied, QString()).contains(QStringLiteral("权限")),
          "permission message mentions permission");
    check(connectionMessage(ConnectionProblem::Unknown, QStringLiteral("raw detail"))
          == QLatin1String("raw detail"), "unknown keeps detail");
}

static void testSnapshotEquality()
{
    DomainInfo domain;
    domain.name = QStringLiteral("vm");
    domain.uuid = QStringLiteral("uuid");
    domain.state = PowerState::Shutoff;
    domain.vcpu = 2;
    domain.memoryMiB = 2048;

    Snapshot left;
    left.domains << domain;
    Snapshot right = left;
    check(sameSnapshot(left, right), "identical snapshot compares equal");

    right.domains[0].state = PowerState::Running;
    check(!sameSnapshot(left, right), "domain state change detected");

    right = left;
    PoolInfo pool;
    pool.name = QStringLiteral("default");
    right.pools << pool;
    check(!sameSnapshot(left, right), "pool count change detected");

    right = left;
    NetworkInfo network;
    network.name = QStringLiteral("default");
    right.networks << network;
    check(!sameSnapshot(left, right), "network count change detected");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testStateMapping();
    testErrorClassification();
    testSnapshotEquality();
    std::printf("%s: libvirtmapping %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
