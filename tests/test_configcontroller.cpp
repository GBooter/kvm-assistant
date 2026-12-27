// 2.0.0 P3：配置/快照控制器逻辑测试（qml 后端构建；覆盖原 VmDetailPage 六分节语义）。
// 不启动 LibvirtWorker：直接向 LibvirtService 注入只读结果，断言控制器状态/事务/门控/确认文案。
#include "base/appconfig.h"
#include "base/libvirtservice.h"
#include "base/libvirttypes.h"
#include "base/vmstate.h"
#include "view/configcontroller.h"
#include "view/configtransaction.h"
#include "view/snapshotcontroller.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <QVariantMap>

class TestConfigController : public QObject
{
    Q_OBJECT

private slots:
    void test_configTransaction();
    void test_configDetailAndTransaction();
    void test_configImmediateActions();
    void test_guestToolsDownloadDir();
    void test_guestToolsIsoBuildIsAsync();
    void test_snapshotController();
};

static libvirtdata::DomainDetail makeDetail(const QString &name, vmstate::PowerState state)
{
    libvirtdata::DomainDetail detail;
    detail.name = name;
    detail.uuid = QStringLiteral("11111111-2222-3333-4444-555555555555");
    detail.state = state;
    detail.vcpu = 2;
    detail.memoryMiB = 2048;
    detail.uefi = false;
    detail.autostart = false;
    detail.note = QStringLiteral("old note");
    detail.videoModel = QStringLiteral("qxl");
    detail.bootOrder = QStringList{QStringLiteral("hd"), QStringLiteral("cdrom"),
                                   QStringLiteral("network")};
    detail.snapshotCount = 1;
    detail.spice = true;
    detail.spiceListen = QStringLiteral("127.0.0.1");
    detail.spicePort = 5900;

    libvirtdata::DiskInfo disk;
    disk.target = QStringLiteral("vda");
    disk.bus = QStringLiteral("virtio");
    disk.device = QStringLiteral("disk");
    disk.format = QStringLiteral("qcow2");
    disk.path = QStringLiteral("/var/lib/libvirt/images/ubuntu.qcow2");
    disk.capacityGiB = 60;
    disk.allocationGiB = 20;
    detail.disks << disk;

    libvirtdata::DiskInfo cdrom;
    cdrom.target = QStringLiteral("sda");
    cdrom.bus = QStringLiteral("sata");
    cdrom.device = QStringLiteral("cdrom");
    cdrom.format = QStringLiteral("raw");
    cdrom.path = QStringLiteral("/iso/install.iso");
    detail.disks << cdrom;

    libvirtdata::NicInfo nic;
    nic.mac = QStringLiteral("52:54:00:12:34:56");
    nic.model = QStringLiteral("virtio");
    nic.type = QStringLiteral("network");
    nic.source = QStringLiteral("default");
    nic.ip = QStringLiteral("192.168.122.10");
    detail.nics << nic;
    detail.ip = nic.ip;
    return detail;
}

