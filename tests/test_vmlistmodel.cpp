// 2.0.0 P7：旧 Widgets 列模型测试随 src/ui 删除，改为 QML 侧 view/VmListModel 的列表语义断言。
// 拖拽重排原属 Widgets 视图层（QDrag/QMimeData），2.0.0 由 QML 拖拽与 setCustomOrder 承担，
// 其门控/单例/顺序在 test_qml_matrix.cpp 覆盖；本测试只保留纯逻辑模型语义。
#include "view/vmlistmodel.h"

#include <QCoreApplication>
#include <QSignalSpy>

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

static QString cell(const VmListModel &model, int row, int role)
{
    return model.data(model.index(row), role).toString();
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

    Snapshot snapshot;
    snapshot.domains << shutoff << running << paused;

    VmListModel model;
    model.setSnapshot(snapshot);

    check(model.rowCount() == 3, "row count");
    // 名称稳定排序（大小写不敏感）：a-running / b-shutoff / c-paused。
    check(cell(model, 0, VmListModel::NameRole) == QLatin1String("a-running"), "name sort first");
    check(cell(model, 1, VmListModel::NameRole) == QLatin1String("b-shutoff"), "name sort second");
    check(cell(model, 2, VmListModel::NameRole) == QLatin1String("c-paused"), "name sort third");

    check(cell(model, 0, VmListModel::StateRole) == QLatin1String("running"),
          "state key normalized");
    check(cell(model, 0, VmListModel::StateTextRole) == QStringLiteral("运行中"), "state text");
    check(cell(model, 0, VmListModel::VcpuTextRole) == QStringLiteral("4 vCPU"), "vcpu text");
    check(cell(model, 0, VmListModel::MemoryTextRole) == QStringLiteral("4 GiB"), "memory text");
    check(cell(model, 0, VmListModel::IpRole) == QLatin1String("192.168.122.5"), "ip shown");
    check(cell(model, 2, VmListModel::IpRole) == QStringLiteral("—"), "empty ip placeholder");
    check(cell(model, 0, VmListModel::UuidRole) == running.uuid, "uuid role");
    check(cell(model, 0, VmListModel::SummaryRole).contains(QStringLiteral("4 vCPU")),
          "summary includes vcpu");

    check(model.roleNames().value(VmListModel::StateRole) == "stateKey", "stateKey role name");
    check(model.roleNames().value(VmListModel::HasSavedStateRole) == "hasSavedState",
          "saved-state role name");

    // 状态变化不改变顺序，stateKey 随之更新（Q2 单一门控来源）。
    model.updateDomainState(QStringLiteral("a-running"), PowerState::Shutoff);
    check(cell(model, 0, VmListModel::NameRole) == QLatin1String("a-running"),
          "state change does not reorder rows");
    check(cell(model, 0, VmListModel::StateRole) == QLatin1String("shutoff"),
          "state key updated in place");

    // 自定义顺序优先于名称。
    model.setCustomOrder(QStringList{QStringLiteral("c-paused"), QStringLiteral("a-running"),
                                     QStringLiteral("b-shutoff")});
    check(cell(model, 0, VmListModel::NameRole) == QLatin1String("c-paused"), "custom order first");
    check(cell(model, 1, VmListModel::NameRole) == QLatin1String("a-running"), "custom order second");

    // 文件夹过滤：把 a-running 归到「开发环境」，切到该文件夹只剩它。
    vmorg::Data org;
    org.folders << vmorg::Folder{QStringLiteral("开发环境"), QStringLiteral("#0d9488")};
    org.assignments.insert(QStringLiteral("a-running"), QStringLiteral("开发环境"));
    org.order = QStringList{QStringLiteral("a-running"), QStringLiteral("b-shutoff"),
                            QStringLiteral("c-paused")};
    model.setOrganization(org);
    model.setCurrentFolder(QStringLiteral("开发环境"));
    check(model.rowCount() == 1, "folder filter row count");
    check(cell(model, 0, VmListModel::NameRole) == QLatin1String("a-running"),
          "folder filter shows assigned vm");
    check(model.domainNames().size() == 3, "domainNames still returns all");

    model.setCurrentFolder(QString::fromUtf8(VmListModel::kUncategorized));
    check(model.rowCount() == 2, "uncategorized shows the rest");

    model.setCurrentFolder(QString::fromUtf8(VmListModel::kAllFolders));
    check(model.rowCount() == 3, "all folders shows every vm");

    // 详情补充字段 / 保存状态标记（主页面 6 列）。
    VmListModel::Meta meta;
    meta.osName = QStringLiteral("deepin 25");
    meta.network = QStringLiteral("default (NAT)");
    model.setDomainMeta(QStringLiteral("a-running"), meta);
    const QVariantMap info = model.infoFor(QStringLiteral("a-running"));
    check(info.value(QStringLiteral("osName")).toString() == QStringLiteral("deepin 25"),
          "infoFor osName");
    check(info.value(QStringLiteral("ip")).toString() == QLatin1String("192.168.122.5"),
          "infoFor ip");
    model.setHasSavedState(QStringLiteral("a-running"), true);
    const int row = model.rowOf(QStringLiteral("a-running"));
    check(model.data(model.index(row), VmListModel::HasSavedStateRole).toBool(),
          "saved state flag");

    model.removeDomain(QStringLiteral("a-running"));
    check(model.rowCount() == 2 && model.domainNames().size() == 2, "removeDomain drops row");

    model.clear();
    check(model.rowCount() == 0, "clear resets rows");
}

static void testSnapshotDiff()
{
    DomainInfo vm;
    vm.name = QStringLiteral("vm");
    vm.state = PowerState::Shutoff;
    vm.vcpu = 2;
    vm.memoryMiB = 2048;

    Snapshot snapshot;
    snapshot.domains << vm;
    VmListModel model;
    model.setSnapshot(snapshot);

    QSignalSpy resetSpy(&model, &QAbstractItemModel::modelReset);
    QSignalSpy dataSpy(&model, &QAbstractItemModel::dataChanged);

    model.setSnapshot(snapshot);
    check(resetSpy.count() == 0, "unchanged snapshot does not reset model");
    check(dataSpy.count() == 0, "unchanged snapshot emits no dataChanged");

    snapshot.domains[0].state = PowerState::Running;
    snapshot.domains[0].ip = QStringLiteral("192.168.122.9");
    model.setSnapshot(snapshot);
    check(resetSpy.count() == 0, "state/ip change does not reset model");
    check(dataSpy.count() >= 1, "state/ip change emits dataChanged");
    check(cell(model, 0, VmListModel::StateRole) == QLatin1String("running"),
          "state role updated after diff");

    DomainInfo second;
    second.name = QStringLiteral("second");
    second.state = PowerState::Shutoff;
    snapshot.domains << second;
    model.setSnapshot(snapshot);
    check(resetSpy.count() == 1, "structure change resets model");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testModel();
    testSnapshotDiff();
    std::printf("%s: vmlistmodel %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
