// P5：WizardController 逻辑测试（6 步向导、校验停留、osidentity 自动识别、创建下发与文件夹归属）。
#include "view/wizardcontroller.h"

#include "base/libvirtservice.h"
#include "base/osidentity.h"
#include "base/settingslogic.h"
#include "base/vmorganization.h"
#include "view/shellstate.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QVariantList>
#include <QVariantMap>

class TestWizardController : public QObject
{
    Q_OBJECT

private slots:
    void test_defaultsAndValidation();
    void test_isoDetectAndCreate();
    void test_spaceAndFolderValidation();
    void test_legacyOsLimits();
    void test_firmwareSelection();
    void test_resetAndCancel();

private:
    static libvirtdata::Snapshot makeSnapshot(qint64 defaultAvailableGiB);
};

libvirtdata::Snapshot TestWizardController::makeSnapshot(qint64 defaultAvailableGiB)
{
    libvirtdata::Snapshot snapshot;
    libvirtdata::DomainInfo existing;
    existing.name = QStringLiteral("existing-vm");
    existing.state = vmstate::PowerState::Shutoff;
    snapshot.domains << existing;

    libvirtdata::PoolInfo isos;
    isos.name = QStringLiteral("isos");
    isos.path = QStringLiteral("/var/lib/libvirt/images/isos");
    isos.active = true;
    isos.availableGiB = 30;
    snapshot.pools << isos;

    libvirtdata::PoolInfo pool;
    pool.name = QStringLiteral("default");
    pool.path = QStringLiteral("/var/lib/libvirt/images");
    pool.active = true;
    pool.autostart = true;
    pool.availableGiB = defaultAvailableGiB;
    snapshot.pools << pool;

    libvirtdata::NetworkInfo defaultNet;
    defaultNet.name = QStringLiteral("default");
    defaultNet.active = true;
    defaultNet.autostart = true;
    snapshot.networks << defaultNet;
    libvirtdata::NetworkInfo labNet;
    labNet.name = QStringLiteral("lab-net");
    labNet.active = true;
    labNet.autostart = false;
    snapshot.networks << labNet;
    return snapshot;
}

