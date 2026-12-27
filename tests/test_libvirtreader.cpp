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
    if (snapshot.domains.isEmpty())
        std::printf("SKIP: no domains defined on qemu:///system; domain checks skipped\n");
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

    // M3a 追加：单域详情、快照列表、池与卷引用（全部只读）。
    if (!snapshot.domains.isEmpty()) {
        const QString name = snapshot.domains.first().name;
        QString detailError;
        const DomainDetail detail = readDomainDetail(conn, name, &detailError);
        check(detailError.isEmpty(), "read domain detail without error");
        check(detail.name == name, "detail name matches");
        check(!detail.uuid.isEmpty(), "detail uuid present");
        check(detail.vcpu > 0 && detail.memoryMiB > 0, "detail resources present");
        check(!detail.disks.isEmpty(), "detail disks parsed");

        QString snapshotsError;
        const QVector<SnapshotInfo> snapshots = readSnapshots(conn, name, &snapshotsError);
        check(snapshotsError.isEmpty(), "read snapshots without error");
        check(snapshots.size() == detail.snapshotCount, "snapshot count consistent");
    }

    QString poolsError;
    const QVector<PoolDetail> poolDetails = readPools(conn, &poolsError);
    check(poolsError.isEmpty(), "read pool details without error");
    check(poolDetails.size() == snapshot.pools.size(), "pool detail count consistent");

    bool sawDefaultPath = false;
    for (const PoolDetail &pool : poolDetails) {
        if (pool.name == QLatin1String("default"))
            sawDefaultPath = !pool.path.isEmpty();
        for (const PoolVolumeInfo &volume : pool.volumes)
            check(!volume.name.isEmpty(), "volume name non-empty");
    }
    check(sawDefaultPath, "default pool path present in detail");

    virConnectClose(conn);

    std::printf("%s: libvirtreader %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
