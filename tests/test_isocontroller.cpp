// 2.0.0 P4：ISO 镜像库控制器逻辑测试（qml 后端构建）。
// 用临时目录作为扫描根（setScanDirsOverride）+ 注入 poolsReady/snapshotReady/domainDetailReady 等，
// 断言扫描合并/分类筛选/搜索排序/收藏/导入/下载校验/介质门控/清理候选/SHA-256。
#include "base/appconfig.h"
#include "base/libvirtservice.h"
#include "base/libvirttypes.h"
#include "base/vmstate.h"
#include "view/isocontroller.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include <QVariantList>
#include <QVariantMap>

class TestIsoController : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void test_scanFilterSortFav();
    void test_selectionAndSha();
    void test_importAndCleanup();
    void test_downloadValidation();
    void test_mediaTargetsAndInsertEject();
    void test_insertLocalIsoNotAddedToLibrary();
    void test_poolRefreshDoesNotFeedBack();
    void test_scanDirStatusAndWarnings();
    void test_configChangeRescans();
};

static libvirtdata::PoolDetail makeIsoPool(const QString &name, const QStringList &volumes)
{
    libvirtdata::PoolDetail pool;
    pool.name = name;
    pool.path = QStringLiteral("/var/lib/libvirt/iso");
    pool.active = true;
    pool.autostart = true;
    pool.capacityGiB = 100;
    pool.availableGiB = 60;
    for (const QString &v : volumes) {
        libvirtdata::PoolVolumeInfo vol;
        vol.name = v;
        vol.path = QStringLiteral("/var/lib/libvirt/iso/") + v;
        vol.format = QStringLiteral("raw");
        vol.capacityGiB = 5;
        vol.allocationGiB = 5;
        pool.volumes << vol;
    }
    return pool;
}

static libvirtdata::DomainDetail makeDetail(const QString &name, vmstate::PowerState state,
                                            bool withCdrom, const QString &cdromPath)
{
    libvirtdata::DomainDetail detail;
    detail.name = name;
    detail.state = state;
    detail.vcpu = 2;
    detail.memoryMiB = 2048;
    libvirtdata::DiskInfo disk;
    disk.target = QStringLiteral("vda");
    disk.device = QStringLiteral("disk");
    disk.path = QStringLiteral("/var/lib/libvirt/images/") + name + QStringLiteral(".qcow2");
    detail.disks << disk;
    if (withCdrom) {
        libvirtdata::DiskInfo cdrom;
        cdrom.target = QStringLiteral("sda");
        cdrom.bus = QStringLiteral("sata");
        cdrom.device = QStringLiteral("cdrom");
        cdrom.path = cdromPath;
        detail.disks << cdrom;
    }
    return detail;
}

static void writeFile(const QString &path, const QByteArray &content)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(content);
    file.close();
}

static QVariantMap entryByFileName(const QVariantList &list, const QString &name)
{
    for (const QVariant &v : list) {
        const QVariantMap map = v.toMap();
        if (map.value(QStringLiteral("fileName")).toString() == name)
            return map;
    }
    return QVariantMap();
}

static int chipCount(const QVariantList &chips, const QString &key)
{
    for (const QVariant &v : chips) {
        const QVariantMap map = v.toMap();
        if (map.value(QStringLiteral("key")).toString() == key)
            return map.value(QStringLiteral("count")).toInt();
    }
    return -1;
}

void TestIsoController::init()
{
    QSettings settings;
    settings.remove(QStringLiteral("iso/favorites"));
    settings.remove(QStringLiteral("iso/recent"));
    settings.remove(QStringLiteral("iso/extraDirs"));
    settings.remove(QStringLiteral("iso/scanDirsInitialized"));
}

