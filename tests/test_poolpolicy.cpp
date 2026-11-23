#include "base/poolpolicy.h"

#include <QCoreApplication>

#include <cstdio>

using namespace poolpolicy;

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

static libvirtdata::PoolVolumeInfo volume(const QString &name,
                                          const QStringList &usedBy = QStringList())
{
    libvirtdata::PoolVolumeInfo value;
    value.name = name;
    value.path = QStringLiteral("/tmp/pool/") + name;
    value.format = QStringLiteral("qcow2");
    value.capacityGiB = 1;
    value.usedBy = usedBy;
    return value;
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    const QStringList names{QStringLiteral("default")};
    check(nameError(QStringLiteral("m3-test-pool"), names).isEmpty(), "valid pool name");
    check(!nameError(QString(), names).isEmpty(), "empty pool name rejected");
    check(!nameError(QStringLiteral("a b"), names).isEmpty(), "space rejected");
    check(!nameError(QStringLiteral("default"), names).isEmpty(), "duplicate rejected");

    const QStringList paths{QStringLiteral("/var/lib/libvirt/images")};
    check(pathError(QStringLiteral("/tmp/new-pool"), paths).isEmpty(), "absolute path ok");
    check(!pathError(QStringLiteral("relative"), paths).isEmpty(), "relative path rejected");
    check(!pathError(QStringLiteral("/var/lib/libvirt/images"), paths).isEmpty(),
          "duplicate path rejected");

    libvirtdata::PoolDetail pool;
    pool.name = QStringLiteral("m3-test-pool");
    pool.path = QStringLiteral("/tmp/kvm-assistant-m3-test");
    pool.capacityGiB = 10;
    pool.availableGiB = 8;
    pool.volumes = {volume(QStringLiteral("free.qcow2")),
                    volume(QStringLiteral("used.qcow2"), {QStringLiteral("m3-test-snap")})};

    const QString blocker = deleteBlocker(pool);
    check(blocker.contains(QStringLiteral("m3-test-snap")), "blocker lists domain");
    check(blocker.contains(QStringLiteral("used.qcow2")), "blocker lists volume");

    pool.volumes = {volume(QStringLiteral("free.qcow2"))};
    check(deleteBlocker(pool).isEmpty(), "unreferenced pool deletable");

    const QString summary = usageSummary(pool);
    check(summary.contains(QStringLiteral("/tmp/kvm-assistant-m3-test")), "summary path");
    check(summary.contains(QStringLiteral("10")) && summary.contains(QStringLiteral("8")),
          "summary capacity/available");
    check(summary.contains(QStringLiteral("1")), "summary volume count");

    std::printf("%s: poolpolicy %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