void TestWizardController::test_defaultsAndValidation()
{
    LibvirtService libvirt;
    ShellState shell;
    WizardController wiz(&libvirt, nullptr, &shell);
    wiz.setHostOverride(8, 16384);
    libvirt.snapshotReady(makeSnapshot(300));
    wiz.reset();

    QCOMPARE(wiz.step(), 0);
    QCOMPARE(wiz.configType(), QStringLiteral("typical"));
    QCOMPARE(wiz.os(), QStringLiteral("linux-other"));
    QCOMPARE(wiz.pools().size(), 2);
    QCOMPARE(wiz.poolName(), QStringLiteral("default"));   // settingslogic 默认池回退
    QCOMPARE(wiz.poolFreeGiB(), qint64(300));
    QVERIFY(wiz.poolHint().contains(QStringLiteral("300")));
    QCOMPARE(wiz.vcpu(), 2);
    QCOMPARE(wiz.memoryMiB(), 4096);
    QCOMPARE(wiz.diskGiB(), 64);
    QVERIFY(wiz.hostText().contains(QStringLiteral("8 核")));
    QVERIFY(wiz.hostText().contains(QStringLiteral("16384 MiB")));
    QCOMPARE(wiz.osOptions().size(), 10);
    QVERIFY(wiz.summaryText().contains(QStringLiteral("未填写")));
    QVERIFY(wiz.summaryText().contains(QStringLiteral("存储位置：default")));
    QCOMPARE(wiz.memoryUnit(), QStringLiteral("MiB"));
    QCOMPARE(wiz.networks().size(), 2);
    QCOMPARE(wiz.network(), QStringLiteral("default"));
    QVERIFY(wiz.summaryText().contains(QStringLiteral("default（NAT）")));
    wiz.setNetwork(QStringLiteral("lab-net"));
    QCOMPARE(wiz.network(), QStringLiteral("lab-net"));
    QVERIFY(wiz.summaryText().contains(QStringLiteral("lab-net")));
    wiz.setNetwork(QStringLiteral("no-such-net"));
    QCOMPARE(wiz.network(), QStringLiteral("lab-net"));
    wiz.setNetwork(QStringLiteral("default"));
    wiz.setMemoryUnit(QStringLiteral("GB"));
    QCOMPARE(wiz.memoryUnit(), QStringLiteral("GB"));
    wiz.setMemoryUnit(QStringLiteral("GiB"));
    QCOMPARE(wiz.memoryUnit(), QStringLiteral("GB"));
    wiz.setMemoryUnit(QStringLiteral("bogus"));
    QCOMPARE(wiz.memoryUnit(), QStringLiteral("MiB"));
    wiz.setName(QStringLiteral("中文虚拟机"));
    QVERIFY(wiz.nameError().contains(QStringLiteral("中文")));
    wiz.setName(QString());
    QVERIFY(wiz.nameError().isEmpty());

    QSignalSpy rejected(&wiz, &WizardController::actionRejected);
    wiz.next();   // step0 配置类型 → 通过
    QCOMPARE(wiz.step(), 1);
    wiz.next();   // step1 安装介质：未选 ISO 且未稍后安装 → 停留
    QCOMPARE(wiz.step(), 1);
    QVERIFY(wiz.errorText().contains(QStringLiteral("ISO")));
    QCOMPARE(rejected.count(), 1);

    wiz.setIsoLater(true);
    QVERIFY(wiz.isoHint().contains(QStringLiteral("稍后安装")));
    wiz.next();
    QCOMPARE(wiz.step(), 2);
    QVERIFY(wiz.errorText().isEmpty());

    wiz.setOs(QStringLiteral("windows11"));
    QCOMPARE(wiz.os(), QStringLiteral("windows11"));
    QCOMPARE(wiz.osLabel(), QStringLiteral("Windows 11"));
    QCOMPARE(wiz.firmwareLabel(), QStringLiteral("UEFI"));
    QVERIFY(wiz.osHint().contains(QStringLiteral("TPM")));
    QVERIFY(wiz.osHint().contains(QStringLiteral("UEFI")));
    QCOMPARE(wiz.memoryMinMiB(), 4096);
    QCOMPARE(wiz.diskMinGiB(), 64);
    QCOMPARE(wiz.memoryMiB(), 4096);
    QCOMPARE(wiz.diskGiB(), 64);

    // 步骤可点击回看；向后跳转需当前步校验通过。
    wiz.goStep(0);
    QCOMPARE(wiz.step(), 0);
    wiz.goStep(3);
    QCOMPARE(wiz.step(), 3);
    wiz.next();   // 名称未填 → 停留 step3
    QCOMPARE(wiz.step(), 3);
    QVERIFY(wiz.errorText().contains(QStringLiteral("名称")));
    wiz.setName(QStringLiteral("existing-vm"));
    QVERIFY(wiz.nameError().contains(QStringLiteral("已存在")));
    wiz.next();
    QCOMPARE(wiz.step(), 3);
    QVERIFY(wiz.errorText().contains(QStringLiteral("已存在")));
    wiz.setName(QStringLiteral("中文名称"));
    wiz.next();
    QCOMPARE(wiz.step(), 3);
    QVERIFY(wiz.errorText().contains(QStringLiteral("不支持中文")));
    wiz.setName(QStringLiteral("demo-vm"));
    wiz.next();
    QCOMPARE(wiz.step(), 4);

    // 硬件范围与摘要。
    wiz.setVcpu(4);
    wiz.setMemoryMiB(8192);
    wiz.setDiskGiB(100);
    wiz.setVideoModel(QStringLiteral("virtio"));
    wiz.next();
    QCOMPARE(wiz.step(), 5);
    const QString summary = wiz.summaryText();
    QVERIFY(summary.contains(QStringLiteral("demo-vm")));
    QVERIFY(summary.contains(QStringLiteral("Windows 11")));
    QVERIFY(summary.contains(QStringLiteral("固件：UEFI")));
    QVERIFY(summary.contains(QStringLiteral("8192 MiB")));
    QVERIFY(summary.contains(QStringLiteral("100 GiB")));
    QVERIFY(summary.contains(QStringLiteral("稍后安装")));
    QVERIFY(summary.contains(QStringLiteral("默认")) || summary.contains(QStringLiteral("default")));
    wiz.goStep(1);   // 回看允许（即使当前是摘要）
    QCOMPARE(wiz.step(), 1);
}

