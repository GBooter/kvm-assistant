// 2.0.0 P4：存储池控制器逻辑测试（qml 后端构建）。
// 不启动 LibvirtWorker：直接向 LibvirtService 注入 poolsReady/operationFinished/readFailed，
// 断言池列表/选中/卷表/新建校验/删除阻止/默认池/收藏持久化。
#include "base/libvirtservice.h"
#include "base/libvirttypes.h"
#include "view/storagecontroller.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <QVariantList>
#include <QVariantMap>

class TestStorageController : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void test_poolsAndSelection();
    void test_createAndDeletePool();
    void test_defaultAndFavorites();
    void test_poolsUpdateSelection();
    void test_directoryHelpers();
    void test_ensurePoolReady();
};

static libvirtdata::PoolVolumeInfo makeVolume(const QString &name, const QString &format,
                                              qint64 capacityGiB,
                                              const QStringList &usedBy)
{
    libvirtdata::PoolVolumeInfo volume;
    volume.name = name;
    volume.format = format;
    volume.capacityGiB = capacityGiB;
    volume.allocationGiB = capacityGiB;
    volume.path = QStringLiteral("/pools/") + name;
    volume.usedBy = usedBy;
    return volume;
}

static libvirtdata::PoolDetail makePool(const QString &name, const QString &path, bool active,
                                        qint64 capacityGiB, qint64 availableGiB,
                                        const QVector<libvirtdata::PoolVolumeInfo> &volumes)
{
    libvirtdata::PoolDetail pool;
    pool.name = name;
    pool.path = path;
    pool.active = active;
    pool.autostart = true;
    pool.capacityGiB = capacityGiB;
    pool.availableGiB = availableGiB;
    pool.volumes = volumes;
    return pool;
}

static QVector<libvirtdata::PoolDetail> samplePools()
{
    QVector<libvirtdata::PoolDetail> pools;
    pools << makePool(QStringLiteral("default"), QStringLiteral("/var/lib/libvirt/images"), true,
                      200, 140,
                      {makeVolume(QStringLiteral("ubuntu.qcow2"), QStringLiteral("qcow2"), 60,
                                  {QStringLiteral("ubuntu")}),
                       makeVolume(QStringLiteral("win11.qcow2"), QStringLiteral("qcow2"), 60, {})});
    pools << makePool(QStringLiteral("isos"), QStringLiteral("/var/lib/libvirt/iso"), true, 50, 25,
                      {makeVolume(QStringLiteral("ubuntu.iso"), QStringLiteral("raw"), 5, {})});
    return pools;
}

static QVariantMap findByName(const QVariantList &list, const QString &name)
{
    for (const QVariant &v : list) {
        const QVariantMap map = v.toMap();
        if (map.value(QStringLiteral("name")).toString() == name)
            return map;
    }
    return QVariantMap();
}

void TestStorageController::init()
{
    QSettings settings;
    settings.remove(QStringLiteral("storage/favoritePools"));
}

