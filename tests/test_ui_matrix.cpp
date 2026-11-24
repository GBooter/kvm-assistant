#include "base/libvirtservice.h"
#include "ui/mainwindow.h"
#include "ui/vmdetailpage.h"

#include <DApplication>
#include <DGuiApplicationHelper>

#include <QDateTime>
#include <QDir>
#include <QPixmap>
#include <QStackedWidget>

#include <cstdio>

DWIDGET_USE_NAMESPACE

static int failures = 0;
static int checks = 0;
static QString outputDir;

static void check(bool ok, const char *what)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what);
    }
}

static void saveShot(const QPixmap &pixmap, const QString &name)
{
    if (outputDir.isEmpty() || pixmap.isNull())
        return;
    pixmap.save(outputDir + QLatin1Char('/') + name);
}

static libvirtdata::DomainDetail sampleDetail()
{
    libvirtdata::DomainDetail detail;
    detail.name = QStringLiteral("m4-test-ui");
    detail.uuid = QStringLiteral("11111111-1111-1111-1111-111111111111");
    detail.state = vmstate::PowerState::Shutoff;
    detail.vcpu = 2;
    detail.memoryMiB = 2048;
    detail.videoModel = QStringLiteral("qxl");
    detail.spice = true;
    detail.spiceListen = QStringLiteral("127.0.0.1");
    detail.spicePort = 5900;
    detail.bootOrder = {QStringLiteral("hd"), QStringLiteral("cdrom")};
    detail.note = QStringLiteral("M4 冒烟");

    libvirtdata::DiskInfo disk;
    disk.target = QStringLiteral("vda");
    disk.bus = QStringLiteral("virtio");
    disk.device = QStringLiteral("disk");
    disk.format = QStringLiteral("qcow2");
    disk.path = QStringLiteral("/tmp/m4-test.qcow2");
    disk.capacityGiB = 32;
    disk.allocationGiB = 2;
    disk.discard = true;
    detail.disks << disk;

    libvirtdata::NicInfo nic;
    nic.mac = QStringLiteral("52:54:00:aa:bb:cc");
    nic.model = QStringLiteral("virtio");
    nic.type = QStringLiteral("network");
    nic.source = QStringLiteral("default");
    detail.nics << nic;
    return detail;
}

int main(int argc, char *argv[])
{
    DApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kvm-assistant"));
    app.setOrganizationName(QStringLiteral("kvmassistant"));

    outputDir = qEnvironmentVariable("M4_SCREENSHOT_DIR");
    if (!outputDir.isEmpty())
        QDir().mkpath(outputDir);

    const QString scale = qEnvironmentVariable("QT_SCALE_FACTOR", QStringLiteral("1"));

    MainWindow window;
    window.resize(960, 640);
    window.show();
    app.processEvents();

    check(window.minimumWidth() == 960 && window.minimumHeight() == 640,
          "main window minimum size 960x640");
    auto *mainStack = window.findChild<QStackedWidget *>();
    check(mainStack && mainStack->count() == 3, "main window three pages");

    const auto applyTheme = [&](DGuiApplicationHelper::ColorType type) {
        DGuiApplicationHelper::instance()->setPaletteType(type);
        app.processEvents();
        window.repaint();
        app.processEvents();
    };
    applyTheme(DGuiApplicationHelper::LightType);
    const QPixmap light = window.grab();
    check(!light.isNull() && light.width() > 0, "light theme grab ok");

    applyTheme(DGuiApplicationHelper::DarkType);
    const QPixmap dark = window.grab();
    check(!dark.isNull() && dark.width() > 0, "dark theme grab ok");
    // 离屏平台不重绘主题调色板；此处仅保留几何/构造截图，亮暗视觉以 M0 真机截图为准。
    saveShot(dark, QStringLiteral("M4_main_scale%1.png").arg(scale));

    LibvirtService service;
    VmDetailPage page(QStringLiteral("m4-test-ui"), &service);
    page.resize(900, 620);
    page.setDetail(QStringLiteral("m4-test-ui"), sampleDetail());

    QVector<libvirtdata::SnapshotInfo> snapshots;
    libvirtdata::SnapshotInfo snapshot;
    snapshot.name = QStringLiteral("s1");
    snapshot.description = QStringLiteral("M4 冒烟");
    snapshot.current = true;
    snapshots << snapshot;
    page.setSnapshots(QStringLiteral("m4-test-ui"), snapshots);

    libvirtdata::PoolDetail pool;
    pool.name = QStringLiteral("default");
    pool.path = QStringLiteral("/var/lib/libvirt/images");
    pool.availableGiB = 100;
    pool.capacityGiB = 200;
    page.setPools({pool});

    page.show();
    app.processEvents();

    auto *tabs = page.findChild<QStackedWidget *>();
    check(tabs && tabs->count() == 6, "detail six tabs");
    check(page.sizeHint().width() > 0 && page.sizeHint().height() > 0,
          "detail size hint positive");
    check(qApp->devicePixelRatio() > 0, "device pixel ratio positive");

    const QPixmap detail = page.grab();
    check(!detail.isNull() && detail.width() > 0, "detail grab ok");
    saveShot(detail, QStringLiteral("M4_detail_scale%1.png").arg(scale));

    std::printf("%s: ui-matrix %d checks, %d failures (scale=%s, dpr=%.2f, "
                "main=%dx%d, detail=%dx%d)\n",
                failures ? "FAIL" : "PASS", checks, failures, qPrintable(scale),
                qApp->devicePixelRatio(), light.width(), light.height(), detail.width(),
                detail.height());
    return failures ? 1 : 0;
}