void TestIsoController::test_scanFilterSortFav()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString winPath = dir.filePath(QStringLiteral("Win11_Test.iso"));
    const QString ubuntuPath = dir.filePath(QStringLiteral("ubuntu-24.04.iso"));
    QByteArray big(2048, 'w');
    writeFile(winPath, big);
    writeFile(ubuntuPath, QByteArray("linux-iso"));

    LibvirtService service;
    IsoController ctl(&service);
    ctl.setScanDirsOverride({dir.path()});
    QCOMPARE(ctl.entryCount(), 0);
    QVERIFY(!ctl.loaded());

    service.poolsReady({makeIsoPool(QStringLiteral("isos"), {QStringLiteral("pool-image.iso")})});
    QCOMPARE(ctl.poolNames(), QStringList{QStringLiteral("isos")});
    QCOMPARE(ctl.defaultPool(), QStringLiteral("isos")); // 无配置回退首个池

    QSignalSpy entriesSpy(&ctl, &IsoController::entriesChanged);
    ctl.refresh();
    QVERIFY(ctl.loaded());
    QVERIFY(entriesSpy.count() >= 1);
    QCOMPARE(ctl.entryCount(), 3);
    QCOMPARE(ctl.entries().size(), 3);
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("共 3 个 ISO")));

    const QVariantMap win = entryByFileName(ctl.entries(), QStringLiteral("Win11_Test.iso"));
    const QVariantMap ubuntu = entryByFileName(ctl.entries(), QStringLiteral("ubuntu-24.04.iso"));
    const QVariantMap poolIso = entryByFileName(ctl.entries(), QStringLiteral("pool-image.iso"));
    QVERIFY(!win.isEmpty() && !ubuntu.isEmpty() && !poolIso.isEmpty());
    QCOMPARE(win.value(QStringLiteral("category")).toString(), QStringLiteral("windows"));
    QCOMPARE(ubuntu.value(QStringLiteral("category")).toString(), QStringLiteral("linux"));
    QCOMPARE(poolIso.value(QStringLiteral("category")).toString(), QStringLiteral("other"));
    QCOMPARE(win.value(QStringLiteral("imported")).toBool(), false);
    QCOMPARE(poolIso.value(QStringLiteral("imported")).toBool(), true);
    QCOMPARE(poolIso.value(QStringLiteral("poolName")).toString(), QStringLiteral("isos"));
    QCOMPARE(poolIso.value(QStringLiteral("source")).toString(), QStringLiteral("池内"));
    QVERIFY(!win.value(QStringLiteral("sizeText")).toString().isEmpty());

    // chips 计数
    QCOMPARE(chipCount(ctl.chips(), QStringLiteral("all")), 3);
    QCOMPARE(chipCount(ctl.chips(), QStringLiteral("windows")), 1);
    QCOMPARE(chipCount(ctl.chips(), QStringLiteral("linux")), 1);
    QCOMPARE(chipCount(ctl.chips(), QStringLiteral("favorite")), 0);
    QCOMPARE(chipCount(ctl.chips(), QStringLiteral("recent")), 0);
    QCOMPARE(chipCount(ctl.chips(), QStringLiteral("dir")), 2);
    QCOMPARE(chipCount(ctl.chips(), QStringLiteral("pool:isos")), 1);

    // 筛选
    QCOMPARE(ctl.visibleEntries().size(), 3);
    ctl.setSourceFilter(QStringLiteral("windows"));
    QCOMPARE(ctl.visibleEntries().size(), 1);
    QCOMPARE(ctl.visibleEntries().at(0).toMap().value(QStringLiteral("fileName")).toString(),
             QStringLiteral("Win11_Test.iso"));
    ctl.setSourceFilter(QStringLiteral("linux"));
    QCOMPARE(ctl.visibleEntries().size(), 1);
    QCOMPARE(ctl.visibleEntries().at(0).toMap().value(QStringLiteral("fileName")).toString(),
             QStringLiteral("ubuntu-24.04.iso"));
    ctl.setSourceFilter(QStringLiteral("pool:isos"));
    QCOMPARE(ctl.visibleEntries().size(), 1);
    ctl.setSourceFilter(QStringLiteral("dir"));
    QCOMPARE(ctl.visibleEntries().size(), 2);
    ctl.setSourceFilter(QStringLiteral("unknown"));
    QCOMPARE(ctl.visibleEntries().size(), 0);
    ctl.setSourceFilter(QStringLiteral("all"));

    // 搜索
    ctl.setQuery(QStringLiteral("ubuntu"));
    QCOMPARE(ctl.visibleEntries().size(), 1);
    ctl.setQuery(QStringLiteral("no-such-iso"));
    QCOMPARE(ctl.visibleEntries().size(), 0);
    ctl.setQuery(QString());

    // 排序（名称按 localeAwareCompare：pool-image < ubuntu < Win11）
    ctl.setSortBy(QStringLiteral("name"));
    QCOMPARE(ctl.visibleEntries().last().toMap().value(QStringLiteral("fileName")).toString(),
             QStringLiteral("Win11_Test.iso"));
    ctl.setSortBy(QStringLiteral("size"));
    QCOMPARE(ctl.visibleEntries().at(0).toMap().value(QStringLiteral("fileName")).toString(),
             QStringLiteral("pool-image.iso")); // 5 GiB > 2 KiB > 10 B
    QCOMPARE(ctl.visibleEntries().last().toMap().value(QStringLiteral("fileName")).toString(),
             QStringLiteral("ubuntu-24.04.iso"));
    ctl.setSortBy(QStringLiteral("recent"));

    // 收藏
    ctl.toggleFavorite(ubuntuPath);
    QVERIFY(ctl.favorites().contains(ubuntuPath));
    QVERIFY(QSettings().value(QStringLiteral("iso/favorites")).toStringList()
                .contains(ubuntuPath));
    QCOMPARE(entryByFileName(ctl.entries(), QStringLiteral("ubuntu-24.04.iso"))
                 .value(QStringLiteral("favorite")).toBool(),
             true);
    QCOMPARE(chipCount(ctl.chips(), QStringLiteral("favorite")), 1);
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("已收藏")));
    ctl.toggleFavorite(ubuntuPath);
    QVERIFY(!ctl.favorites().contains(ubuntuPath));
    QCOMPARE(chipCount(ctl.chips(), QStringLiteral("favorite")), 0);
    QVERIFY(ctl.toggleFavorite(QStringLiteral("/no/such.iso")).contains(QStringLiteral("不存在")));
}

