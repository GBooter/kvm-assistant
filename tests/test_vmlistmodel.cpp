#include "ui/vmlistmodel.h"

#include <QCoreApplication>
#include <QMimeData>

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
    // 按名称稳定排序，状态不参与：a-running / b-shutoff / c-paused。
    check(model.data(model.index(0, VmListModel::Name)).toString() == QLatin1String("a-running"),
          "name sort first");
    check(model.data(model.index(1, VmListModel::Name)).toString() == QLatin1String("b-shutoff"),
          "name sort second");
    check(model.data(model.index(2, VmListModel::Name)).toString() == QLatin1String("c-paused"),
          "name sort third");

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

    // 状态变化（启动/关机）不得改变顺序：同一批域名仅状态不同，行序依旧按名称。
    DomainInfo changed = running;
    changed.state = PowerState::Shutoff;
    Snapshot afterStart;
    afterStart.domains << shutoff << changed << paused;
    model.setSnapshot(afterStart);
    check(model.data(model.index(1, VmListModel::Name)).toString() == QLatin1String("b-shutoff"),
          "state change does not reorder rows");

    // 自定义顺序优先于名称。
    model.setCustomOrder(QStringList{QStringLiteral("c-paused"), QStringLiteral("a-running"),
                                     QStringLiteral("b-shutoff")});
    check(model.data(model.index(0, VmListModel::Name)).toString() == QLatin1String("c-paused"),
          "custom order first");
    check(model.data(model.index(1, VmListModel::Name)).toString() == QLatin1String("a-running"),
          "custom order second");

    // 拖拽顺序：把第 0 行移到第 2 行。
    const QStringList moved = model.reorderedNames(0, 2);
    check(moved.size() == 3 && moved.at(2) == QLatin1String("c-paused"),
          "drag reorders names");
    const QStringList invalidMove = model.reorderedNames(-1, 2);
    check(invalidMove == model.customOrder(), "invalid drag keeps existing order");

    // 文件夹过滤：把 a-running 归到“开发环境”，切到该文件夹只剩它。
    vmorg::Data org;
    org.folders << vmorg::Folder{QStringLiteral("开发环境"), QStringLiteral("#0d9488")};
    org.assignments.insert(QStringLiteral("a-running"), QStringLiteral("开发环境"));
    org.order = QStringList{QStringLiteral("a-running"), QStringLiteral("b-shutoff"),
                            QStringLiteral("c-paused")};
    model.setOrganization(org);
    model.setCurrentFolder(QStringLiteral("开发环境"));
    check(model.rowCount() == 1, "folder filter row count");
    check(model.data(model.index(0, VmListModel::Name)).toString() == QLatin1String("a-running"),
          "folder filter shows assigned vm");
    check(model.domainNames().size() == 3, "domainNames still returns all");

    model.setCurrentFolder(QString::fromUtf8(VmListModel::kUncategorized));
    check(model.rowCount() == 2, "uncategorized shows the rest");

    model.setCurrentFolder(QString::fromUtf8(VmListModel::kAllFolders));
    check(model.rowCount() == 3, "all folders shows every vm");

    model.clear();
    check(model.rowCount() == 0, "clear resets rows");
}

static void testDragAndDrop()
{
    DomainInfo a; a.name = QStringLiteral("vm-a"); a.state = PowerState::Shutoff;
    DomainInfo b; b.name = QStringLiteral("vm-b"); b.state = PowerState::Shutoff;
    DomainInfo c; c.name = QStringLiteral("vm-c"); c.state = PowerState::Shutoff;
    Snapshot snapshot;
    snapshot.domains << c << a << b; // 输入乱序，模型按名称稳定排序

    VmListModel model;
    model.setSnapshot(snapshot);
    check(model.data(model.index(0, VmListModel::Name)).toString() == QLatin1String("vm-a"),
          "dnd baseline order");

    // 多选拖动：MIME 里是换行分隔的域名列表，顺序按可见行序。
    QModelIndexList picked;
    picked << model.index(0, VmListModel::Name) << model.index(2, VmListModel::Name);
    QMimeData *multi = model.mimeData(picked);
    check(multi != nullptr, "mimeData returns payload");
    const QString fmt = QString::fromUtf8(VmListModel::kVmNameMime);
    check(multi && multi->data(fmt) == QByteArray("vm-a\nvm-c"), "multi select payload newline sep");
    check(model.lastDragNames() == QStringList({QStringLiteral("vm-a"), QStringLiteral("vm-c")}),
          "lastDragNames records payload");

    // 拖到第 1 行之前：整块落在 vm-b 之前。
    check(model.dropMimeData(multi, Qt::MoveAction, 1, 0, QModelIndex()), "drop accepted");
    QCoreApplication::processEvents();
    check(model.customOrder()
              == QStringList({QStringLiteral("vm-a"), QStringLiteral("vm-c"),
                              QStringLiteral("vm-b")}),
          "block drop before row 1");

    // 拖到末尾：row = -1 表示追加。
    auto *single = new QMimeData;
    single->setData(fmt, QByteArray("vm-a"));
    check(model.dropMimeData(single, Qt::MoveAction, -1, 0, QModelIndex()), "drop to end accepted");
    QCoreApplication::processEvents();
    check(model.customOrder()
              == QStringList({QStringLiteral("vm-c"), QStringLiteral("vm-b"),
                              QStringLiteral("vm-a")}),
          "drop to end moves row last");
    check(model.data(model.index(2, VmListModel::Name)).toString() == QLatin1String("vm-a"),
          "view order follows custom order");

    // 拖到自身块上不产生重复项。
    auto *dup = new QMimeData;
    dup->setData(fmt, QByteArray("vm-a\nvm-a"));
    check(model.dropMimeData(dup, Qt::MoveAction, 2, 0, QModelIndex()), "self drop accepted");
    QCoreApplication::processEvents();
    check(model.customOrder().size() == 3, "self drop keeps single entry");

    // 文件夹内排序只重排可见项，不打扰其它文件夹的虚拟机。
    vmorg::Data org;
    org.folders << vmorg::Folder{QStringLiteral("F"), QString()};
    org.assignments.insert(QStringLiteral("vm-a"), QStringLiteral("F"));
    org.assignments.insert(QStringLiteral("vm-c"), QStringLiteral("F"));
    org.order = QStringList({QStringLiteral("vm-a"), QStringLiteral("vm-c"),
                             QStringLiteral("vm-b")});
    model.setOrganization(org);
    model.setCurrentFolder(QStringLiteral("F"));
    check(model.rowCount() == 2, "folder view has two rows");

    auto *inFolder = new QMimeData;
    inFolder->setData(fmt, QByteArray("vm-c"));
    check(model.dropMimeData(inFolder, Qt::MoveAction, 0, 0, QModelIndex()), "in folder drop accepted");
    QCoreApplication::processEvents();
    check(model.customOrder()
              == QStringList({QStringLiteral("vm-c"), QStringLiteral("vm-a"),
                              QStringLiteral("vm-b")}),
          "in folder reorder keeps outsider position");
    check(model.data(model.index(0, VmListModel::Name)).toString() == QLatin1String("vm-c"),
          "in folder order applied");

    delete multi;
    delete single;
    delete dup;
    delete inFolder;
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testModel();
    testDragAndDrop();
    std::printf("%s: vmlistmodel %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