void TestStorageController::test_poolsAndSelection()
{
    LibvirtService service;
    StorageController ctl(&service);
    QCOMPARE(ctl.poolCount(), 0);
    QVERIFY(!ctl.loaded());
    QVERIFY(ctl.pools().isEmpty());
    QVERIFY(ctl.selected().isEmpty());

    QSignalSpy poolsSpy(&ctl, &StorageController::poolsChanged);
    QSignalSpy selectedSpy(&ctl, &StorageController::selectedChanged);
    service.poolsReady(samplePools());

    QVERIFY(ctl.loaded());
    QCOMPARE(ctl.poolCount(), 2);
    QVERIFY(poolsSpy.count() >= 1);
    QVERIFY(selectedSpy.count() >= 1);
    QCOMPARE(ctl.defaultPool(), QStringLiteral("default"));
    QCOMPARE(ctl.selectedName(), QStringLiteral("default"));

    const QVariantMap def = findByName(ctl.pools(), QStringLiteral("default"));
    QCOMPARE(def.value(QStringLiteral("path")).toString(),
             QStringLiteral("/var/lib/libvirt/images"));
    QCOMPARE(def.value(QStringLiteral("active")).toBool(), true);
    QCOMPARE(def.value(QStringLiteral("capacityGiB")).toLongLong(), 200);
    QCOMPARE(def.value(QStringLiteral("availableGiB")).toLongLong(), 140);
    QCOMPARE(def.value(QStringLiteral("usedGiB")).toLongLong(), 60);
    QCOMPARE(def.value(QStringLiteral("usagePercent")).toInt(), 30);
    QCOMPARE(def.value(QStringLiteral("volumeCount")).toInt(), 2);
    QCOMPARE(def.value(QStringLiteral("referencedCount")).toInt(), 1);
    QCOMPARE(def.value(QStringLiteral("isDefault")).toBool(), true);
    QCOMPARE(def.value(QStringLiteral("favorite")).toBool(), false);
    QVERIFY(def.value(QStringLiteral("usageSummary")).toString().contains(QStringLiteral("140 GiB")));

    QCOMPARE(ctl.selected().value(QStringLiteral("name")).toString(), QStringLiteral("default"));
    QCOMPARE(ctl.volumes().size(), 2);
    const QVariantMap vol0 = ctl.volumes().at(0).toMap();
    QCOMPARE(vol0.value(QStringLiteral("name")).toString(), QStringLiteral("ubuntu.qcow2"));
    QCOMPARE(vol0.value(QStringLiteral("referenced")).toBool(), true);
    QCOMPARE(vol0.value(QStringLiteral("usedBy")).toStringList(),
             QStringList{QStringLiteral("ubuntu")});
    QCOMPARE(ctl.volumes().at(1).toMap().value(QStringLiteral("referenced")).toBool(), false);

    // 切换选中；不存在的池忽略。
    ctl.select(QStringLiteral("isos"));
    QCOMPARE(ctl.selectedName(), QStringLiteral("isos"));
    QCOMPARE(ctl.selected().value(QStringLiteral("name")).toString(), QStringLiteral("isos"));
    QCOMPARE(ctl.volumes().size(), 1);
    // 默认池仍是 default（isDefault 只标记默认池）。
    QCOMPARE(findByName(ctl.pools(), QStringLiteral("isos"))
                 .value(QStringLiteral("isDefault")).toBool(),
             false);

    ctl.select(QStringLiteral("ghost"));
    QCOMPARE(ctl.selectedName(), QStringLiteral("isos"));
    ctl.setSelectedName(QStringLiteral("default"));
    QCOMPARE(ctl.selectedName(), QStringLiteral("default"));
}

void TestStorageController::test_createAndDeletePool()
{
    LibvirtService service;
    StorageController ctl(&service);
    service.poolsReady(samplePools());
    ctl.refresh();
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("正在读取存储池")));

    QSignalSpy dispatchSpy(&ctl, &StorageController::actionDispatched);
    QSignalSpy rejectedSpy(&ctl, &StorageController::actionRejected);

    // 新建校验（poolpolicy）
    QCOMPARE(ctl.createPool(QStringLiteral(""), QStringLiteral("/srv/data")),
             QStringLiteral("存储池名称不能为空"));
    QCOMPARE(rejectedSpy.count(), 1);
    QVERIFY(ctl.createPool(QStringLiteral("default"), QStringLiteral("/srv/data"))
                .contains(QStringLiteral("已存在")));
    QVERIFY(ctl.createPool(QStringLiteral("data"), QStringLiteral("relative/path"))
                .contains(QStringLiteral("绝对路径")));
    QVERIFY(ctl.createPool(QStringLiteral("data"), QStringLiteral("/var/lib/libvirt/images"))
                .contains(QStringLiteral("已有存储池使用该目录")));
    QCOMPARE(dispatchSpy.count(), 0);

    // 合法新建 → 下发 + 状态
    QCOMPARE(ctl.createPool(QStringLiteral("  data  "), QStringLiteral(" /srv/data ")),
             QString());
    QCOMPARE(dispatchSpy.count(), 1);
    QCOMPARE(dispatchSpy.at(0).at(0).toString(), QStringLiteral("createPool"));
    QVariantList args = dispatchSpy.at(0).at(1).value<QVariantList>();
    QCOMPARE(args.size(), 2);
    QCOMPARE(args.at(0).toString(), QStringLiteral("data"));
    QCOMPARE(args.at(1).toString(), QStringLiteral("/srv/data"));
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("正在创建存储池：data")));

    // 结果回执（operationFinished 仅处理本控制器发起的操作）
    const int rejectedBefore = rejectedSpy.count();
    service.operationFinished(true, QStringLiteral("已创建存储池：data"));
    QCOMPARE(ctl.statusMessage(), QStringLiteral("已创建存储池：data"));
    QCOMPARE(rejectedSpy.count(), rejectedBefore);

    // 删除阻止：被虚拟机引用
    QVERIFY(ctl.deleteBlocker(QStringLiteral("default")).contains(QStringLiteral("仍被虚拟机引用")));
    QVERIFY(ctl.deleteBlocker(QStringLiteral("default")).contains(QStringLiteral("ubuntu.qcow2")));
    QVERIFY(ctl.deleteBlocker(QStringLiteral("isos")).isEmpty());
    QVERIFY(ctl.deletePool(QStringLiteral("default")).contains(QStringLiteral("仍被虚拟机引用")));
    QCOMPARE(dispatchSpy.count(), 1);
    QCOMPARE(rejectedSpy.count(), rejectedBefore + 1);

    QVERIFY(ctl.deleteConfirmText(QStringLiteral("isos")).contains(QStringLiteral("isos")));
    QVERIFY(ctl.deleteConfirmText(QStringLiteral("isos")).contains(QStringLiteral("不删除")));

    QCOMPARE(ctl.deletePool(QStringLiteral("isos")), QString());
    QCOMPARE(dispatchSpy.count(), 2);
    QCOMPARE(dispatchSpy.at(1).at(0).toString(), QStringLiteral("deletePool"));
    QCOMPARE(dispatchSpy.at(1).at(1).value<QVariantList>().at(0).toString(),
             QStringLiteral("isos"));
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("正在删除存储池：isos")));

    // 删除失败回执
    service.operationFinished(false, QStringLiteral("Internal error: permission denied"));
    QVERIFY(!ctl.statusMessage().isEmpty());
    QCOMPARE(rejectedSpy.count(), rejectedBefore + 2);
    QVERIFY(ctl.deletePool(QStringLiteral("ghost")).contains(QStringLiteral("不存在")));

    // 非本控制器操作的回执不影响状态
    const QString keep = ctl.statusMessage();
    service.operationFinished(true, QStringLiteral("已启动虚拟机：ubuntu"));
    QCOMPARE(ctl.statusMessage(), keep);
}