void TestIsoController::test_selectionAndSha()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("hash.iso"));
    writeFile(path, QByteArray("abc"));

    LibvirtService service;
    IsoController ctl(&service);
    ctl.setScanDirsOverride({dir.path()});
    ctl.refresh();
    QCOMPARE(ctl.entryCount(), 1);
    // 无选中时自动选中首个条目
    QCOMPARE(ctl.selectedPath(), QFileInfo(path).absoluteFilePath());
    const QVariantMap selected = ctl.selected();
    QCOMPARE(selected.value(QStringLiteral("fileName")).toString(), QStringLiteral("hash.iso"));
    QCOMPARE(selected.value(QStringLiteral("source")).toString(), QStringLiteral("扫描目录"));
    QCOMPARE(selected.value(QStringLiteral("imported")).toBool(), false);
    QCOMPARE(selected.value(QStringLiteral("favorite")).toBool(), false);
    QCOMPARE(selected.value(QStringLiteral("mounted")).toBool(), false);
    QCOMPARE(ctl.sha256State(), QStringLiteral("idle"));

    ctl.computeSha256();
    QTRY_COMPARE(ctl.sha256State(), QStringLiteral("done"));
    QCOMPARE(ctl.sha256(),
             QStringLiteral("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));

    ctl.select(QString());
    QCOMPARE(ctl.selectedPath(), QString());
    QVERIFY(ctl.selected().isEmpty());
    QCOMPARE(ctl.sha256State(), QStringLiteral("idle"));
    QSignalSpy rejectedSpy(&ctl, &IsoController::actionRejected);
    ctl.computeSha256();
    QCOMPARE(rejectedSpy.count(), 1);
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("请先选择")));

    ctl.select(QStringLiteral("/no/such/ghost.iso"));
    QCOMPARE(ctl.selectedPath(), QString());
    ctl.select(QFileInfo(path).absoluteFilePath());
    QCOMPARE(ctl.selectedPath(), QFileInfo(path).absoluteFilePath());
}

