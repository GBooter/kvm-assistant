#include "base/libvirtservice.h"
#include "ui/vmdetailpage.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QTableWidget>
#include <QTreeView>
#include <QWidget>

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

    // M3a-⑨：磁盘页接收 ISO 拖拽，表格自身不拦截。
    // 拖拽手势与 validate 文案在 wizardlogic 单测覆盖（QApplication::notify 会拦截
    // 合成 Drop 事件，离屏无法据此断言页面分支）。
    auto *diskPage = page.findChild<QWidget *>(QStringLiteral("diskTab"));
    check(diskPage && diskPage->acceptDrops(), "disk tab accepts drops");
    check(diskTable && !diskTable->acceptDrops(), "disk table does not swallow drops");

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

    // ---- 计算/网络/引导控件 ----
    auto *vcpuSpin = page.findChild<QSpinBox *>(QStringLiteral("vcpuSpin"));
    auto *memorySpin = page.findChild<QSpinBox *>(QStringLiteral("memorySpin"));
    auto *nicTable = page.findChild<QTableWidget *>(QStringLiteral("nicTable"));
    auto *bootList = page.findChild<QListWidget *>(QStringLiteral("bootList"));
    auto *autostart = page.findChild<QCheckBox *>(QStringLiteral("autostart"));
    auto *applyConfig = page.findChild<QPushButton *>(QStringLiteral("applyConfig"));
    auto *revertConfig = page.findChild<QPushButton *>(QStringLiteral("revertConfig"));
    check(vcpuSpin && memorySpin && nicTable && bootList && autostart
              && applyConfig && revertConfig,
          "compute/network/boot widgets constructed");

    libvirtdata::NicInfo nic;
    nic.mac = QStringLiteral("52:54:00:aa:bb:cc");
    nic.model = QStringLiteral("virtio");
    nic.type = QStringLiteral("network");
    nic.source = QStringLiteral("default");

    libvirtdata::DiskInfo cdrom;
    cdrom.target = QStringLiteral("sda");
    cdrom.device = QStringLiteral("cdrom");
    cdrom.bus = QStringLiteral("sata");
    cdrom.format = QStringLiteral("raw");
    cdrom.path = QStringLiteral("/tmp/install.iso");

    libvirtdata::DomainDetail configured = shutoff;
    configured.vcpu = 2;
    configured.memoryMiB = 1024;
    configured.nics = {nic};
    configured.disks = {disk, cdrom};
    configured.bootOrder = {QStringLiteral("network"), QStringLiteral("hd")};
    configured.autostart = true;
    configured.videoModel = QStringLiteral("qxl");
    page.setDetail(configured.name, configured);
    check(vcpuSpin && vcpuSpin->value() == 2, "vcpu spin reflects detail");
    check(memorySpin && memorySpin->value() == 1024, "memory spin reflects detail");
    check(nicTable && nicTable->rowCount() == 1, "nic table populated");
    check(bootList && bootList->count() == 2, "boot list populated");
    check(bootList && bootList->item(0)->data(Qt::UserRole).toString()
                         == QLatin1String("network"),
          "boot list order preserved");
    check(autostart && autostart->isChecked(), "autostart checkbox reflects detail");
    check(applyConfig && !applyConfig->isEnabled(), "apply disabled without changes");

    if (vcpuSpin) {
        vcpuSpin->setValue(4);
        check(applyConfig && applyConfig->isEnabled(), "apply enabled after change");
        check(revertConfig && revertConfig->isEnabled(), "revert enabled after change");
        if (revertConfig)
            revertConfig->click();
        check(vcpuSpin->value() == 2, "revert restores applied value");
        check(applyConfig && !applyConfig->isEnabled(), "apply disabled after revert");
    }

    // ---- D8：显示 / 磁盘增删 / 光驱 / 探测入口 ----
    auto *videoCombo = page.findChild<QComboBox *>(QStringLiteral("videoCombo"));
    auto *probe = page.findChild<QPushButton *>(QStringLiteral("probeSnapshot"));
    auto *addDiskButton = page.findChild<QPushButton *>(QStringLiteral("addDisk"));
    auto *removeDiskButton = page.findChild<QPushButton *>(QStringLiteral("removeDisk"));
    auto *ejectButton = page.findChild<QPushButton *>(QStringLiteral("ejectMedia"));
    auto *insertButton = page.findChild<QPushButton *>(QStringLiteral("insertMedia"));
    check(videoCombo && probe && addDiskButton && removeDiskButton && ejectButton
              && insertButton,
          "display/disk/probe widgets constructed");

    // ---- M2-⑧：详情页显示标签「打开显示」入口 ----
    auto *openDisplay = page.findChild<QPushButton *>(QStringLiteral("openDisplay"));
    check(openDisplay && openDisplay->text() == QStringLiteral("打开显示"),
          "open display button constructed");
    check(openDisplay && openDisplay->isEnabled(), "open display button enabled");
    check(videoCombo && videoCombo->currentText() == QLatin1String("qxl"),
          "video combo reflects detail");
    check(probe && probe->isEnabled(), "probe enabled when shutoff");
    check(diskTable && diskTable->rowCount() == 2, "two disk rows (disk + cdrom)");

    if (diskTable) {
        diskTable->selectRow(0);
        check(removeDiskButton && removeDiskButton->isEnabled(),
              "remove disk enabled for data disk");
        check(ejectButton && !ejectButton->isEnabled(),
              "eject disabled for data disk");

        diskTable->selectRow(1);
        check(ejectButton && ejectButton->isEnabled(), "eject enabled for cdrom");
        check(insertButton && insertButton->isEnabled(), "insert enabled for cdrom");
        check(removeDiskButton && !removeDiskButton->isEnabled(),
              "remove disk disabled for cdrom");
    }

    page.setDetail(running.name, running);
    check(probe && !probe->isEnabled(), "probe disabled when running");

    // ---- M3b：NAT 与 IP 展示 ----
    auto *natButton = page.findChild<QPushButton *>(QStringLiteral("connectNat"));
    auto *natStatus = page.findChild<QLabel *>(QStringLiteral("natStatus"));
    auto *ipLabel = page.findChild<QLabel *>(QStringLiteral("ipLabel"));
    auto *bridgeButton = page.findChild<QPushButton *>(QStringLiteral("bridgeButton"));
    check(natButton && natStatus && ipLabel && bridgeButton, "NAT widgets constructed");
    check(bridgeButton && !bridgeButton->isEnabled(), "bridge entry disabled");
    check(bridgeButton && !bridgeButton->toolTip().isEmpty(), "bridge disabled reason shown");

    page.setDetail(configured.name, configured);
    check(natStatus && natStatus->text().contains(QStringLiteral("已接入")),
          "NAT status shows connected for default nic");

    libvirtdata::DomainDetail withIp = configured;
    withIp.ip = QStringLiteral("192.168.122.5");
    page.setDetail(withIp.name, withIp);
    check(ipLabel && ipLabel->text().contains(QStringLiteral("192.168.122.5")),
          "IP displayed for running domain");

    libvirtdata::DomainDetail withoutNic = configured;
    withoutNic.nics.clear();
    page.setDetail(withoutNic.name, withoutNic);
    check(natStatus && natStatus->text().contains(QStringLiteral("未接入")),
          "NAT status shows not connected without nic");

    // ---- M3b 扩展：仅主机（Host-Only）网络 ----
    auto *hostOnlyButton = page.findChild<QPushButton *>(QStringLiteral("connectHostOnly"));
    auto *hostOnlyStatus = page.findChild<QLabel *>(QStringLiteral("hostOnlyStatus"));
    check(hostOnlyButton && hostOnlyStatus, "host-only widgets constructed");
    check(hostOnlyButton && hostOnlyButton->isEnabled(), "host-only button enabled");
    check(hostOnlyButton && hostOnlyButton->toolTip().contains(QStringLiteral("无法访问外网")),
          "host-only tooltip explains no internet");
    check(hostOnlyStatus && hostOnlyStatus->text().contains(QStringLiteral("未接入")),
          "host-only status shows not connected for NAT-only nic");

    libvirtdata::NicInfo natNic = nic;
    natNic.ip = QStringLiteral("192.168.122.5");
    libvirtdata::NicInfo hostOnlyNic = nic;
    hostOnlyNic.mac = QStringLiteral("52:54:00:aa:bb:dd");
    hostOnlyNic.source = QStringLiteral("hostonly0");
    hostOnlyNic.ip = QStringLiteral("192.168.150.2");

    libvirtdata::DomainDetail dual = configured;
    dual.nics = {natNic, hostOnlyNic};
    page.setDetail(dual.name, dual);
    check(natStatus && natStatus->text().contains(QStringLiteral("可上外网")),
          "NAT status confirms internet access");
    check(hostOnlyStatus && hostOnlyStatus->text().contains(QStringLiteral("已接入仅主机")),
          "host-only status shows connected for hostonly0 nic");
    check(hostOnlyStatus && hostOnlyStatus->text().contains(QStringLiteral("不能上外网")),
          "host-only status warns no internet");
    check(ipLabel && ipLabel->text().contains(QStringLiteral("192.168.122.5"))
              && ipLabel->text().contains(QStringLiteral("192.168.150.2")),
          "dual nic IPs displayed per network");
    check(nicTable && nicTable->rowCount() == 2, "dual nics listed");
    check(nicTable && nicTable->columnCount() == 5, "nic table has IP column");
    if (nicTable && nicTable->rowCount() == 2) {
        check(nicTable->item(0, 4) && nicTable->item(0, 4)->text()
                                           == QStringLiteral("192.168.122.5"),
              "NAT nic IP cell populated");
        check(nicTable->item(1, 4) && nicTable->item(1, 4)->text()
                                           == QStringLiteral("192.168.150.2"),
              "host-only nic IP cell populated");
    }

    libvirtdata::DomainDetail hostOnlyOnly = configured;
    hostOnlyOnly.nics = {hostOnlyNic};
    page.setDetail(hostOnlyOnly.name, hostOnlyOnly);
    check(natStatus && natStatus->text().contains(QStringLiteral("未接入")),
          "NAT status not connected with host-only nic alone");
    check(hostOnlyStatus && hostOnlyStatus->text().contains(QStringLiteral("已接入仅主机")),
          "host-only status still connected alone");

    // ---- 错误本地化展示（D7） ----
    auto *status = page.findChild<QLabel *>(QStringLiteral("statusLabel"));
    check(status != nullptr, "status label present");
    page.showResult(false, QStringLiteral("Permission denied"));
    check(status && status->text().contains(QStringLiteral("权限")),
          "error localized in status");
    check(status && status->toolTip().contains(QStringLiteral("原文")),
          "raw error folded into tooltip");

    page.showResult(false, QStringLiteral("unmapped weird failure"));
    check(status && status->text() == QStringLiteral("unmapped weird failure"),
          "unmapped error shown as-is");

    std::printf("%s: vmdetailpage %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