void TestStorageController::test_defaultAndFavorites()
{
    LibvirtService service;
    StorageController ctl(&service);
    service.poolsReady(samplePools());
    QSignalSpy dispatchSpy(&ctl, &StorageController::actionDispatched);
    QSignalSpy rejectedSpy(&ctl, &StorageController::actionRejected);

    // 收藏（QSettings 持久化）
    ctl.toggleFavorite(QStringLiteral("default"));
    QVERIFY(ctl.favorites().contains(QStringLiteral("default")));
    QVERIFY(QSettings().value(QStringLiteral("storage/favoritePools")).toStringList()
                .contains(QStringLiteral("default")));
    QCOMPARE(findByName(ctl.pools(), QStringLiteral("default"))
                 .value(QStringLiteral("favorite")).toBool(),
             true);
    ctl.toggleFavorite(QStringLiteral("default"));
    QVERIFY(!ctl.favorites().contains(QStringLiteral("default")));
    QVERIFY(!QSettings().value(QStringLiteral("storage/favoritePools")).toStringList()
                 .contains(QStringLiteral("default")));
    ctl.toggleFavorite(QStringLiteral("ghost"));
    QVERIFY(rejectedSpy.count() >= 1);

    // 设为默认池
    QCOMPARE(ctl.setDefaultPool(QStringLiteral("isos")), QString());
    QCOMPARE(ctl.defaultPool(), QStringLiteral("isos"));
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("设为默认池")));
    QCOMPARE(dispatchSpy.at(0).at(0).toString(), QStringLiteral("setDefaultPool"));
    QCOMPARE(findByName(ctl.pools(), QStringLiteral("isos"))
                 .value(QStringLiteral("isDefault")).toBool(),
             true);
    QVERIFY(ctl.setDefaultPool(QStringLiteral("ghost")).contains(QStringLiteral("不存在")));
    QCOMPARE(ctl.defaultPool(), QStringLiteral("isos"));

    // 读取失败
    service.readFailed(QStringLiteral("存储池"), QStringLiteral("拒绝访问"));
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("读取失败")));
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("拒绝访问")));
    const QString keep = ctl.statusMessage();
    service.readFailed(QStringLiteral("ubuntu"), QStringLiteral("other"));
    QCOMPARE(ctl.statusMessage(), keep);
}

void TestStorageController::test_poolsUpdateSelection()
{
    LibvirtService service;
    StorageController ctl(&service);
    service.poolsReady(samplePools());
    ctl.select(QStringLiteral("isos"));

    // 池列表刷新后选中项消失 → 回退到首个池
    QVector<libvirtdata::PoolDetail> onlyDefault;
    onlyDefault << samplePools().at(0);
    service.poolsReady(onlyDefault);
    QCOMPARE(ctl.poolCount(), 1);
    QCOMPARE(ctl.selectedName(), QStringLiteral("default"));

    // 空列表 → 清空选中/默认池
    service.poolsReady(QVector<libvirtdata::PoolDetail>());
    QCOMPARE(ctl.poolCount(), 0);
    QCOMPARE(ctl.selectedName(), QString());
    QVERIFY(ctl.selected().isEmpty());
    QCOMPARE(ctl.defaultPool(), QString());
}