void TestIsoController::test_importAndCleanup()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("pool")));
    const QString localPath = dir.filePath(QStringLiteral("local.iso"));
    const QString oldPoolIso = dir.filePath(QStringLiteral("pool/old.iso"));
    writeFile(localPath, QByteArray("local-iso-content"));
    writeFile(oldPoolIso, QByteArray("old-pool-iso"));

    // 用「最近使用」记录把池内卷的使用时间调老（200 天前），用于清理候选判定。
    {
        QSettings settings;
        settings.setValue(QStringLiteral("iso/recent"),
                          QStringList{oldPoolIso + QLatin1Char('\t')
                                      + QString::number(QDateTime::currentDateTime()
                                                            .addDays(-200)
                                                            .toSecsSinceEpoch())});
    }

    LibvirtService service;
    IsoController ctl(&service);
    ctl.setScanDirsOverride({dir.path()});
    libvirtdata::PoolDetail isosPool;
    isosPool.name = QStringLiteral("isos");
    isosPool.path = dir.filePath(QStringLiteral("pool"));
    isosPool.active = true;
    libvirtdata::PoolVolumeInfo vol;
    vol.name = QStringLiteral("old.iso");
    vol.path = oldPoolIso;
    vol.format = QStringLiteral("raw");
    vol.capacityGiB = 1;
    vol.allocationGiB = 1;
    isosPool.volumes << vol;
    libvirtdata::PoolDetail defaultPool;
    defaultPool.name = QStringLiteral("default");
    defaultPool.path = QStringLiteral("/var/lib/libvirt/images");
    defaultPool.active = true;
    service.poolsReady({defaultPool, isosPool});
    ctl.refresh();
    QCOMPARE(ctl.entryCount(), 2);

    QSignalSpy dispatchSpy(&ctl, &IsoController::actionDispatched);
    QSignalSpy rejectedSpy(&ctl, &IsoController::actionRejected);

    // 导入校验
    QVERIFY(ctl.importIso(QString(), QStringLiteral("default")).contains(QStringLiteral("请选择")));
    QVERIFY(ctl.importIso(dir.filePath(QStringLiteral("nope.iso")), QStringLiteral("default"))
                .contains(QStringLiteral("不存在")));
    QVERIFY(ctl.importIso(localPath, QString()).contains(QStringLiteral("请先选择目标存储池")));
    QVERIFY(ctl.importIso(localPath, QStringLiteral("ghost"))
                .contains(QStringLiteral("目标存储池不存在")));
    QVERIFY(ctl.importIso(oldPoolIso, QStringLiteral("isos"))
                .contains(QStringLiteral("已在存储池中")));
    QCOMPARE(dispatchSpy.count(), 0);

    // 合法导入
    QCOMPARE(ctl.importIso(localPath, QStringLiteral("default")), QString());
    QCOMPARE(dispatchSpy.count(), 1);
    QCOMPARE(dispatchSpy.at(0).at(0).toString(), QStringLiteral("importIso"));
    const QVariantList args = dispatchSpy.at(0).at(1).value<QVariantList>();
    QCOMPARE(args.at(0).toString(), QStringLiteral("default"));
    QCOMPARE(args.at(1).toString(), QFileInfo(localPath).absoluteFilePath());
    QVERIFY(ctl.importing());
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("正在导入 ISO")));

    // 导入中重复触发被拒
    QVERIFY(ctl.importIso(localPath, QStringLiteral("default"))
                .contains(QStringLiteral("已有导入任务")));

    service.importProgress(40, QStringLiteral("正在复制 ISO…"));
    QCOMPARE(ctl.importPercent(), 40);
    QCOMPARE(ctl.statusMessage(), QStringLiteral("正在复制 ISO…"));

    service.isoImported(true, QFileInfo(localPath).absoluteFilePath(),
                        QStringLiteral("/var/lib/libvirt/images/local.iso"));
    QVERIFY(!ctl.importing());
    QCOMPARE(ctl.importPercent(), 100);
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("已导入 ISO")));
    const QVariantMap localEntry =
        entryByFileName(ctl.entries(), QStringLiteral("local.iso"));
    QCOMPARE(localEntry.value(QStringLiteral("recent")).toBool(), true);
    QVERIFY(localEntry.value(QStringLiteral("lastUsedText")).toString() != QStringLiteral("-"));
    QCOMPARE(chipCount(ctl.chips(), QStringLiteral("recent")), 2); // old.iso 预置 + local.iso
    QVERIFY(QSettings().value(QStringLiteral("iso/recent")).toStringList()
                .join(QLatin1Char('\n'))
                .contains(QFileInfo(localPath).absoluteFilePath()));

    // 导入失败（非下载路径）：显示失败并拒绝
    const int rejBefore = rejectedSpy.count();
    ctl.importIso(localPath, QStringLiteral("default")); // 再次进入 importing
    service.isoImported(false, QFileInfo(localPath).absoluteFilePath(), QString());
    QVERIFY(!ctl.importing());
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("导入失败")));
    QCOMPARE(rejectedSpy.count(), rejBefore + 1);

    // 清理候选：仅池内且 90 天未使用
    const QVariantList candidates = ctl.cleanupCandidates(90);
    QCOMPARE(candidates.size(), 1);
    QCOMPARE(candidates.at(0).toMap().value(QStringLiteral("poolName")).toString(),
             QStringLiteral("isos"));
    QCOMPARE(candidates.at(0).toMap().value(QStringLiteral("volumeName")).toString(),
             QStringLiteral("old.iso"));
    QVERIFY(candidates.at(0).toMap().value(QStringLiteral("label")).toString()
                .contains(QStringLiteral("old.iso")));
    QCOMPARE(ctl.cleanupCandidates(9999).size(), 0);

    // 删除池内卷
    QVERIFY(ctl.deleteIsoVolume(QStringLiteral("ghost"), QStringLiteral("old.iso"))
                .contains(QStringLiteral("目标存储池不存在")));
    QVERIFY(ctl.deleteIsoVolume(QStringLiteral("isos"), QString())
                .contains(QStringLiteral("请选择")));
    const int dispatchBefore = dispatchSpy.count();
    QCOMPARE(ctl.deleteIsoVolume(QStringLiteral("isos"), QStringLiteral("old.iso")), QString());
    QCOMPARE(dispatchSpy.count(), dispatchBefore + 1);
    QCOMPARE(dispatchSpy.at(dispatchSpy.count() - 1).at(0).toString(),
             QStringLiteral("deleteIsoVolume"));
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("正在删除 ISO 卷")));
    service.operationFinished(true, QStringLiteral("已删除 ISO 卷：old.iso"));
    QCOMPARE(ctl.statusMessage(), QStringLiteral("已删除 ISO 卷：old.iso"));

    // 存储池读取失败
    service.readFailed(QStringLiteral("存储池"), QStringLiteral("拒绝访问"));
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("读取失败")));
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("拒绝访问")));
}