void TestWizardController::test_isoDetectAndCreate()
{
    // 准备文件夹持久化（vmorg 默认路径；XDG_DATA_HOME 由测试环境隔离）。
    QFile::remove(vmorg::defaultFilePath());
    vmorg::Store store;
    vmorg::Data org;
    vmorg::Folder folder;
    folder.name = QStringLiteral("work");
    org.folders << folder;
    QVERIFY(store.save(org));

    QTemporaryDir isoDir;
    QVERIFY(isoDir.isValid());
    const QString winIso = isoDir.filePath(QStringLiteral("Win11_Test.iso"));
    {
        QFile file(winIso);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QByteArray(2048, 'w'));
    }
    QFile::setPermissions(winIso, QFileDevice::ReadOwner | QFileDevice::WriteOwner);

    LibvirtService libvirt;
    ShellState shell;
    WizardController wiz(&libvirt, nullptr, &shell);
    wiz.setHostOverride(8, 16384);
    libvirt.snapshotReady(makeSnapshot(300));
    wiz.reset();
    QVERIFY(wiz.folders().contains(QStringLiteral("work")));

    QSignalSpy dispatched(&wiz, &WizardController::actionDispatched);
    QSignalSpy rejected(&wiz, &WizardController::actionRejected);
    QSignalSpy created(&wiz, &WizardController::created);

    wiz.next();   // step 0 -> 1
    wiz.setIsoPath(winIso);
    // 0700 临时目录下 QEMU 不可读：不再自动导入，先阻止前进并要求最小只读授权。
    QVERIFY(wiz.isoNeedsImport());
    QVERIFY(wiz.isoNeedsPermission());
    QVERIFY(wiz.isoHint().contains(QStringLiteral("无法读取")));
    QVERIFY(!wiz.detectedOsLabel().isEmpty());
    QCOMPARE(wiz.os(), QStringLiteral("windows11"));
    QCOMPARE(wiz.firmwareLabel(), QStringLiteral("UEFI"));
    QVERIFY(wiz.isoPath() == winIso);
    wiz.next();
    QCOMPARE(wiz.step(), 1);
    QVERIFY(wiz.errorText().contains(QStringLiteral("QEMU")));

    if (isoaccess::aclToolAvailable() && !isoaccess::inspect(winIso).requiresAdmin) {
        wiz.grantIsoAccess();
    } else {
        QFile::setPermissions(isoDir.path(),
                              QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                                  | QFileDevice::ExeGroup | QFileDevice::ReadOther
                                  | QFileDevice::ExeOther);
        QFile::setPermissions(winIso,
                              QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                  | QFileDevice::ReadGroup | QFileDevice::ReadOther);
        wiz.setIsoPath(QString());
        wiz.setIsoPath(winIso);
    }
    QVERIFY(!wiz.isoNeedsImport());
    QVERIFY(wiz.isoHint().contains(QStringLiteral("直接使用")));

    wiz.next();   // step 1 -> 2
    QCOMPARE(wiz.step(), 2);
    wiz.next();   // step 2 -> 3
    QCOMPARE(wiz.step(), 3);
    wiz.setName(QStringLiteral("new-win11"));
    wiz.setFolder(QStringLiteral("work"));
    wiz.next();
    QCOMPARE(wiz.step(), 4);

    wiz.setVcpu(4);
    wiz.setMemoryMiB(8192);
    wiz.setDiskGiB(80);
    wiz.next();
    QCOMPARE(wiz.step(), 5);

    // 完成 → 下发 CreatePlan（校验全部通过）。
    wiz.next();
    QVERIFY(wiz.creating());
    QVERIFY(wiz.progressVisible());
    QCOMPARE(wiz.progressPercent(), 0);
    QCOMPARE(dispatched.count(), 1);
    QCOMPARE(dispatched.at(0).at(0).toString(), QStringLiteral("createDomain"));
    const QVariantList args = dispatched.at(0).at(1).toList();
    QCOMPARE(args.size(), 8);
    QCOMPARE(args.at(0).toString(), QStringLiteral("new-win11"));
    QCOMPARE(args.at(1).toString(), QStringLiteral("default"));
    QCOMPARE(args.at(2).toString(), QStringLiteral("new-win11.qcow2"));
    QCOMPARE(args.at(3).toString(), QFileInfo(winIso).absoluteFilePath());
    QCOMPARE(args.at(4).toBool(), false);   // ACL 已授权：直接使用，不导入存储池
    QVERIFY(args.at(5).toBool());
    QCOMPARE(args.at(6).toString(), QStringLiteral("typical"));
    QCOMPARE(args.at(7).toString(), QStringLiteral("work"));

    // 创建中忽略重复完成。
    wiz.next();
    QCOMPARE(dispatched.count(), 1);

    libvirt.importProgress(55, QStringLiteral("正在导入 ISO…"));
    QCOMPARE(wiz.progressPercent(), 55);
    QVERIFY(wiz.progressText().contains(QStringLiteral("导入")));

    // 失败：errorl10n 映射 + 停留当前步，可重试。
    libvirt.domainCreated(false, QStringLiteral("Permission denied"), QString());
    QVERIFY(!wiz.creating());
    QVERIFY(!wiz.progressVisible());
    QVERIFY(wiz.errorText().contains(QStringLiteral("权限不足")));
    // 一次来自未授权 ISO 阻止前进，一次来自创建失败。
    QCOMPARE(rejected.count(), 2);
    QVERIFY(created.isEmpty());
    QCOMPARE(shell.tabs().size(), 1);

    wiz.next();   // 重试
    QCOMPARE(dispatched.count(), 2);
    libvirt.domainCreated(true, QStringLiteral("已创建：new-win11"), QStringLiteral("new-win11"));
    QVERIFY(!wiz.creating());
    QCOMPARE(wiz.progressPercent(), 100);
    QVERIFY(wiz.errorText().isEmpty());
    QCOMPARE(created.count(), 1);
    QCOMPARE(created.at(0).at(0).toString(), QStringLiteral("new-win11"));
    // 成功后选中并打开该 VM 标签。
    QCOMPARE(shell.currentTab(), QStringLiteral("vm:new-win11"));
    QCOMPARE(shell.selectedDomain(), QStringLiteral("new-win11"));
    bool hasTab = false;
    for (const QVariant &tab : shell.tabs()) {
        if (tab.toMap().value(QStringLiteral("tabId")).toString() == QStringLiteral("vm:new-win11"))
            hasTab = true;
    }
    QVERIFY(hasTab);
    // 文件夹归属写入 vmorg。
    const vmorg::Data saved = store.load();
    QCOMPARE(saved.assignments.value(QStringLiteral("new-win11")), QStringLiteral("work"));
}