void TestStorageController::test_directoryHelpers()
{
    LibvirtService service;
    StorageController ctl(&service);
    service.poolsReady(samplePools());

    QCOMPARE(ctl.poolNameError(QString()), QStringLiteral("存储池名称不能为空"));
    QVERIFY(ctl.poolNameError(QStringLiteral("default")).contains(QStringLiteral("已存在")));
    QCOMPARE(ctl.poolPathError(QString()), QStringLiteral("存储目录不能为空"));
    QVERIFY(ctl.poolPathError(QStringLiteral("relative/path")).contains(QStringLiteral("绝对路径")));
    QVERIFY(ctl.poolPathError(QStringLiteral("/var/lib/libvirt/images/"))
                .contains(QStringLiteral("已有存储池使用该目录")));
    QCOMPARE(ctl.poolPathError(QStringLiteral("/srv/new-pool")), QString());

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QVariantMap info = ctl.directoryInfo(dir.path());
    QVERIFY(info.value(QStringLiteral("exists")).toBool());
    QVERIFY(info.value(QStringLiteral("isDir")).toBool());
    QVERIFY(info.value(QStringLiteral("writable")).toBool());
    QVERIFY(info.value(QStringLiteral("readable")).toBool());
    QVERIFY(!info.value(QStringLiteral("freeText")).toString().isEmpty());
    QCOMPARE(info.value(QStringLiteral("path")).toString(), QDir::cleanPath(dir.path()));

    const QVariantMap missingInfo = ctl.directoryInfo(dir.filePath(QStringLiteral("child-pool")));
    QVERIFY(!missingInfo.value(QStringLiteral("exists")).toBool());
    QVERIFY(missingInfo.value(QStringLiteral("writable")).toBool());
    QVERIFY(missingInfo.value(QStringLiteral("absolute")).toBool());
    QVERIFY(ctl.homeDirectory().startsWith(QLatin1Char('/')));
}

void TestStorageController::test_ensurePoolReady()
{
    LibvirtService service;
    StorageController ctl(&service);
    QVector<libvirtdata::PoolDetail> pools = samplePools();
    pools[1].active = false;
    pools[1].autostart = false;
    service.poolsReady(pools);
    ctl.select(QStringLiteral("isos"));
    QSignalSpy dispatchSpy(&ctl, &StorageController::actionDispatched);
    QSignalSpy rejectedSpy(&ctl, &StorageController::actionRejected);

    QVERIFY(ctl.ensurePoolReady(QStringLiteral("ghost")).contains(QStringLiteral("不存在")));
    QCOMPARE(dispatchSpy.count(), 0);
    QCOMPARE(rejectedSpy.count(), 1);

    // 停用且未自启 → 一步启动并设为自启。
    QCOMPARE(ctl.ensurePoolReady(QStringLiteral("isos")), QString());
    QCOMPARE(dispatchSpy.count(), 1);
    QCOMPARE(dispatchSpy.at(0).at(0).toString(), QStringLiteral("ensurePoolReady"));
    QCOMPARE(dispatchSpy.at(0).at(1).value<QVariantList>().at(0).toString(),
             QStringLiteral("isos"));
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("正在启动存储池并设为开机自启")));
    service.operationFinished(true, QStringLiteral("存储池已启动并设为开机自启：isos"));
    QCOMPARE(ctl.statusMessage(), QStringLiteral("存储池已启动并设为开机自启：isos"));

    // 活动但未自启 → 仅设置开机自启。
    pools[0].active = true;
    pools[0].autostart = false;
    service.poolsReady(pools);
    ctl.select(QStringLiteral("default"));
    dispatchSpy.clear();
    QCOMPARE(ctl.ensurePoolReady(QStringLiteral("default")), QString());
    QCOMPARE(dispatchSpy.count(), 1);
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("设为开机自启")));
    service.operationFinished(true, QStringLiteral("存储池已启动并设为开机自启：default"));

    // 已活动且已自启 → 不下发写操作。
    pools[0].autostart = true;
    service.poolsReady(pools);
    dispatchSpy.clear();
    QCOMPARE(ctl.ensurePoolReady(QStringLiteral("default")), QString());
    QCOMPARE(dispatchSpy.count(), 0);
    QVERIFY(ctl.statusMessage().contains(QStringLiteral("已处于活动状态")));
}

QTEST_GUILESS_MAIN(TestStorageController)
#include "test_storagecontroller.moc"