void TestIsoController::test_downloadValidation()
{
    LibvirtService service;
    IsoController ctl(&service);
    QSignalSpy rejectedSpy(&ctl, &IsoController::actionRejected);

    // URL 与 SHA 校验不依赖 aria2
    QVERIFY(ctl.downloadFromUrl(QStringLiteral("ftp://example.com/a.iso"), QString(), QString())
                .contains(QStringLiteral("http:// 或 https://")));
    QVERIFY(ctl.downloadFromUrl(QStringLiteral("https://example.com/a.iso"),
                                QStringLiteral("not-a-sha"), QString())
                .contains(QStringLiteral("SHA-256")));

    // 清空 PATH 模拟缺少 aria2c：应提示安装而非真正起进程
    const QByteArray oldPath = qgetenv("PATH");
    QTemporaryDir emptyDir;
    QVERIFY(emptyDir.isValid());
    qputenv("PATH", emptyDir.path().toUtf8());
    const QString problem =
        ctl.downloadFromUrl(QStringLiteral("https://example.com/a.iso"), QString(), QString());
    qputenv("PATH", oldPath);
    QVERIFY2(problem.contains(QStringLiteral("aria2c")), qPrintable(problem));
    QVERIFY(!ctl.downloading());
    QVERIFY(rejectedSpy.count() >= 3);

    // 未在下载时取消为空操作
    ctl.cancelDownload();
    QVERIFY(!ctl.downloading());
}