void TestWizardController::test_spaceAndFolderValidation()
{
    LibvirtService libvirt;
    ShellState shell;
    WizardController wiz(&libvirt, nullptr, &shell);
    wiz.setHostOverride(4, 8192);
    libvirt.snapshotReady(makeSnapshot(10));   // default 池仅 10 GiB
    wiz.reset();

    QCOMPARE(wiz.poolFreeGiB(), qint64(10));
    wiz.next();   // -> 1
    wiz.setIsoLater(true);
    wiz.next();   // -> 2
    wiz.next();   // -> 3
    QCOMPARE(wiz.step(), 3);
    wiz.setName(QStringLiteral("big-vm"));   // Linux 默认 64 GiB > 10 GiB
    wiz.next();
    QCOMPARE(wiz.step(), 3);
    QVERIFY(wiz.errorText().contains(QStringLiteral("空间不足")));

    wiz.setDiskGiB(8);
    wiz.setFolder(QStringLiteral("ghost"));
    wiz.next();
    QCOMPARE(wiz.step(), 3);
    QVERIFY(wiz.errorText().contains(QStringLiteral("文件夹")));
    wiz.setFolder(QString());
    wiz.next();
    QCOMPARE(wiz.step(), 4);

    // 无效 ISO：停留安装介质步骤。
    wiz.reset();
    wiz.next();
    wiz.setIsoPath(QStringLiteral("/nonexistent/ubuntu.iso"));
    QVERIFY(!wiz.isoNeedsImport());
    QVERIFY(wiz.detectedOsLabel().isEmpty());
    wiz.next();
    QCOMPARE(wiz.step(), 1);
    QVERIFY(wiz.errorText().contains(QStringLiteral("有效的 ISO")));
}

void TestWizardController::test_legacyOsLimits()
{
    LibvirtService libvirt;
    ShellState shell;
    WizardController wiz(&libvirt, nullptr, &shell);
    wiz.setHostOverride(8, 16384);
    libvirt.snapshotReady(makeSnapshot(300));
    wiz.reset();

    wiz.setOs(QStringLiteral("windows98"));
    QCOMPARE(wiz.firmwareLabel(), QStringLiteral("BIOS"));
    QCOMPARE(wiz.vcpuMax(), 1);
    QCOMPARE(wiz.vcpu(), 1);
    QCOMPARE(wiz.memoryMaxMiB(), 1024);
    QCOMPARE(wiz.memoryMiB(), 512);
    QVERIFY(wiz.osHint().contains(QStringLiteral("BIOS")));
    wiz.setVcpu(4);
    QCOMPARE(wiz.vcpu(), 1);
    wiz.setMemoryMiB(4096);
    QCOMPARE(wiz.memoryMiB(), 1024);
    wiz.setDiskGiB(200);

    wiz.next();   // 0 -> 1
    wiz.setIsoLater(true);
    wiz.next();   // -> 2
    wiz.next();   // -> 3
    wiz.setName(QStringLiteral("win98-vm"));
    wiz.next();   // step3 通过（空间足够）→ 4
    QCOMPARE(wiz.step(), 4);
    wiz.next();   // step4 wizardlogic 校验：Win98 磁盘 > 128 GiB
    QCOMPARE(wiz.step(), 4);
    QVERIFY(wiz.errorText().contains(QStringLiteral("128 GiB")));
    wiz.setDiskGiB(100);
    wiz.next();
    QCOMPARE(wiz.step(), 5);

    // 自定义配置保留高级项字段；典型配置默认 qxl。
    wiz.setConfigType(QStringLiteral("custom"));
    QCOMPARE(wiz.configType(), QStringLiteral("custom"));
    wiz.reset();
    QCOMPARE(wiz.configType(), QStringLiteral("typical"));
    QCOMPARE(wiz.startAfterCreate(), true);
}

