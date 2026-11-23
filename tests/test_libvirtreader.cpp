#include "base/libvirtreader.h"

#include <libvirt/virterror.h>

#include <QCoreApplication>

#include <cstdio>

using namespace libvirtdata;

static void quietError(void *, virErrorPtr)
{
}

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

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    virSetErrorFunc(nullptr, quietError);
    virInitialize();
    virConnectPtr conn = virConnectOpenReadOnly("qemu:///system");
    if (!conn) {
        std::printf("SKIP: libvirt unavailable: %s\n", qPrintable(lastErrorText()));
        return 0;
    }

    QString error;
    const Snapshot snapshot = readSnapshot(conn, &error);
    check(error.isEmpty(), "read snapshot without error");
    check(!snapshot.domains.isEmpty(), "domains listed read-only");
    check(!snapshot.pools.isEmpty(), "pools listed read-only");
    check(!snapshot.networks.isEmpty(), "networks listed read-only");

    bool sawDefaultPool = false;
    for (const PoolInfo &pool : snapshot.pools) {
        if (pool.name == QLatin1String("default")) {
            sawDefaultPool = true;
            check(!pool.path.isEmpty(), "default pool path present");
        }
    }
    check(sawDefaultPool, "default pool present");

    bool sawDefaultNetwork = false;
    for (const NetworkInfo &network : snapshot.networks) {
        if (network.name == QLatin1String("default"))
            sawDefaultNetwork = true;
    }
    check(sawDefaultNetwork, "default network present");

    for (const DomainInfo &domain : snapshot.domains) {
        check(!domain.name.isEmpty(), "domain name non-empty");
        check(domain.memoryMiB > 0, "domain memory > 0");
    }

    virConnectClose(conn);

    std::printf("%s: libvirtreader %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