void TestIsoController::test_mediaTargetsAndInsertEject()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString isoPath = QFileInfo(dir.filePath(QStringLiteral("install.iso"))).absoluteFilePath();
    writeFile(isoPath, QByteArray("iso"));

    LibvirtService service;
    IsoController ctl(&service);
    ctl.setScanDirsOverride({dir.path()});
    service.poolsReady({makeIsoPool(QStringLiteral("isos"), {})});
    ctl.refresh();
    QCOMPARE(ctl.entryCount(), 1);

    libvirtdata::Snapshot snap;
    libvirtdata::DomainInfo ubuntu;
    ubuntu.name = QStringLiteral("ubuntu");
    ubuntu.state = vmstate::PowerState::Running;
    libvirtdata::DomainInfo win10;
    win10.name = QStringLiteral("win10");
    win10.state = vmstate::PowerState::Shutoff;
    snap.domains << ubuntu << win10;
    service.snapshotReady(snap);
    QCOMPARE(ctl.targets().size(), 2);

    // 详情注入：ubuntu 有光驱且已挂载；win10 无光驱
    service.domainDetailReady(QStringLiteral("ubuntu"),
                              makeDetail(QStringLiteral("ubuntu"), vmstate::PowerState::Running,
                                         true, QStringLiteral("/iso/a.iso")));
    service.domainDetailReady(QStringLiteral("win10"),
                              makeDetail(QStringLiteral("win10"), vmstate::PowerState::Shutoff,
                                         false, QString()));
    QVariantMap ubuntuTarget;
    QVariantMap winTarget;
    for (const QVariant &v : ctl.targets()) {
        const QVariantMap map = v.toMap();
        if (map.value(QStringLiteral("name")).toString() == QStringLiteral("ubuntu"))
            ubuntuTarget = map;
        if (map.value(QStringLiteral("name")).toString() == QStringLiteral("win10"))
            winTarget = map;
    }
    QCOMPARE(ubuntuTarget.value(QStringLiteral("hasCdrom")).toBool(), true);
    QCOMPARE(ubuntuTarget.value(QStringLiteral("canChangeMedia")).toBool(), true);
    QCOMPARE(ubuntuTarget.value(QStringLiteral("stateKey")).toString(), QStringLiteral("running"));
    QCOMPARE(ubuntuTarget.value(QStringLiteral("mountedIso")).toString(),
             QStringLiteral("/iso/a.iso"));
    QCOMPARE(winTarget.value(QStringLiteral("hasCdrom")).toBool(), false);
    QCOMPARE(winTarget.value(QStringLiteral("canChangeMedia")).toBool(), false);

    QSignalSpy dispatchSpy(&ctl, &IsoController::actionDispatched);
    QVERIFY(ctl.insertIso(QStringLiteral("ghost"), isoPath)
                .contains(QStringLiteral("虚拟机不存在")));
    QVERIFY(ctl.insertIso(QStringLiteral("ubuntu"), QStringLiteral("/nope.iso"))
                .contains(QStringLiteral("ISO 不存在")));
    QVERIFY(ctl.insertIso(QStringLiteral("win10"), isoPath)
                .contains(QStringLiteral("没有光驱")));
    QCOMPARE(dispatchSpy.count(), 0);

    QCOMPARE(ctl.insertIso(QStringLiteral("ubuntu"), isoPath), QString());
    QCOMPARE(dispatchSpy.count(), 1);
    QCOMPARE(dispatchSpy.at(0).at(0).toString(), QStringLiteral("changeMedia"));
    const QVariantList args = dispatchSpy.at(0).at(1).value<QVariantList>();
    QCOMPARE(args.at(0).toString(), QStringLiteral("ubuntu"));
    QCOMPARE(args.at(1).toString(), isoPath);
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("插入到")));
    QCOMPARE(ctl.mountedDomain(isoPath), QStringLiteral("ubuntu"));
    const QVariantMap entry = entryByFileName(ctl.entries(), QStringLiteral("install.iso"));
    QCOMPARE(entry.value(QStringLiteral("mounted")).toBool(), true);
    QCOMPARE(entry.value(QStringLiteral("mountedIn")).toString(), QStringLiteral("ubuntu"));
    QVERIFY(entry.value(QStringLiteral("recent")).toBool());

    // 目标列表里的挂载路径同步
    for (const QVariant &v : ctl.targets()) {
        const QVariantMap map = v.toMap();
        if (map.value(QStringLiteral("name")).toString() == QStringLiteral("ubuntu"))
            QCOMPARE(map.value(QStringLiteral("mountedIso")).toString(), isoPath);
    }

    // 候选（isocontrol::collectIsoCandidates/filterIsoCandidates）
    QCOMPARE(ctl.mediaCandidates(QStringLiteral("install")).size(), 1);
    QCOMPARE(ctl.mediaCandidates(QStringLiteral("install")).at(0).toMap()
                 .value(QStringLiteral("fileName")).toString(),
             QStringLiteral("install.iso"));
    QVERIFY(ctl.mediaCandidates(QString()).size() >= 1);
    QCOMPARE(ctl.mediaCandidates(QStringLiteral("no-such")).size(), 0);

    // 弹出光驱
    QVERIFY(ctl.ejectIso(QStringLiteral("win10")).contains(QStringLiteral("没有光驱")));
    QCOMPARE(ctl.ejectIso(QStringLiteral("ubuntu")), QString());
    QCOMPARE(dispatchSpy.count(), 2);
    QCOMPARE(dispatchSpy.at(1).at(0).toString(), QStringLiteral("ejectMedia"));
    QCOMPARE(dispatchSpy.at(1).at(1).value<QVariantList>().at(0).toString(),
             QStringLiteral("ubuntu"));
    QCOMPARE(ctl.mountedDomain(isoPath), QString());
    QCOMPARE(entryByFileName(ctl.entries(), QStringLiteral("install.iso"))
                 .value(QStringLiteral("mounted")).toBool(),
             false);
    QVERIFY(ctl.ejectIso(QStringLiteral("ghost")).contains(QStringLiteral("虚拟机不存在")));

    // 刷新目标仅请求详情（不启动 worker，安全）
    ctl.refreshTargets();
}

