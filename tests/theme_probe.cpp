// 真机亮暗主题复核探针（不进 ctest 默认套件）。
// 目的：在真实 X11 + DApplication 下，用 DGuiApplicationHelper::setPaletteType()
// 真正重绘 DTK 调色板，抓取 P0-P2 改动最多的两个页面，验证亮/暗两态无破损。
// 用法：DISPLAY=:0 ./build/tests/kvm-assistant-theme-probe <输出目录>

#include "base/libvirtservice.h"
#include "base/vmstate.h"
#include "ui/vmdetailpage.h"
#include "ui/vmlistmodel.h"
#include "ui/vmlistpage.h"

#include <DApplication>
#include <DGuiApplicationHelper>

#include <QDir>
#include <QFileSystemWatcher>
#include <QIcon>
#include <QImage>
#include <QPixmap>
#include <QStackedWidget>
#include <QTableView>

#include <cstdio>

DWIDGET_USE_NAMESPACE

namespace {

// 从截图采样若干点的平均亮度，用来证明亮/暗两套真的重绘了（不是同一张图）。
double averageLightness(const QPixmap &pix)
{
    QImage img = pix.toImage().convertToFormat(QImage::Format_RGB32);
    long sum = 0;
    int count = 0;
    const int step = 7;
    for (int y = 0; y < img.height(); y += step) {
        for (int x = 0; x < img.width(); x += step) {
            const QRgb c = img.pixel(x, y);
            sum += (qRed(c) + qGreen(c) + qBlue(c)) / 3;
            ++count;
        }
    }
    return count ? double(sum) / count : 0.0;
}

void fillModel(VmListModel *model)
{
    struct Row {
        const char *name;
        vmstate::PowerState state;
        int vcpu;
        int memoryMiB;
        const char *ip;
        const char *note;
    };
    const Row rows[] = {
        {"web-prod-01", vmstate::PowerState::Running, 4, 8192, "192.168.122.11", "对外站点"},
        {"db-prod-01", vmstate::PowerState::Running, 8, 16384, "192.168.122.12", "主库"},
        {"dev-build-02", vmstate::PowerState::Shutoff, 4, 4096, "", "编译机"},
        {"兼容性验证-名字很长的旧系统虚拟机", vmstate::PowerState::Shutoff, 2, 4096, "", "长名字回归"},
        {"cache-redis-03", vmstate::PowerState::Paused, 2, 2048, "192.168.122.13", ""},
        {"archive-old-xp", vmstate::PowerState::Shutoff, 1, 512, "", "归档"},
    };
    libvirtdata::Snapshot snapshot;
    for (const Row &r : rows) {
        libvirtdata::DomainInfo d;
        d.name = QString::fromUtf8(r.name);
        d.state = r.state;
        d.vcpu = r.vcpu;
        d.memoryMiB = r.memoryMiB;
        d.ip = QString::fromUtf8(r.ip);
        d.note = QString::fromUtf8(r.note);
        snapshot.domains << d;
    }
    model->setSnapshot(snapshot);
}

} // namespace

int main(int argc, char *argv[])
{
    DApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kvm-assistant-theme-probe"));

    const QString outDir = argc > 1
        ? QString::fromLocal8Bit(argv[1])
        : QStringLiteral("evidence/P2/theme");
    QDir().mkpath(outDir);

    LibvirtService service;
    VmListModel model;
    fillModel(&model);
    VmListPage listPage(&model, &service);
    listPage.setConnectionState(true, QStringLiteral("已连接 qemu:///system"));
    listPage.resize(1280, 700);

    VmDetailPage detailPage(QStringLiteral("m4-test-ui"), &service);
    detailPage.resize(900, 620);

    auto *helper = DGuiApplicationHelper::instance();
    int failures = 0;

    struct Shot {
        QWidget *widget;
        const char *name;
        int width;
        int height;
    };
    const Shot shots[] = {
        {&listPage, "vmlist", 1280, 700},
        {&detailPage, "vmdetail", 900, 620},
    };

    const QPair<DGuiApplicationHelper::ColorType, const char *> themes[] = {
        {DGuiApplicationHelper::LightType, "light"},
        {DGuiApplicationHelper::DarkType, "dark"},
    };

    double lightAvg = 0, darkAvg = 0;
    for (const auto &theme : themes) {
        helper->setPaletteType(theme.first);
        app.processEvents();

        for (const Shot &shot : shots) {
            shot.widget->resize(shot.width, shot.height);
            shot.widget->show();
            app.processEvents();
            // 给 DTK 一两帧完成主题重绘。
            app.processEvents();
            const QPixmap pix = shot.widget->grab();
            const QString path = outDir + QStringLiteral("/P2_theme_%1_%2.png")
                .arg(theme.second).arg(QString::fromUtf8(shot.name));
            if (!pix.save(path)) {
                std::printf("FAIL save %s\n", qPrintable(path));
                ++failures;
            }
            const double avg = averageLightness(pix);
            std::printf("%s %s: avg lightness %.1f\n", theme.second, shot.name, avg);
            if (QString::fromUtf8(shot.name) == QLatin1String("vmlist")) {
                if (theme.first == DGuiApplicationHelper::LightType)
                    lightAvg = avg;
                else
                    darkAvg = avg;
            }
        }
    }

    // 真实重绘的证据：暗色列表的平均亮度必须明显低于亮色。
    if (!(darkAvg < lightAvg - 20)) {
        std::printf("FAIL palette did not repaint: light=%.1f dark=%.1f\n", lightAvg, darkAvg);
        ++failures;
    } else {
        std::printf("PASS palette repaint confirmed: light=%.1f dark=%.1f\n", lightAvg, darkAvg);
    }

    helper->setPaletteType(DGuiApplicationHelper::LightType);
    std::printf("%s: theme probe, %d failures\n", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}
