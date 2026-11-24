#include "base/libvirtservice.h"
#include "ui/vmdetailpage.h"

#include <QApplication>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QTableWidget>
#include <QTreeView>

#include <cstdio>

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

static QStringList treeNames(QStandardItemModel *model, const QModelIndex &parent = QModelIndex())
{
    QStringList names;
    for (int row = 0; row < model->rowCount(parent); ++row) {
        const QModelIndex index = model->index(row, 0, parent);
        names << index.data().toString();
        names << treeNames(model, index);
    }
    return names;
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    LibvirtService service;   // 不启动，仅作为构造依赖
    VmDetailPage page(QStringLiteral("m3-test-ui"), &service);

    auto *create = page.findChild<QPushButton *>(QStringLiteral("createSnapshot"));
    auto *banner = page.findChild<QLabel *>(QStringLiteral("gateBanner"));
    auto *tree = page.findChild<QTreeView *>(QStringLiteral("snapshotTree"));
    auto *pages = page.findChild<QStackedWidget *>();
    check(create && banner && tree && pages, "snapshot widgets constructed");
    check(pages && pages->count() == 6, "six tabs constructed");

    libvirtdata::DomainDetail bios;
    bios.name = QStringLiteral("m3-test-ui");
    bios.state = vmstate::PowerState::Running;
    bios.vcpu = 2;
    bios.memoryMiB = 1024;
    page.setDetail(bios.name, bios);
    check(create && create->isEnabled(), "BIOS running snapshot allowed");
    check(banner && banner->text().contains(QStringLiteral("可用")), "BIOS gate banner allows");

    libvirtdata::DomainDetail uefi = bios;
    uefi.uefi = true;
    page.setDetail(uefi.name, uefi);
    check(create && !create->isEnabled(), "UEFI running snapshot disabled");
    check(banner && banner->text().contains(QStringLiteral("关机")),
          "UEFI running banner asks shutdown");

    uefi.state = vmstate::PowerState::Shutoff;
    page.setDetail(uefi.name, uefi);
    check(create && create->isEnabled(), "UEFI shutoff snapshot allowed");

    QVector<libvirtdata::SnapshotInfo> snapshots;
    libvirtdata::SnapshotInfo s1;
    s1.name = QStringLiteral("s1");
    s1.current = true;
    s1.description = QStringLiteral("root");
    libvirtdata::SnapshotInfo s2;
    s2.name = QStringLiteral("s2");
    s2.parent = QStringLiteral("s1");
    snapshots << s1 << s2;
    page.setSnapshots(bios.name, snapshots);

    auto *model = tree ? qobject_cast<QStandardItemModel *>(tree->model()) : nullptr;
    check(model != nullptr, "snapshot model attached");
    check(model && model->rowCount() == 1, "one snapshot root row");
    if (model && model->rowCount() == 1) {
        const QModelIndex root = model->index(0, 0);
        check(root.data().toString().contains(QStringLiteral("当前")),
              "current marker in snapshot name");
        check(model->rowCount(root) == 1, "one child snapshot row");
        check(treeNames(model).join(QLatin1Char('|')).contains(QStringLiteral("s2")),
              "child snapshot listed");
    }

    // ---- 磁盘页与扩容预门控 ----
    auto *diskTable = page.findChild<QTableWidget *>(QStringLiteral("diskTable"));
    auto *resize = page.findChild<QPushButton *>(QStringLiteral("resizeDisk"));
    check(diskTable && resize, "disk widgets constructed");

    libvirtdata::DiskInfo disk;
    disk.target = QStringLiteral("vda");
    disk.device = QStringLiteral("disk");
    disk.bus = QStringLiteral("virtio");
    disk.format = QStringLiteral("qcow2");
    disk.path = QStringLiteral("/tmp/m3-test-ui.qcow2");
    disk.capacityGiB = 1;
    disk.discard = true;

    libvirtdata::DomainDetail withDisk = bios;
    withDisk.disks = {disk};
    withDisk.snapshotCount = 0;
    page.setDetail(withDisk.name, withDisk);
    check(diskTable && diskTable->rowCount() == 1, "disk row populated");
    check(resize && !resize->isEnabled(), "resize disabled before selection");
    if (diskTable)
        diskTable->selectRow(0);
    check(resize && resize->isEnabled(), "resize enabled for selected local disk");

    withDisk.snapshotCount = 1;
    page.setDetail(withDisk.name, withDisk);
    if (diskTable)
        diskTable->selectRow(0);
    check(resize && !resize->isEnabled(), "resize pre-disabled when snapshots exist");
    check(resize && resize->toolTip().contains(QStringLiteral("快照")),
          "resize tooltip explains snapshot gate");

    // ---- 克隆/迁移按钮门控 ----
    auto *cloneButton = page.findChild<QPushButton *>(QStringLiteral("cloneDomain"));
    auto *migrateButton = page.findChild<QPushButton *>(QStringLiteral("migrateStorage"));
    check(cloneButton && migrateButton, "clone/migrate buttons constructed");

    libvirtdata::PoolDetail pool;
    pool.name = QStringLiteral("m3-test-pool-b");
    pool.path = QStringLiteral("/tmp/m3-test-b");
    pool.availableGiB = 100;
    page.setPools({pool});

    libvirtdata::DomainDetail shutoff = withDisk;
    shutoff.state = vmstate::PowerState::Shutoff;
    shutoff.snapshotCount = 0;
    page.setDetail(shutoff.name, shutoff);
    check(cloneButton && cloneButton->isEnabled(), "clone enabled when shutoff");
    check(migrateButton && migrateButton->isEnabled(), "migrate enabled when shutoff");

    libvirtdata::DomainDetail running = shutoff;
    running.state = vmstate::PowerState::Running;
    page.setDetail(running.name, running);
    check(cloneButton && !cloneButton->isEnabled(), "clone disabled when running");
    check(migrateButton && !migrateButton->isEnabled(), "migrate disabled when running");

    std::printf("%s: vmdetailpage %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