void TestIsoController::test_insertLocalIsoNotAddedToLibrary()
{
    QTemporaryDir scanDir;
    QTemporaryDir localDir;
    QVERIFY(scanDir.isValid() && localDir.isValid());
    const QString libraryIso = scanDir.filePath(QStringLiteral("library.iso"));
    const QString localIso = QFileInfo(localDir.filePath(QStringLiteral("local-only.iso"))).absoluteFilePath();
    writeFile(libraryIso, QByteArray("library"));
    writeFile(localIso, QByteArray("local"));

    LibvirtService service;
    IsoController ctl(&service);
    ctl.setScanDirsOverride({scanDir.path()});
    service.poolsReady({makeIsoPool(QStringLiteral("isos"), {})});
    ctl.refresh();
    QCOMPARE(ctl.entryCount(), 1);

    libvirtdata::Snapshot snap;
    libvirtdata::DomainInfo vm;
    vm.name = QStringLiteral("ubuntu");
    vm.state = vmstate::PowerState::Shutoff;
    snap.domains << vm;
    service.snapshotReady(snap);
    service.domainDetailReady(QStringLiteral("ubuntu"),
                              makeDetail(QStringLiteral("ubuntu"), vmstate::PowerState::Shutoff,
                                         true, QString()));

    // 本地文件插入后只挂载使用，不进入 ISO 库，也不记录最近使用。
    QCOMPARE(ctl.insertIso(QStringLiteral("ubuntu"), localIso), QString());
    QCOMPARE(ctl.entryCount(), 1);
    QVERIFY(entryByFileName(ctl.entries(), QStringLiteral("local-only.iso")).isEmpty());
    QVERIFY(!ctl.favorites().contains(localIso));
    QCOMPARE(ctl.mountedDomain(localIso), QStringLiteral("ubuntu"));

    const QString recent = QSettings().value(QStringLiteral("iso/recent")).toString();
    QVERIFY(!recent.contains(localIso));

    // 拖入校验：仅接受本地 .iso 文件。
    const QVariantMap ok = ctl.inspectIsoDrop(
        {QUrl::fromLocalFile(localIso).toString()});
    QCOMPARE(ok.value(QStringLiteral("ok")).toBool(), true);
    QCOMPARE(ok.value(QStringLiteral("path")).toString(), localIso);
    const QString txt = localDir.filePath(QStringLiteral("note.txt"));
    writeFile(txt, QByteArray("x"));
    QCOMPARE(ctl.inspectIsoDrop({QUrl::fromLocalFile(txt).toString()})
                 .value(QStringLiteral("ok")).toBool(),
             false);
}