static libvirtdata::SnapshotInfo makeSnapshot(const QString &name, const QString &parent,
                                               bool current, bool includesMemory)
{
    libvirtdata::SnapshotInfo info;
    info.name = name;
    info.description = QStringLiteral("desc-") + name;
    info.parent = parent;
    info.current = current;
    info.includesMemory = includesMemory;
    info.createdAt = QDateTime::fromString(QStringLiteral("2026-12-17 10:00:00"),
                                           QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    return info;
}

void TestConfigController::test_configTransaction()
{
    ConfigTransaction tx;
    tx.setApplied(QStringLiteral("vcpu"), QStringLiteral("CPU 核心数"), QStringLiteral("2"));
    tx.setApplied(QStringLiteral("memory"), QStringLiteral("内存"), QStringLiteral("2048"));
    QVERIFY(!tx.isDirty());
    QCOMPARE(tx.previewText(), QStringLiteral("无未应用修改"));

    tx.setPending(QStringLiteral("vcpu"), QStringLiteral("4"));
    QVERIFY(tx.isDirty());
    QVERIFY(tx.previewText().contains(QStringLiteral("CPU 核心数：2 → 4")));
    QCOMPARE(tx.pendingValue(QStringLiteral("memory")), QStringLiteral("2048"));

    // 改回原值即不再 dirty（与原实现一致）。
    tx.setPending(QStringLiteral("vcpu"), QStringLiteral("2"));
    QVERIFY(!tx.isDirty());

    tx.setPending(QStringLiteral("vcpu"), QStringLiteral("8"));
    tx.setPending(QStringLiteral("memory"), QStringLiteral("4096"));
    QCOMPARE(tx.dirtyKeys().size(), 2);
    QVERIFY(tx.previewText().contains(QStringLiteral("内存：2048 → 4096")));
    tx.revert();
    QVERIFY(!tx.isDirty());

    tx.setPending(QStringLiteral("memory"), QStringLiteral("4096"));
    tx.markApplied();
    QVERIFY(!tx.isDirty());
    QCOMPARE(tx.appliedValue(QStringLiteral("memory")), QStringLiteral("4096"));
}

void TestConfigController::test_configDetailAndTransaction()
{
    LibvirtService service;
    ConfigController cfg(&service);
    QCOMPARE(cfg.domain(), QString());

    QSignalSpy detailSpy(&cfg, &ConfigController::detailChanged);
    QSignalSpy transactionSpy(&cfg, &ConfigController::transactionChanged);
    cfg.openConfig(QStringLiteral("ubuntu"));
    QCOMPARE(cfg.domain(), QStringLiteral("ubuntu"));
    QVERIFY(!cfg.loaded());
    QVERIFY(detailSpy.count() >= 1);
    QVERIFY(cfg.detail().isEmpty() || !cfg.detail().contains(QStringLiteral("vcpu")));

    // 注入只读详情。
    service.domainDetailReady(QStringLiteral("ubuntu"), makeDetail(QStringLiteral("ubuntu"),
                                                                  vmstate::PowerState::Running));
    QVERIFY(cfg.loaded());
    QCOMPARE(cfg.stateKey(), QStringLiteral("running"));
    QCOMPARE(cfg.stateText(), QStringLiteral("运行中"));
    QVERIFY(cfg.coldBlocked());
    QVERIFY(!cfg.isShutoff());

    const QVariantMap d = cfg.detail();
    QCOMPARE(d.value(QStringLiteral("name")).toString(), QStringLiteral("ubuntu"));
    QCOMPARE(d.value(QStringLiteral("vcpu")).toInt(), 2);
    QCOMPARE(d.value(QStringLiteral("memoryMiB")).toInt(), 2048);
    QCOMPARE(d.value(QStringLiteral("firmware")).toString(), QStringLiteral("BIOS"));
    QCOMPARE(d.value(QStringLiteral("autostart")).toBool(), false);
    QCOMPARE(d.value(QStringLiteral("note")).toString(), QStringLiteral("old note"));
    QCOMPARE(d.value(QStringLiteral("videoModel")).toString(), QStringLiteral("qxl"));
    QCOMPARE(d.value(QStringLiteral("diskCount")).toInt(), 2);
    QCOMPARE(d.value(QStringLiteral("nicCount")).toInt(), 1);

    QCOMPARE(cfg.disks().size(), 2);
    const QVariantMap disk0 = cfg.disks().at(0).toMap();
    QCOMPARE(disk0.value(QStringLiteral("target")).toString(), QStringLiteral("vda"));
    QVERIFY(!disk0.value(QStringLiteral("isCdrom")).toBool());
    QVERIFY(cfg.disks().at(1).toMap().value(QStringLiteral("isCdrom")).toBool());

    QCOMPARE(cfg.nics().size(), 1);
    QCOMPARE(cfg.nics().at(0).toMap().value(QStringLiteral("mac")).toString(),
             QStringLiteral("52:54:00:12:34:56"));

    // 初始无待应用修改；事务值来自详情。
    QVERIFY(!cfg.dirty());
    QCOMPARE(cfg.pendingVcpu(), 2);
    QCOMPARE(cfg.pendingMemory(), 2048);
    QCOMPARE(cfg.pendingVideo(), QStringLiteral("qxl"));
    QCOMPARE(cfg.pendingNote(), QStringLiteral("old note"));
    QCOMPARE(cfg.pendingAutostart(), false);
    QCOMPARE(cfg.pendingBootOrder(), (QStringList{QStringLiteral("hd"), QStringLiteral("cdrom"),
                                                  QStringLiteral("network")}));
    QCOMPARE(cfg.previewText(), QStringLiteral("无未应用修改"));

    // 快照门控：BIOS 运行中可用。
    QVERIFY(cfg.snapshotAllowed());
    QVERIFY(cfg.snapshotGateReason().contains(QStringLiteral("可用")));

    // 修改多项待应用值：预览文本按项拼接。
    cfg.setPendingVcpu(4);
    cfg.setPendingMemory(4096);
    cfg.setPendingVideo(QStringLiteral("virtio"));
    cfg.setPendingNote(QStringLiteral("new note"));
    cfg.setPendingAutostart(true);
    cfg.setPendingBootOrder(QStringList{QStringLiteral("cdrom"), QStringLiteral("network"),
                                        QStringLiteral("hd")});
    QVERIFY(cfg.dirty());
    QCOMPARE(cfg.pendingVcpu(), 4);
    QCOMPARE(cfg.pendingMemory(), 4096);
    QCOMPARE(cfg.pendingAutostart(), true);
    QCOMPARE(cfg.pendingBootOrder().first(), QStringLiteral("cdrom"));
    QVERIFY(cfg.previewText().contains(QStringLiteral("CPU 核心数：2 → 4")));
    QVERIFY(cfg.previewText().contains(QStringLiteral("内存：2048 → 4096")));
    QVERIFY(cfg.previewText().contains(QStringLiteral("显卡：qxl → virtio")));

    // 应用：一次下发所有差异，保持事务模型 semantical 一致。
    QSignalSpy dispatchSpy(&cfg, &ConfigController::actionDispatched);
    QCOMPARE(cfg.applyChanges(), QString());
    QCOMPARE(dispatchSpy.count(), 5);
    QStringList dispatched;
    for (int i = 0; i < dispatchSpy.count(); ++i)
        dispatched << dispatchSpy.at(i).at(0).toString();
    QVERIFY(dispatched.contains(QStringLiteral("applyComputeConfig")));
    QVERIFY(dispatched.contains(QStringLiteral("setVideoModel")));
    QVERIFY(dispatched.contains(QStringLiteral("setBootOrder")));
    QVERIFY(dispatched.contains(QStringLiteral("setNote")));
    QVERIFY(dispatched.contains(QStringLiteral("setAutostart")));

    const QVariantMap computeArgs = dispatchSpy.at(0).at(1).toMap();
    QCOMPARE(dispatchSpy.at(0).at(0).toString(), QStringLiteral("applyComputeConfig"));
    QCOMPARE(computeArgs.value(QStringLiteral("vcpu")).toInt(), 4);
    QCOMPARE(computeArgs.value(QStringLiteral("memoryMiB")).toInt(), 4096);
    QCOMPARE(computeArgs.value(QStringLiteral("reboot")).toBool(), true);

    QVERIFY(!cfg.dirty());
    QCOMPARE(cfg.previewText(), QStringLiteral("无未应用修改"));
    QCOMPARE(cfg.detail().value(QStringLiteral("vcpu")).toInt(), 4);
    QCOMPARE(cfg.detail().value(QStringLiteral("memoryMiB")).toInt(), 4096);
    QCOMPARE(cfg.detail().value(QStringLiteral("note")).toString(), QStringLiteral("new note"));
    QCOMPARE(cfg.detail().value(QStringLiteral("autostart")).toBool(), true);
    QCOMPARE(cfg.detail().value(QStringLiteral("videoModel")).toString(), QStringLiteral("virtio"));
    QCOMPARE(cfg.pendingVcpu(), 4);
    QCOMPARE(cfg.pendingNote(), QStringLiteral("new note"));

    // 无修改时 applyChanges 不下发任何操作。
    QCOMPARE(cfg.applyChanges(), QString());
    QCOMPARE(dispatchSpy.count(), 5);

    // 非法修改：拒绝并保持 dirty，不产生下发。
    QSignalSpy rejectedSpy(&cfg, &ConfigController::applyRejected);
    cfg.setPendingVcpu(9999);
    const QString problem = cfg.applyChanges();
    QVERIFY(!problem.isEmpty());
    QVERIFY(problem.contains(QStringLiteral("CPU")));
    QCOMPARE(rejectedSpy.count(), 1);
    QCOMPARE(dispatchSpy.count(), 5);
    QVERIFY(cfg.dirty());
    cfg.discardChanges();
    QVERIFY(!cfg.dirty());
    QCOMPARE(cfg.pendingVcpu(), 4);

    // 启动顺序移动：越界不动，正常交换并标脏。
    cfg.setPendingBootOrder(QStringList{QStringLiteral("hd"), QStringLiteral("cdrom"),
                                        QStringLiteral("network")});
    cfg.moveBootDevice(0, -1);
    QCOMPARE(cfg.pendingBootOrder().first(), QStringLiteral("hd"));
    cfg.moveBootDevice(0, 1);
    QCOMPARE(cfg.pendingBootOrder(),
             (QStringList{QStringLiteral("cdrom"), QStringLiteral("hd"), QStringLiteral("network")}));
    cfg.discardChanges();

    // UEFI 运行中快照能力禁用，关机后放开。
    libvirtdata::DomainDetail uefi = makeDetail(QStringLiteral("ubuntu"),
                                               vmstate::PowerState::Running);
    uefi.uefi = true;
    service.domainDetailReady(QStringLiteral("ubuntu"), uefi);
    QVERIFY(!cfg.snapshotAllowed());
    QVERIFY(cfg.snapshotGateReason().contains(QStringLiteral("不可用")));
    uefi.state = vmstate::PowerState::Shutoff;
    service.domainDetailReady(QStringLiteral("ubuntu"), uefi);
    QVERIFY(cfg.snapshotAllowed());
    QVERIFY(!cfg.coldBlocked());
    QVERIFY(cfg.isShutoff());

    // 详情不匹配当前域时忽略。
    service.domainDetailReady(QStringLiteral("other"),
                              makeDetail(QStringLiteral("other"), vmstate::PowerState::Shutoff));
    QCOMPARE(cfg.domain(), QStringLiteral("ubuntu"));
    QCOMPARE(cfg.stateKey(), QStringLiteral("shutoff"));
}

void TestConfigController::test_configImmediateActions()
{
    LibvirtService service;
    ConfigController cfg(&service);
    cfg.openConfig(QStringLiteral("ubuntu"));
    service.domainDetailReady(QStringLiteral("ubuntu"),
                              makeDetail(QStringLiteral("ubuntu"), vmstate::PowerState::Running));

    QSignalSpy dispatchSpy(&cfg, &ConfigController::actionDispatched);

    // 运行中磁盘修改被拒绝。
    QVERIFY(cfg.addDisk(QStringLiteral("default"), 20).contains(QStringLiteral("关机")));
    QVERIFY(cfg.removeDisk(QStringLiteral("vda"), false).contains(QStringLiteral("关机")));
    QVERIFY(cfg.migrateDisks(QStringLiteral("default"), false).contains(QStringLiteral("关机")));
    QCOMPARE(dispatchSpy.count(), 0);

    // 切换为关机态后允许磁盘操作。
    libvirtdata::DomainDetail shut = makeDetail(QStringLiteral("ubuntu"),
                                               vmstate::PowerState::Shutoff);
    shut.snapshotCount = 0;
    service.domainDetailReady(QStringLiteral("ubuntu"), shut);

    QCOMPARE(cfg.addDisk(QStringLiteral("default"), 20), QString());
    QCOMPARE(dispatchSpy.count(), 1);
    QCOMPARE(dispatchSpy.at(0).at(0).toString(), QStringLiteral("addDisk"));

    // 含快照时扩容被能力表拒绝；无快照时允许。
    libvirtdata::DomainDetail withSnap = shut;
    withSnap.snapshotCount = 1;
    service.domainDetailReady(QStringLiteral("ubuntu"), withSnap);
    QVERIFY(cfg.resizeDisk(QStringLiteral("vda"), 80).contains(QStringLiteral("快照")));
    service.domainDetailReady(QStringLiteral("ubuntu"), shut);
    QCOMPARE(cfg.resizeDisk(QStringLiteral("vda"), 80), QString());
    QVERIFY(cfg.resizeDisk(QStringLiteral("vda"), 50).contains(QStringLiteral("大于")));
    QVERIFY(cfg.resizeDisk(QStringLiteral("vdz"), 80).contains(QStringLiteral("未找到")));

    QCOMPARE(cfg.removeDisk(QStringLiteral("vda"), false), QString());
    QCOMPARE(cfg.migrateDisks(QStringLiteral("default"), true), QString());

    // 光驱：插入/弹出。
    QCOMPARE(cfg.insertMedia(QString()), QStringLiteral("请选择 ISO 文件。"));
    QCOMPARE(cfg.insertMedia(QStringLiteral("/iso/a.iso")), QString());
    QCOMPARE(cfg.ejectMedia(), QString());

    // 本地 ISO 元信息：供 CD/DVD 页「准备挂载」条与手动路径校验使用（只读文件属性，不挂载）。
    {
        QTemporaryDir isoInfoDir;
        QVERIFY(isoInfoDir.isValid());
        const QString isoInfoPath = isoInfoDir.filePath(QStringLiteral("unit-test.iso"));
        const QString txtInfoPath = isoInfoDir.filePath(QStringLiteral("not-iso.txt"));
        {
            QFile iso(isoInfoPath);
            QVERIFY(iso.open(QIODevice::WriteOnly));
            iso.write(QByteArray(4096, 'i'));
        }
        {
            QFile txt(txtInfoPath);
            QVERIFY(txt.open(QIODevice::WriteOnly));
            txt.write("text");
        }
        const QVariantMap isoMap = cfg.isoFileInfo(isoInfoPath);
        QCOMPARE(isoMap.value(QStringLiteral("exists")).toBool(), true);
        QCOMPARE(isoMap.value(QStringLiteral("isIso")).toBool(), true);
        QCOMPARE(isoMap.value(QStringLiteral("fileName")).toString(), QStringLiteral("unit-test.iso"));
        QCOMPARE(isoMap.value(QStringLiteral("sizeBytes")).toLongLong(), 4096LL);
        QVERIFY(!isoMap.value(QStringLiteral("sizeText")).toString().isEmpty());
        const QVariantMap txtMap = cfg.isoFileInfo(txtInfoPath);
        QCOMPARE(txtMap.value(QStringLiteral("exists")).toBool(), true);
        QCOMPARE(txtMap.value(QStringLiteral("isIso")).toBool(), false);
        const QVariantMap missingMap = cfg.isoFileInfo(isoInfoDir.filePath(QStringLiteral("missing.iso")));
        QCOMPARE(missingMap.value(QStringLiteral("exists")).toBool(), false);
        QCOMPARE(missingMap.value(QStringLiteral("isIso")).toBool(), false);
        QCOMPARE(cfg.isoFileInfo(QString()).value(QStringLiteral("exists")).toBool(), false);
    }

    // 网卡：型号校验来自 vmconfiglogic。
    QVERIFY(cfg.addNic(QStringLiteral("badmodel"), QString(), QStringLiteral("default"))
                .contains(QStringLiteral("不支持")));
    QCOMPARE(cfg.addNic(QStringLiteral("virtio"), QString(), QStringLiteral("default")), QString());
    QCOMPARE(cfg.removeNic(QStringLiteral("52:54:00:12:34:56")), QString());
    QVERIFY(cfg.removeNic(QString()).contains(QStringLiteral("选择")));

    // 连接/快照探测/按键。
    cfg.connectNat();
    cfg.connectHostOnly();
    cfg.probeSnapshot();
    cfg.sendCad();
    const QVariantMap lastArgs = dispatchSpy.last().at(1).toMap();
    QCOMPARE(dispatchSpy.last().at(0).toString(), QStringLiteral("sendKey"));
    QCOMPARE(lastArgs.value(QStringLiteral("combo")).toString(),
             QStringLiteral("ctrl+alt+Delete"));

    // 克隆：要求关机与可用存储池。
    QCOMPARE(cfg.cloneDomain(QString(), QString(), false), QStringLiteral("请输入新虚拟机名称。"));
    QVERIFY(cfg.cloneDomain(QStringLiteral("clone1"), QString(), false).contains(QStringLiteral("目标池")));
    QVector<libvirtdata::PoolDetail> pools;
    libvirtdata::PoolDetail pool;
    pool.name = QStringLiteral("default");
    pool.path = QStringLiteral("/var/lib/libvirt/images");
    pool.active = true;
    pool.capacityGiB = 500;
    pool.availableGiB = 300;
    pools << pool;
    service.poolsReady(pools);
    QCOMPARE(cfg.pools().size(), 1);
    QCOMPARE(cfg.cloneRequiredGiB(), 20);
    QCOMPARE(cfg.cloneDomain(QStringLiteral("clone1"), QString(), false), QString());
    QCOMPARE(dispatchSpy.last().at(0).toString(), QStringLiteral("cloneDomain"));
    QCOMPARE(dispatchSpy.last().at(1).toMap().value(QStringLiteral("pool")).toString(),
             QStringLiteral("default"));

    // 备份导出：空目录/运行中提示；有效目录下发。
    cfg.exportDisks(QString());
    QVERIFY(cfg.statusMessage().contains(QStringLiteral("目录")));

    // 共享目录校验与持久化（用临时目录，避免污染真实配置）。
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    QFile::setPermissions(temp.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner
                                          | QFile::ReadGroup | QFile::ExeGroup
                                          | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther);
    QCOMPARE(cfg.validateFolder(temp.path()), QString());
    QVERIFY(!cfg.validateFolder(QStringLiteral("relative/path")).isEmpty());
    cfg.setSpiceFolder(temp.path());
    QCOMPARE(cfg.spiceFolder(), temp.path());
    cfg.setSmbFolder(temp.path());
    QCOMPARE(cfg.smbFolder(), temp.path());
    cfg.setSpiceFolder(QString());
    cfg.setSmbFolder(QString());

    // 探测覆盖：拒绝时门控文案来自运行时探测。
    cfg.setProbeOverride(true, false, QStringLiteral("qemu 拒绝"));
    QVERIFY(!cfg.snapshotAllowed());
    QVERIFY(cfg.snapshotGateReason().contains(QStringLiteral("qemu 拒绝")));
    cfg.setProbeOverride(true, true);
    QVERIFY(cfg.snapshotAllowed());
    QVERIFY(cfg.snapshotGateReason().contains(QStringLiteral("运行时探测通过")));
}

void TestConfigController::test_guestToolsDownloadDir()
{
    // 与正式程序一致的 QSettings 身份，确保旧 DConfig meta 缺键时 QSettings 兜底可写入。
    QCoreApplication::setOrganizationName(QStringLiteral("kvmassistant"));
    QCoreApplication::setApplicationName(QStringLiteral("kvm-assistant"));
    AppConfig config;
    const QString origDownloadDir = config.downloadDir();
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    QVERIFY(config.setDownloadDir(temp.path()));

    LibvirtService service;
    ConfigController cfg(&service);
    cfg.setConfig(&config);

    // 未下载/无记录时的校验提示（不触网）。
    QVERIFY(cfg.guestToolsIsoPath().isEmpty());
    QVERIFY(cfg.checkGuestToolsUpdate().contains(QStringLiteral("尚未下载")));
    QVERIFY(cfg.mountGuestTools().contains(QStringLiteral("尚未下载")));

    // downloadDir 生效：工具盘缓存路径落在下载目录，状态文本包含大小。
    const QString isoPath = QDir(temp.path()).filePath(QStringLiteral("spice-guest-tools.iso"));
    {
        QFile iso(isoPath);
        QVERIFY(iso.open(QIODevice::WriteOnly));
        iso.write(QByteArray(2 * 1024 * 1024, 'x'));
        iso.close();
    }
    QCOMPARE(cfg.guestToolsIsoPath(), isoPath);
    QVERIFY(cfg.guestToolsCacheText().contains(QStringLiteral("MiB")));
    QVERIFY(cfg.checkGuestToolsUpdate().contains(QStringLiteral("没有下载记录")));

    config.setDownloadDir(origDownloadDir);
}

void TestConfigController::test_guestToolsIsoBuildIsAsync()
{
    QFile source(QStringLiteral(KVM_ASSISTANT_SOURCE_DIR "/src/view/configcontroller.cpp"));
    QVERIFY(source.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString text = QString::fromUtf8(source.readAll());
    QVERIFY2(!text.contains(QStringLiteral("waitForFinished(60000)")),
             "工具盘 ISO 生成不得在 GUI 线程同步等待 60 秒");
    QVERIFY(text.contains(QStringLiteral("&QProcess::finished")));
    QVERIFY(text.contains(QStringLiteral("startGuestToolsIsoBuild")));
}

void TestConfigController::test_snapshotController()
{
    LibvirtService service;
    SnapshotController snap(&service);
    QSignalSpy actionSpy(&snap, &SnapshotController::actionDispatched);

    snap.openSnapshots(QStringLiteral("ubuntu"));
    QCOMPARE(snap.domain(), QStringLiteral("ubuntu"));
    QVERIFY(!snap.loaded());

    // UEFI 运行中：门控禁用。
    libvirtdata::DomainDetail detail = makeDetail(QStringLiteral("ubuntu"),
                                                  vmstate::PowerState::Running);
    detail.uefi = true;
    service.domainDetailReady(QStringLiteral("ubuntu"), detail);
    QVERIFY(!snap.gateAllowed());
    QVERIFY(snap.gateReason().contains(QStringLiteral("不可用")));
    QVERIFY(!snap.canIncludeMemory());

    // BIOS 运行中：允许 + 可含内存。
    detail.uefi = false;
    service.domainDetailReady(QStringLiteral("ubuntu"), detail);
    QVERIFY(snap.gateAllowed());
    QVERIFY(snap.canIncludeMemory());
    QCOMPARE(snap.stateKey(), QStringLiteral("running"));
    QVERIFY(snap.active());

    // 快照树：s1 -> s2(current)，s3 独立根；父缺失的 s4 提升为根。
    QVector<libvirtdata::SnapshotInfo> flat;
    flat << makeSnapshot(QStringLiteral("s1"), QString(), false, false);
    flat << makeSnapshot(QStringLiteral("s2"), QStringLiteral("s1"), true, true);
    flat << makeSnapshot(QStringLiteral("s3"), QString(), false, false);
    flat << makeSnapshot(QStringLiteral("s4"), QStringLiteral("missing"), false, false);
    service.snapshotsReady(QStringLiteral("ubuntu"), flat);

    QVERIFY(snap.loaded());
    QCOMPARE(snap.count(), 4);
    const QVariantList tree = snap.tree();
    QCOMPARE(tree.size(), 3); // s1, s3, s4(orphan promoted)
    const QVariantMap root0 = tree.at(0).toMap();
    QCOMPARE(root0.value(QStringLiteral("name")).toString(), QStringLiteral("s1"));
    const QVariantList children = root0.value(QStringLiteral("children")).toList();
    QCOMPARE(children.size(), 1);
    QCOMPARE(children.at(0).toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("s2"));

    // 默认选中 current 快照。
    QCOMPARE(snap.selectedName(), QStringLiteral("s2"));
    QCOMPARE(snap.selected().value(QStringLiteral("name")).toString(), QStringLiteral("s2"));
    QVERIFY(snap.selected().value(QStringLiteral("includesMemory")).toBool());
    QCOMPARE(snap.selected().value(QStringLiteral("createdAt")).toString(),
             QStringLiteral("2026-12-17 10:00:00"));

    snap.select(QStringLiteral("s1"));
    QCOMPARE(snap.selectedName(), QStringLiteral("s1"));
    QVERIFY(!snap.selected().value(QStringLiteral("includesMemory")).toBool());
    QCOMPARE(snap.selected().value(QStringLiteral("childCount")).toInt(), 1);

    // 名称校验沿用 snapshotlogic。
    QVERIFY(!snap.nameError(QStringLiteral("")).isEmpty());
    QVERIFY(snap.nameError(QStringLiteral("s1")).contains(QStringLiteral("已存在")));
    QVERIFY(snap.nameError(QStringLiteral("a/b")).contains(QStringLiteral("斜杠")));
    QCOMPARE(snap.nameError(QStringLiteral("s-new")), QString());

    // 确认文案：删除带子快照提示提升挂接；回滚区分含内存/不含内存/关机态。
    const QString deleteText = snap.deleteWarning(QStringLiteral("s1"));
    QVERIFY(deleteText.contains(QStringLiteral("s1")));
    QVERIFY(deleteText.contains(QStringLiteral("1 个子快照")));
    QVERIFY(deleteText.contains(QStringLiteral("提升")));
    QCOMPARE(snap.deleteWarning(QStringLiteral("nope")), QString());

    QVERIFY(snap.revertWarning(QStringLiteral("s2")).contains(QStringLiteral("运行状态")));
    snap.select(QStringLiteral("s1"));
    QVERIFY(snap.revertWarning(QStringLiteral("s1")).contains(QStringLiteral("自动关机")));

    detail.state = vmstate::PowerState::Shutoff;
    service.domainDetailReady(QStringLiteral("ubuntu"), detail);
    QVERIFY(snap.revertWarning(QStringLiteral("s1")).contains(QStringLiteral("覆盖")));
    QVERIFY(!snap.active());

    // 创建校验/门控：重名拒绝，正常名称下发。
    QSignalSpy rejectedSpy(&snap, &SnapshotController::createRejected);
    QVERIFY(!snap.createSnapshot(QStringLiteral("s1"), QStringLiteral("d"), false).isEmpty());
    QCOMPARE(rejectedSpy.count(), 1);
    QCOMPARE(actionSpy.count(), 0);

    QCOMPARE(snap.createSnapshot(QStringLiteral("new-1"), QStringLiteral("desc"), false), QString());
    QCOMPARE(actionSpy.count(), 1);
    QCOMPARE(actionSpy.at(0).at(0).toString(), QStringLiteral("createSnapshot"));
    QCOMPARE(actionSpy.at(0).at(1).toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("new-1"));
    QVERIFY(!snap.createSnapshot(QStringLiteral("   "), QString(), false).isEmpty());

    // 回滚/删除/探测下发。
    snap.revertSnapshot(QStringLiteral("s1"));
    QCOMPARE(actionSpy.last().at(0).toString(), QStringLiteral("revertSnapshot"));
    snap.deleteSnapshot(QStringLiteral("s1"), false);
    QCOMPARE(actionSpy.last().at(0).toString(), QStringLiteral("deleteSnapshot"));
    QCOMPARE(actionSpy.last().at(1).toMap().value(QStringLiteral("deleteChildren")).toBool(), false);
    snap.probeSnapshot();
    QCOMPARE(actionSpy.last().at(0).toString(), QStringLiteral("probeSnapshot"));

    // 无匹配快照时不动作。
    const int before = actionSpy.count();
    snap.revertSnapshot(QStringLiteral("nope"));
    snap.deleteSnapshot(QStringLiteral("nope"), false);
    QCOMPARE(actionSpy.count(), before);

    // UEFI 运行中拒绝创建并给出原因。
    detail.uefi = true;
    detail.state = vmstate::PowerState::Running;
    service.domainDetailReady(QStringLiteral("ubuntu"), detail);
    const QString blocked = snap.createSnapshot(QStringLiteral("uefi-new"), QString(), false);
    QVERIFY(!blocked.isEmpty());
    QVERIFY(blocked.contains(QStringLiteral("不可用")));
}

QTEST_GUILESS_MAIN(TestConfigController)
#include "test_configcontroller.moc"