void TestWizardController::test_firmwareSelection()
{
    LibvirtService libvirt;
    ShellState shell;
    WizardController wiz(&libvirt, nullptr, &shell);
    wiz.setHostOverride(8, 16384);
    libvirt.snapshotReady(makeSnapshot(300));
    wiz.reset();

    const bool ovmf = QFileInfo::exists(QStringLiteral("/usr/share/OVMF/OVMF_CODE_4M.fd"))
                   && QFileInfo::exists(QStringLiteral("/usr/share/OVMF/OVMF_VARS_4M.fd"));

    // Linux/deepin：默认 BIOS，可切换 UEFI（缺 OVMF 时保持 BIOS）。
    QCOMPARE(wiz.firmware(), QStringLiteral("BIOS"));
    QCOMPARE(wiz.firmwareOptions().size(), 2);
    const QVariantMap uefiOption = wiz.firmwareOptions().at(1).toMap();
    QCOMPARE(uefiOption.value(QStringLiteral("value")).toString(), QStringLiteral("UEFI"));
    QCOMPARE(uefiOption.value(QStringLiteral("enabled")).toBool(), ovmf);
    wiz.setFirmware(QStringLiteral("UEFI"));
    QCOMPARE(wiz.firmware(), ovmf ? QStringLiteral("UEFI") : QStringLiteral("BIOS"));
    QVERIFY(wiz.firmwareHint().contains(QStringLiteral("OVMF")));

    // Windows 10 固定 UEFI；Windows 7 固定 BIOS；切换请求必须被忽略。
    wiz.setOs(QStringLiteral("windows10"));
    QCOMPARE(wiz.firmware(), QStringLiteral("UEFI"));
    wiz.setFirmware(QStringLiteral("BIOS"));
    QCOMPARE(wiz.firmware(), QStringLiteral("UEFI"));
    QCOMPARE(wiz.firmwareOptions().size(), 1);

    wiz.setOs(QStringLiteral("windows7"));
    QCOMPARE(wiz.firmware(), QStringLiteral("BIOS"));
    wiz.setFirmware(QStringLiteral("UEFI"));
    QCOMPARE(wiz.firmware(), QStringLiteral("BIOS"));
    QCOMPARE(wiz.firmwareOptions().size(), 1);

    // 切回 Linux 时固件恢复默认 BIOS，摘要随之更新。
    wiz.setOs(QStringLiteral("linux-other"));
    QCOMPARE(wiz.firmware(), QStringLiteral("BIOS"));
    wiz.setName(QStringLiteral("fw-test"));
    QVERIFY(wiz.summaryText().contains(QStringLiteral("固件：BIOS")));
}

void TestWizardController::test_resetAndCancel()
{
    LibvirtService libvirt;
    ShellState shell;
    WizardController wiz(&libvirt, nullptr, &shell);
    wiz.setHostOverride(4, 8192);
    libvirt.snapshotReady(makeSnapshot(100));
    wiz.reset();
    wiz.setName(QStringLiteral("temp-vm"));
    wiz.setFolder(QStringLiteral("work"));
    wiz.setIsoLater(true);
    wiz.setConfigType(QStringLiteral("custom"));
    wiz.next();
    QCOMPARE(wiz.step(), 1);

    QSignalSpy dispatched(&wiz, &WizardController::actionDispatched);
    wiz.cancel();
    QCOMPARE(dispatched.count(), 1);
    QCOMPARE(dispatched.at(0).at(0).toString(), QStringLiteral("cancel"));

    wiz.reset();
    QCOMPARE(wiz.step(), 0);
    QVERIFY(wiz.name().isEmpty());
    QVERIFY(wiz.folder().isEmpty());
    QVERIFY(!wiz.isoLater());
    QCOMPARE(wiz.configType(), QStringLiteral("typical"));
    QVERIFY(wiz.errorText().isEmpty());
    QVERIFY(!wiz.creating());
    QVERIFY(!wiz.progressVisible());
}
QTEST_GUILESS_MAIN(TestWizardController)
#include "test_wizardcontroller.moc"