void TestIsoController::test_poolRefreshDoesNotFeedBack()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFile(dir.filePath(QStringLiteral("image.iso")), QByteArray("iso"));

    LibvirtService service;
    IsoController ctl(&service);
    ctl.setScanDirsOverride({dir.path()});
    const libvirtdata::PoolDetail pool =
        makeIsoPool(QStringLiteral("isos"), {QStringLiteral("pool-image.iso")});
    service.poolsReady({pool});

    QSignalSpy poolsSpy(&ctl, &IsoController::poolsChanged);
    QSignalSpy entriesSpy(&ctl, &IsoController::entriesChanged);
    ctl.refresh();
    const int entriesAfterRefresh = entriesSpy.count();
    QVERIFY(entriesAfterRefresh >= 1);

    // 重复池数据不应再次扫描/发信号，否则 refreshInternal/poolsReady 会自触发循环。
    service.poolsReady({pool});
    QCOMPARE(poolsSpy.count(), 0);
    QCOMPARE(entriesSpy.count(), entriesAfterRefresh);

    // 池内容真正变化时仍应刷新一次。
    service.poolsReady({makeIsoPool(QStringLiteral("isos"),
                                    {QStringLiteral("pool-image.iso"),
                                     QStringLiteral("second.iso")})});
    QCOMPARE(poolsSpy.count(), 1);
    QCOMPARE(entriesSpy.count(), entriesAfterRefresh + 1);
}

void TestIsoController::test_scanDirStatusAndWarnings()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFile(dir.filePath(QStringLiteral("a.iso")), QByteArray("a"));
    writeFile(dir.filePath(QStringLiteral("b.iso")), QByteArray("b"));
    writeFile(dir.filePath(QStringLiteral("note.txt")), QByteArray("not iso"));
    const QString missingDir = dir.filePath(QStringLiteral("no-such-dir"));

    LibvirtService service;
    IsoController ctl(&service);
    ctl.setScanDirsOverride({dir.path(), missingDir});
    QSignalSpy statusSpy(&ctl, &IsoController::scanDirStatusChanged);
    ctl.refresh();
    QVERIFY(statusSpy.count() >= 1);

    const QVariantList status = ctl.scanDirStatus();
    QCOMPARE(status.size(), 2);
    const QVariantMap first = status.at(0).toMap();
    QCOMPARE(first.value(QStringLiteral("path")).toString(), dir.path());
    QCOMPARE(first.value(QStringLiteral("exists")).toBool(), true);
    QCOMPARE(first.value(QStringLiteral("isoCount")).toInt(), 2);
    const QVariantMap second = status.at(1).toMap();
    QCOMPARE(second.value(QStringLiteral("path")).toString(), missingDir);
    QCOMPARE(second.value(QStringLiteral("exists")).toBool(), false);
    QCOMPARE(second.value(QStringLiteral("isoCount")).toInt(), 0);
    // 缺失目录仍以警告形式进入 statusMessage，但不再影响正常目录的扫描计数。
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("目录不存在")));
    QCOMPARE(ctl.entryCount(), 2);
}

void TestIsoController::test_configChangeRescans()
{
    AppConfig config;
    if (!config.available())
        QSKIP("DConfig meta unavailable in this environment");
    const QStringList origDirs = config.isoScanDirs();
    QSettings settings;
    const bool hadMarker = settings.contains(QStringLiteral("iso/scanDirsInitialized"));
    const bool origMarker = settings.value(QStringLiteral("iso/scanDirsInitialized"), false).toBool();
    settings.remove(QStringLiteral("iso/scanDirsInitialized"));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFile(dir.filePath(QStringLiteral("only.iso")), QByteArray("iso"));

    LibvirtService service;
    IsoController ctl(&service, &config);
    QSignalSpy statusSpy(&ctl, &IsoController::scanDirStatusChanged);
    QVERIFY(config.setIsoScanDirs({dir.path()}));
    // 配置变更即时触发重新扫描（无需手动刷新）：状态与条目同步到新目录。
    QTRY_VERIFY(statusSpy.count() >= 1);
    QTRY_COMPARE(ctl.entryCount(), 1);
    QCOMPARE(ctl.scanDirStatus().size(), 1);
    const QVariantMap row = ctl.scanDirStatus().at(0).toMap();
    QCOMPARE(row.value(QStringLiteral("path")).toString(), dir.path());
    QCOMPARE(row.value(QStringLiteral("isoCount")).toInt(), 1);

    QVERIFY(config.setIsoScanDirs(origDirs));
    if (hadMarker)
        settings.setValue(QStringLiteral("iso/scanDirsInitialized"), origMarker);
    else
        settings.remove(QStringLiteral("iso/scanDirsInitialized"));
    settings.sync();
}

QTEST_GUILESS_MAIN(TestIsoController)
#include "test_isocontroller.moc"
