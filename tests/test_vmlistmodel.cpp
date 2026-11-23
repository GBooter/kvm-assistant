#include "ui/vmlistmodel.h"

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

static void testModel()
{
    DomainInfo shutoff;
    shutoff.name = QStringLiteral("b-shutoff");
    shutoff.state = PowerState::Shutoff;
    shutoff.vcpu = 2;
    shutoff.memoryMiB = 2048;
    shutoff.note = QStringLiteral("note-b");

    DomainInfo running;
    running.name = QStringLiteral("a-running");
    running.state = PowerState::Running;
    running.vcpu = 4;
    running.memoryMiB = 4096;
    running.ip = QStringLiteral("192.168.122.5");
    running.uuid = QStringLiteral("12345678-1234-1234-1234-123456789abc");

    DomainInfo paused;
    paused.name = QStringLiteral("c-paused");
    paused.state = PowerState::Paused;
    paused.vcpu = 1;
    paused.memoryMiB = 1024;
    paused.ip.clear();

    Snapshot snapshot;
    snapshot.domains << shutoff << running << paused;

    VmListModel model;
    model.setSnapshot(snapshot);

    check(model.rowCount() == 3, "row count");
    check(model.columnCount() == VmListModel::ColumnCount, "column count");
    check(model.data(model.index(0, VmListModel::Name)).toString() == QLatin1String("a-running"),
          "running sorts first");
    check(model.data(model.index(1, VmListModel::Name)).toString() == QLatin1String("c-paused"),
          "paused sorts second");
    check(model.data(model.index(2, VmListModel::Name)).toString() == QLatin1String("b-shutoff"),
          "shutoff sorts last");

    check(model.data(model.index(0, VmListModel::State)).toString() == QStringLiteral("运行中"),
          "state text");
    check(model.data(model.index(0, VmListModel::Vcpu)).toString() == QStringLiteral("4 vCPU"),
          "vcpu text");
    check(model.data(model.index(0, VmListModel::Memory)).toString() == QStringLiteral("4 GiB"),
          "memory text");
    check(model.data(model.index(0, VmListModel::Ip)).toString() == QLatin1String("192.168.122.5"),
          "ip shown");
    check(model.data(model.index(2, VmListModel::Ip)).toString() == QStringLiteral("—"),
          "empty ip placeholder");
    check(model.data(model.index(0, VmListModel::Name), Qt::ToolTipRole).toString().contains(
              QStringLiteral("UUID")), "uuid tooltip");
    check(model.headerData(0, Qt::Horizontal).toString() == QStringLiteral("名称"), "header name");

    model.clear();
    check(model.rowCount() == 0, "clear resets rows");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testModel();
    std::printf("%s: vmlistmodel %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
