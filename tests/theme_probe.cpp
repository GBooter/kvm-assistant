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
#include <QListWidget>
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

// 取某个面板自身背景的平均亮度。
// 只看整页平均会被大面积内容带偏：文件夹栏在暗色主题下留白底（局部不跟随），
// 整页平均仍然明显变暗，于是这类回归被掩盖了——这正是 1.3.7 前漏测的原因。
double paneLightness(const QPixmap &pix, QWidget *page, const char *objectName)
{
    if (!page)
        return -1.0;
    auto *pane = page->findChild<QWidget *>(QString::fromLatin1(objectName));
    if (!pane || !pane->isVisible() || pane->width() < 8 || pane->height() < 8)
        return -1.0;
    const QImage img = pix.toImage().convertToFormat(QImage::Format_RGB32);
    const QPoint topLeft = pane->mapTo(page, QPoint(0, 0));
    const double sx = double(pix.width()) / qMax(1, page->width());
    const double sy = double(pix.height()) / qMax(1, page->height());
    // 采样点放在面板下部 3/4：避开条目/行，落在纯背景上。
    const int cx = qBound(0, int((topLeft.x() + pane->width() * 0.5) * sx), img.width() - 1);
    const int cy = qBound(0, int((topLeft.y() + pane->height() * 0.78) * sy), img.height() - 1);
    long sum = 0;
    int count = 0;
    const int radius = 6;
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            const QRgb c = img.pixel(qBound(0, cx + dx, img.width() - 1),
                                     qBound(0, cy + dy, img.height() - 1));
            sum += (qRed(c) + qGreen(c) + qBlue(c)) / 3;
            ++count;
        }
    }
    return count ? double(sum) / count : -1.0;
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

    // 选中一台，让详情栏进入「单选」页——用户报的图标/标签/UUID 问题都只在这一页出现，
    // 不选中的话抓到的永远是总览页，等于没验。
    if (auto *table = listPage.findChild<QTableView *>(QStringLiteral("vmTableView"))) {
        table->selectRow(0);
        app.processEvents();
    }

    // 六个配置分节各抓一张：全部按真实对话框的内容区尺寸渲染
    // （窗口 780×740，减去标题栏/页头/事务栏），
    // 用来发现「内容比可视区高 → 按钮被裁」「标签列错位」这类问题。
    const auto makeSectionPage = [&service](int row) {
        auto *page = new VmDetailPage(QStringLiteral("m4-test-ui"), &service);
        page->resize(780, 580);
        if (auto *sections =
                page->findChild<QListWidget *>(QStringLiteral("configSectionList"))) {
            sections->setCurrentRow(row);
        }
        return page;
    };
    VmDetailPage *computePage = makeSectionPage(0);
    VmDetailPage *diskPage = makeSectionPage(1);
    VmDetailPage *snapshotPage = makeSectionPage(2);
    VmDetailPage *networkPage = makeSectionPage(3);
    VmDetailPage *bootPage = makeSectionPage(4);
    VmDetailPage *displayPage = makeSectionPage(5);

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
        {computePage, "vmcompute", 780, 580},
        {diskPage, "vmdisk", 780, 580},
        {snapshotPage, "vmsnapshot", 780, 580},
        {networkPage, "vmnetwork", 780, 580},
        {bootPage, "vmboot", 780, 580},
        {displayPage, "vmdisplay", 780, 580},
    };

    const QPair<DGuiApplicationHelper::ColorType, const char *> themes[] = {
        {DGuiApplicationHelper::LightType, "light"},
        {DGuiApplicationHelper::DarkType, "dark"},
    };

    double lightAvg = 0, darkAvg = 0;
    // 三块面板各自的亮度：文件夹栏 / 列表 / 列表容器卡。任一不跟随主题即判失败。
    // 1.3.8 起详情栏已移除，第三块换成列表容器卡（vmListCard）——
    // 容器卡与页面底色必须也有层次，否则「卡片化」在暗色下看不见。
    const char *const paneNames[] = {"vmFolderList", "vmTableView", "vmListCard"};
    constexpr int paneCount = int(std::size(paneNames));
    double paneLight[paneCount] = {0, 0, 0};
    double paneDark[paneCount] = {0, 0, 0};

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
                const bool light = theme.first == DGuiApplicationHelper::LightType;
                if (light)
                    lightAvg = avg;
                else
                    darkAvg = avg;
                for (int i = 0; i < paneCount; ++i) {
                    const double value = paneLightness(pix, shot.widget, paneNames[i]);
                    (light ? paneLight : paneDark)[i] = value;
                    std::printf("  %s %s: %.1f\n", theme.second, paneNames[i], value);
                }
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

    // 逐面板断言：亮色下每块都要亮（>=170），暗色下每块都要暗（<=110）。
    // 门槛留得宽（不是 240/40），是因为面板用的是各自的 surface 色而非纯白/纯黑。
    for (int i = 0; i < paneCount; ++i) {
        const bool lightOk = paneLight[i] >= 170.0;
        const bool darkOk = paneDark[i] >= 0.0 && paneDark[i] <= 110.0;
        if (lightOk && darkOk) {
            std::printf("PASS %s follows theme: light=%.1f dark=%.1f\n", paneNames[i],
                        paneLight[i], paneDark[i]);
        } else {
            std::printf("FAIL %s does not follow theme: light=%.1f dark=%.1f\n", paneNames[i],
                        paneLight[i], paneDark[i]);
            ++failures;
        }
    }

    helper->setPaletteType(DGuiApplicationHelper::LightType);
    std::printf("%s: theme probe, %d failures\n", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}
