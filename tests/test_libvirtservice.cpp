#include "base/libvirtservice.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>

#include <cstdio>

using namespace libvirtdata;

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

    LibvirtService service;
    Snapshot snapshot;
    bool gotSnapshot = false;
    bool connected = false;
    QString lastMessage;

    QEventLoop loop;
    QObject::connect(&service, &LibvirtService::snapshotReady,
                     [&](const Snapshot &value) {
                         snapshot = value;
                         gotSnapshot = true;
                         loop.quit();
                     });
    QObject::connect(&service, &LibvirtService::connectionChanged,
                     [&](bool isConnected, const QString &message) {
                         connected = isConnected;
                         lastMessage = message;
                     });

    QTimer::singleShot(10000, &loop, &QEventLoop::quit);
    service.start();
    loop.exec();
    service.stop();

    if (!gotSnapshot) {
        std::printf("SKIP: libvirt service unavailable: %s\n", qPrintable(lastMessage));
        return 0;
    }

    check(connected, "worker reports connected");
    check(!snapshot.domains.isEmpty(), "worker snapshot has domains");
    check(!snapshot.pools.isEmpty(), "worker snapshot has pools");
    check(!snapshot.networks.isEmpty(), "worker snapshot has networks");

    std::printf("%s: libvirtservice %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
