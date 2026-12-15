#include "base/appconfig.h"
#include "base/libvirtservice.h"
#include "base/uitokens.h"
#include "base/viewersession.h"
#include "base/vmorganization.h"
#include "ui/isolibrarypage.h"
#include "ui/envmanagerpage.h"
#include "ui/mainwindow.h"
#include "ui/configgrid.h"
#include "ui/vmdetailpage.h"
#include "ui/vmconfigdialog.h"
#include "ui/viewertabbar.h"
#include "ui/vmrowdelegate.h"
#include "ui/vmlistmodel.h"
#include "ui/vmlistpage.h"

#include <DApplication>
#include <DGuiApplicationHelper>

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QComboBox>
#include <QFile>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QFrame>
#include <QGridLayout>
#include <QHeaderView>
#include <QListWidget>
#include <QScrollArea>
#include <QSplitter>
#include <QTableWidget>
#include <QMimeData>
#include <QMouseEvent>
#include <QPixmap>
#include <QStyleOptionViewItem>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QStackedWidget>
#include <QTabBar>
#include <QTableView>
#include <QToolButton>
#include <QTabBar>
#include <QThread>

#include <cstdio>
#include <iterator>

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

// 当前分节页的栅格：分节页是滚动区里的页，栅格是页纵向布局的第一项。
static QGridLayout *currentSectionGrid(VmDetailPage *page)
{
    if (!page)
        return nullptr;
    auto *stack = page->findChild<QStackedWidget *>(QStringLiteral("configSectionPages"));
    if (!stack)
        return nullptr;
    auto *area = qobject_cast<QScrollArea *>(stack->currentWidget());
    if (!area)
        return nullptr;
    auto *section = area->widget();
    if (!section)
        return nullptr;
    auto *box = qobject_cast<QVBoxLayout *>(section->layout());
    if (!box || box->count() == 0)
        return nullptr;
    return qobject_cast<QGridLayout *>(box->itemAt(0)->layout());
}

// 在栅格里按控件找它的位置信息。
static QLayoutItem *gridItemOf(QGridLayout *grid, QWidget *widget)
{
    if (!grid)
        return nullptr;
    for (int i = 0; i < grid->count(); ++i) {
        QLayoutItem *item = grid->itemAt(i);
        if (item && item->widget() == widget)
            return item;
    }
    return nullptr;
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

// 虚拟机列表页：文件夹导航 + 归类拖放的真实构造验证（离屏）。
static libvirtdata::Snapshot sampleVmSnapshot()
{
    struct Row {
        const char *name;
        vmstate::PowerState state;
        int vcpu;
        int memoryMiB;
        const char *ip;
        const char *note;
        const char *uuid;
    };
    const Row rows[] = {
        {"web-prod-01", vmstate::PowerState::Running, 4, 8192, "192.168.122.11", "对外站点",
         "3f2a9c41-8b7e-4d62-9a10-5c7d1e2b4f88"},
        {"db-prod-01", vmstate::PowerState::Running, 8, 16384, "192.168.122.12", "主库",
         "7c1d5e93-2a4b-41f8-b6c3-9e0a8d7f2134"},
        {"dev-build-02", vmstate::PowerState::Shutoff, 4, 4096, "", "编译机",
         "b8e4f027-6c1a-4f39-8d52-1a3b7c9e5d06"},
        {"兼容性验证-名字很长的旧系统虚拟机", vmstate::PowerState::Shutoff, 2, 4096, "", "长名字回归",
         "d1c7a834-5e2f-4b90-8a61-7f4e2d9c3b15"},
        {"cache-redis-03", vmstate::PowerState::Paused, 2, 2048, "192.168.122.13", "",
         "9a6b3e18-7d4c-42a5-9f70-2c8e5b1d6a43"},
        {"archive-old-xp", vmstate::PowerState::Shutoff, 1, 512, "", "归档",
         "4e4f2acc-cce7-4262-9b7c-d06873f39b7c"},
    };
    libvirtdata::Snapshot snapshot;
    for (const Row &row : rows) {
        libvirtdata::DomainInfo domain;
        domain.name = QString::fromUtf8(row.name);
        domain.uuid = QString::fromUtf8(row.uuid);
        domain.state = row.state;
        domain.vcpu = row.vcpu;
        domain.memoryMiB = row.memoryMiB;
        domain.ip = QString::fromUtf8(row.ip);
        domain.note = QString::fromUtf8(row.note);
        snapshot.domains << domain;
    }
    return snapshot;
}

static void testVmListPage(DApplication &app, const QString &scale, LibvirtService *service)
{
    const QString shotDir = qEnvironmentVariable("P1_SCREENSHOT_DIR");
    if (!shotDir.isEmpty())
        QDir().mkpath(shotDir);

    VmListModel model;
    model.setSnapshot(sampleVmSnapshot());

    // 组织数据先落盘，页面构造时会从 AppDataLocation 读取（测试已隔离 XDG_DATA_HOME）。
    vmorg::Data org;
    org.folders << vmorg::Folder{QStringLiteral("生产环境"), QStringLiteral("#0d9488")}
                << vmorg::Folder{QStringLiteral("开发测试"), QStringLiteral("#3b82f6")}
                << vmorg::Folder{QStringLiteral("归档"), QString()};
    org.assignments.insert(QStringLiteral("web-prod-01"), QStringLiteral("生产环境"));
    org.assignments.insert(QStringLiteral("db-prod-01"), QStringLiteral("生产环境"));
    org.assignments.insert(QStringLiteral("dev-build-02"), QStringLiteral("开发测试"));
    org.assignments.insert(QStringLiteral("archive-old-xp"), QStringLiteral("归档"));
    vmorg::Store store;
    check(store.save(org), "org store saved");
    check(store.load().folders.size() == 3, "org store reload");

    VmListPage page(&model, service);
    page.setConnectionState(true, QStringLiteral("已连接 libvirt"));
    // 1.3.8：详情栏整体移除，只剩「文件夹栏 + 列表」两栏。
    page.resize(1360, 620);
    page.show();
    app.processEvents();

    auto *folderPane = page.findChild<QWidget *>(QStringLiteral("vmFolderPane"));
    auto *folderCombo = page.findChild<QComboBox *>(QStringLiteral("vmFolderCombo"));
    auto *table = page.findChild<QTableView *>(QStringLiteral("vmTableView"));

    // B3 行内交互分区：整行拖拽禁用（仅手柄可拖）、State 列加宽、委托命中区。
    if (table) {
        check(!table->dragEnabled(), "B3 whole-row drag disabled");
        check(table->acceptDrops(), "B3 table still accepts drops");
        check(table->horizontalHeader()->sectionSize(VmListModel::State)
                  == VmRowDelegate::kStateColumnWidth,
              "B3 state column widened for inline actions");
    }
    {
        const QRect nameRect(0, 0, 400, VmRowDelegate::kRowHeight);
        check(VmRowDelegate::hitTest(nameRect, VmListModel::Name, QPoint(8, 20))
                  == VmRowDelegate::Zone::Handle, "B3 handle zone at name left");
        check(VmRowDelegate::hitTest(nameRect, VmListModel::Name, QPoint(100, 20))
                  == VmRowDelegate::Zone::Name, "B3 name zone after handle");
        const QRect stateRect(0, 0, VmRowDelegate::kStateColumnWidth,
                              VmRowDelegate::kRowHeight);
        // 胶囊整体即主操作区（状态与电源动作已合并成一个控件）。
        check(VmRowDelegate::hitTest(stateRect, VmListModel::State,
                                     QPoint(VmRowDelegate::kBadgePad + 20, 20))
                  == VmRowDelegate::Zone::Primary, "B3 chip is the primary zone");
        const int chipCenterX = VmRowDelegate::kBadgePad + VmRowDelegate::kChipWidth / 2;
        const int configCenterX = VmRowDelegate::kBadgePad + VmRowDelegate::kChipWidth + 7
                                  + VmRowDelegate::kConfigWidth / 2;
        const int moreCenterX = VmRowDelegate::kBadgePad + VmRowDelegate::kChipWidth + 7
                                + VmRowDelegate::kConfigWidth + VmRowDelegate::kButtonGap + 1
                                + VmRowDelegate::kButtonSize / 2;
        check(VmRowDelegate::hitTest(stateRect, VmListModel::State,
                                     QPoint(chipCenterX, VmRowDelegate::kRowHeight / 2))
                  == VmRowDelegate::Zone::Primary, "B3 chip hit test");
        check(VmRowDelegate::hitTest(stateRect, VmListModel::State,
                                     QPoint(configCenterX, VmRowDelegate::kRowHeight / 2))
                  == VmRowDelegate::Zone::Config, "B3 config button zone");
        check(VmRowDelegate::hitTest(stateRect, VmListModel::State,
                                     QPoint(moreCenterX, VmRowDelegate::kRowHeight / 2))
                  == VmRowDelegate::Zone::More, "B3 more button zone");
    }

    check(folderPane && folderPane->isVisible(), "wide layout shows folder pane");
    check(folderCombo && !folderCombo->isVisible(), "wide layout hides folder combo");

    // 1.3.8：详情栏整体移除，列表恢复整宽；配置改为独立窗口。
    check(page.findChild<QWidget *>(QStringLiteral("vmDetailPane")) == nullptr,
          "1.3.8 detail pane removed");
    check(page.findChild<QToolButton *>(QStringLiteral("vmDetailToggle")) == nullptr,
          "1.3.8 toolbar detail toggle removed");
    check(page.findChild<QLineEdit *>(QStringLiteral("vmNoteEdit")) == nullptr,
          "1.3.8 inline note editor removed with pane");
    // 文件夹栏与列表之间不该再有「谁也不是」的空白：splitter 首栏必须等于文件夹栏宽度。
    if (auto *sp = page.findChild<QSplitter *>()) {
        check(!sp->sizes().isEmpty() && sp->sizes().at(0) == folderPane->width(),
              "1.3.8 folder pane width matches splitter slot (no dead gap)");
        check(sp->count() == 2, "1.3.8 splitter has only folder + list");
    }

    // 1.3.1：B3 遗留清理——reorderedNames 死代码已删、强制项闪电图标已补。
    {
        const QString srcRoot = QString::fromUtf8(KVM_ASSISTANT_SOURCE_DIR);
        auto read = [&srcRoot](const char *rel) {
            QFile f(srcRoot + QString::fromUtf8(rel));
            return f.open(QIODevice::ReadOnly | QIODevice::Text)
                       ? QString::fromUtf8(f.readAll()) : QString();
        };
        const QString modelH = read("/src/ui/vmlistmodel.h");
        const QString modelCpp = read("/src/ui/vmlistmodel.cpp");
        const QString listCpp = read("/src/ui/vmlistpage.cpp");
        check(!modelH.isEmpty() && !modelCpp.isEmpty() && !listCpp.isEmpty(),
              "1.3.1 source files readable");
        check(!modelH.contains(QStringLiteral("reorderedNames"))
                  && !modelCpp.contains(QStringLiteral("reorderedNames")),
              "B3b dead code reorderedNames removed");
        check(listCpp.contains(QStringLiteral("makeBoltIcon"))
                  && listCpp.contains(QStringLiteral("QIcon(pm)")),
              "B3c force actions have drawn bolt icon");
        // 1.3.8：菜单里不再出现富文本 —— QMenu 不解析 HTML，会把 <span> 原文直接显示。
        check(!listCpp.contains(QStringLiteral("<span style=")),
              "1.3.8 context menu has no rich-text markup");
        // 1.3.8：文件夹栏与 splitter 分配对齐（中间空白就是这里来的）。
        check(listCpp.contains(QStringLiteral("kFolderPaneWidth")),
              "1.3.8 folder pane width constant shared with splitter");
        // 1.3.3：配置页内嵌——vmlistpage 消化 configureRequested + 6 条信号，main.cpp 不再弹 QDialog。
        const QString mainCpp = read("/src/main.cpp");
        check(listCpp.contains(QStringLiteral("VmConfigDialog::reuseOrCreate")),
              "1.3.8 config opens an independent window");
        check(!listCpp.contains(QStringLiteral("showConfigInline")),
              "1.3.8 inline config page removed");
        check(!mainCpp.isEmpty()
                  && !mainCpp.contains(QStringLiteral("new VmDetailPage"))
                  && !mainCpp.contains(QStringLiteral("detailDialog")),
              "1.3.3 main.cpp no longer pops config QDialog");
        // 1.3.5：换 ISO 不再直弹文件对话框——列表快捷入口落配置页磁盘分节，
        // 磁盘页内联 ISO 选择面板（浏览文件仅兜底）。
        const QString detailCpp = read("/src/ui/vmdetailpage.cpp");
        check(listCpp.contains(QStringLiteral("showDiskSection")),
              "1.3.5 media action routes to disk section");
        check(detailCpp.contains(QStringLiteral("isoInsertPanel"))
                  && detailCpp.contains(QStringLiteral("refreshIsoCandidates"))
                  && detailCpp.contains(QStringLiteral("browseIso")),
              "1.3.5 disk page has inline ISO picker with browse fallback");
        // 1.3.9：状态与电源动作合成一个胶囊（文字 + 图标），不再是只有一个隐晦图标。
        const QString badgeCpp = read("/src/ui/statebadgedelegate.cpp");
        check(badgeCpp.contains(QStringLiteral("tr(\"启动\")"))
                  && badgeCpp.contains(QStringLiteral("tr(\"打开显示\")"))
                  && badgeCpp.contains(QStringLiteral("drawPlayGlyph"))
                  && badgeCpp.contains(QStringLiteral("drawDisplayGlyph")),
              "1.3.9 chip merges state text with a worded power action");
        // 1.3.9：行尾「配置」文字按钮 + 独立配置窗口。
        const QString rowCpp = read("/src/ui/vmrowdelegate.cpp");
        check(rowCpp.contains(QStringLiteral("drawText(configZone"))
                  && rowCpp.contains(QStringLiteral("tr(\"配置\")")),
              "1.3.9 row has a labelled config button");
        check(listCpp.contains(QStringLiteral("onRowConfigRequested"))
                  && listCpp.contains(QStringLiteral("configRequested")),
              "1.3.9 config button is wired to the independent window");
    }

    auto *folders = page.findChild<QListWidget *>();
    check(folders != nullptr, "folder nav exists");
    // 全部 + 常用 + 未分类 + 3 个自定义文件夹（另有一个不可选的分隔项）。
    int navEntries = 0;
    bool hasFavoritesEntry = false;
    if (folders) {
        for (int i = 0; i < folders->count(); ++i) {
            const QString key = folders->item(i)->data(Qt::UserRole).toString();
            if (!key.isEmpty())
                ++navEntries;
            if (key == QLatin1String(VmListModel::kFavorites))
                hasFavoritesEntry = true;
        }
    }
    check(navEntries == 6, "folder nav entry count (含常用)");
    check(hasFavoritesEntry, "B6 favorites nav entry exists");

    // B6：切到"常用"后，只有被标记为常用的虚拟机可见（此处尚未标记 → 0 行）。
    if (folders) {
        for (int i = 0; i < folders->count(); ++i) {
            if (folders->item(i)->data(Qt::UserRole).toString()
                == QLatin1String(VmListModel::kFavorites)) {
                folders->setCurrentRow(i);
                break;
            }
        }
        app.processEvents();
        check(model.rowCount() == 0, "B6 favorites view empty when none marked");
        folders->setCurrentRow(0);  // 回到"全部"，恢复后续断言
        app.processEvents();
        check(model.rowCount() == 6, "B6 back to all restores rows");
    }
    check(model.rowCount() == 6, "list page shows every vm");

    // 卡片式行：无表头、CPU/内存/IP 收进摘要、行高 56。
    if (table) {
        check(!table->horizontalHeader()->isVisible(), "card rows hide the header");
        check(table->isColumnHidden(VmListModel::Vcpu)
                  && table->isColumnHidden(VmListModel::Memory)
                  && table->isColumnHidden(VmListModel::Ip),
              "card rows fold cpu/memory/ip into summary");
        check(!table->isColumnHidden(VmListModel::Note), "wide layout keeps note column");
        check(table->verticalHeader()->defaultSectionSize() == 56, "card row height is 56");
        check(table->rowHeight(0) == 56, "card row actually renders at 56");
        const QString summary = model.data(model.index(0, VmListModel::Name),
                                          VmListModel::SummaryRole).toString();
        check(summary.contains(QStringLiteral("vCPU")), "summary carries cpu spec");
        check(summary.contains(QStringLiteral("·")), "summary joins specs with separator");
    }

    const QPixmap overview = page.grab();
    check(!overview.isNull() && overview.width() > 0, "vm list overview grab ok");
    if (!shotDir.isEmpty())
        overview.save(shotDir + QStringLiteral("/P1_vmlist_folders_scale%1.png").arg(scale));

    // 单选：1.3.8 起没有内嵌详情栏，列表进入选中态即可截图；配置走独立窗口。
    if (table) {
        table->selectRow(1);
        app.processEvents();
        check(table->selectionModel() && table->selectionModel()->selectedRows().size() == 1,
              "single selection keeps one row selected");
        const QPixmap selected = page.grab();
        check(!selected.isNull(), "vm list selected grab ok");
        if (!shotDir.isEmpty())
            selected.save(shotDir + QStringLiteral("/P1_vmlist_detail_scale%1.png").arg(scale));

        // 多选：批量操作仍可用（详情栏的批量摘要页已随详情栏移除）。
        QItemSelectionModel *selection = table->selectionModel();
        if (selection) {
            selection->select(model.index(2, 0),
                              QItemSelectionModel::Select | QItemSelectionModel::Rows);
            app.processEvents();
            check(selection->selectedRows().size() == 2, "multi selection keeps two rows");
            selection->clearSelection();
            app.processEvents();
        }
    }

    // 中屏 960：文件夹栏保留，备注列让位。
    page.resize(960, 600);
    app.processEvents();
    check(folderPane && folderPane->isVisible(), "medium width keeps folder pane");
    if (table)
        check(table->isColumnHidden(VmListModel::Note), "medium width hides note column");
    const QPixmap medium = page.grab();
    check(!medium.isNull(), "medium layout grab ok");
    if (!shotDir.isEmpty())
        medium.save(shotDir + QStringLiteral("/P1_vmlist_medium_scale%1.png").arg(scale));

    // 窄屏 820：文件夹栏退化为下拉。
    page.resize(820, 600);
    app.processEvents();
    check(folderPane && !folderPane->isVisible(), "narrow width hides folder pane");
    check(folderCombo && folderCombo->isVisible(), "narrow width shows folder combo");
    const QPixmap narrow = page.grab();
    check(!narrow.isNull(), "narrow layout grab ok");
    if (!shotDir.isEmpty())
        narrow.save(shotDir + QStringLiteral("/P1_vmlist_narrow_scale%1.png").arg(scale));

    // 回到宽屏继续做文件夹相关验证。
    page.resize(1360, 620);
    app.processEvents();

    if (folders) {
        // 切到「生产环境」：只剩 2 台，验证主从过滤。
        int productionRow = -1;
        int archiveRow = -1;
        for (int i = 0; i < folders->count(); ++i) {
            const QString key = folders->item(i)->data(Qt::UserRole).toString();
            if (key == QStringLiteral("生产环境"))
                productionRow = i;
            if (key == QStringLiteral("归档"))
                archiveRow = i;
        }
        check(productionRow > 0 && archiveRow > 0, "custom folders present in nav");

        folders->setCurrentRow(productionRow);
        app.processEvents();
        check(model.rowCount() == 2, "folder filter narrows list");
        const QPixmap filtered = page.grab();
        check(!filtered.isNull() && filtered.width() > 0, "filtered folder grab ok");
        if (!shotDir.isEmpty())
            filtered.save(shotDir + QStringLiteral("/P1_vmlist_folder_filtered_scale%1.png").arg(scale));

        // 回到「全部」，再把一台虚拟机拖到「归档」文件夹上。
        folders->setCurrentRow(0);
        app.processEvents();
        check(model.rowCount() == 6, "back to all folders");

        if (archiveRow >= 0) {
            QMimeData mime;
            mime.setData(QString::fromUtf8(VmListModel::kVmNameMime),
                         QByteArray("cache-redis-03"));
            const QPoint pos = folders->visualItemRect(folders->item(archiveRow)).center();
            QDragEnterEvent enter(pos, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(folders->viewport(), &enter);
            QDragMoveEvent move(pos, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(folders->viewport(), &move);
            QDropEvent drop(QPointF(pos), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(folders->viewport(), &drop);
            // 归类是延迟执行的（等拖拽循环结束），需要跑两轮事件循环。
            app.processEvents();
            app.processEvents();

            check(vmorg::Store().load().assignments.value(QStringLiteral("cache-redis-03"))
                      == QStringLiteral("归档"),
                  "drop assigns vm to folder and persists");
            folders->setCurrentRow(archiveRow);
            app.processEvents();
            check(model.rowCount() == 2, "dropped vm appears inside target folder");
        }
    }

    // 空文件夹的空态文案（G6 修正）：不能再说“点刷新”，要指出是文件夹为空。
    auto *emptyLabel = page.findChild<QLabel *>(QStringLiteral("vmEmptyLabel"));
    check(emptyLabel != nullptr, "empty state label is named");
    model.setCurrentFolder(QStringLiteral("空目录"));
    app.processEvents();
    check(model.rowCount() == 0, "folder without vms has no rows");
    check(emptyLabel && emptyLabel->text().contains(QStringLiteral("空目录")),
          "empty folder hint names the folder");
    check(emptyLabel && !emptyLabel->text().contains(QStringLiteral("libvirtd")),
          "empty folder hint does not blame libvirtd");

    model.setCurrentFolder(QString());
    app.processEvents();
    check(emptyLabel && emptyLabel->text().contains(QStringLiteral("libvirtd")),
          "all-vms empty hint keeps libvirtd wording");

    // 1.3.8 配置窗口冒烟：独立 DDialog + 内嵌 VmDetailPage（不再占用详情栏）。
    {
        VmConfigDialog dialog(QStringLiteral("archive-old-xp"), service, nullptr);
        check(dialog.domainName() == QStringLiteral("archive-old-xp"),
              "1.3.8 config dialog knows its vm");
        check(dialog.windowTitle().contains(QStringLiteral("archive-old-xp")),
              "1.3.8 config dialog title names the vm");
        auto *detailPage = dialog.findChild<VmDetailPage *>();
        check(detailPage != nullptr, "1.3.8 config dialog hosts VmDetailPage");
        // 1.3.9：配置窗口改版——右侧内容收进一张卡片，左栏导航不再是白底方块，
        // 「显示」分节的字段按两列栅格对齐，长说明默认折叠成一行。
        check(dialog.findChild<QFrame *>(QStringLiteral("configContentCard")) != nullptr,
              "1.3.9 config content sits in a card");
        check(detailPage
                  && detailPage->findChild<QLabel *>(QStringLiteral("configSubTitle")) != nullptr,
              "1.3.9 config sections use sub titles");
        check(detailPage
                  && detailPage->findChild<QToolButton *>(QStringLiteral("configNoteToggle"))
                         != nullptr,
              "1.3.9 long notes are collapsible");
        // 显示一次，触发布局与 splitter 槽位纠正（否则断言读到的是初始分配值）。
        dialog.show();
        app.processEvents();
        if (detailPage) {
            if (auto *sections =
                    detailPage->findChild<QListWidget *>(QStringLiteral("configSectionList"))) {
                sections->setCurrentRow(5);   // 显示
                check(sections->width() == 132, "1.3.9 config nav is narrower");
                check(sections->count() == 6, "1.3.9 config nav keeps six sections");
                // 导航与内容卡之间不得有死空白：splitter 首槽必须等于导航宽度。
                // （QSplitter 按 sizeHint 分配，QListWidget 默认宽 256，
                //   不纠正就会多出 124px 空白并把内容卡挤到裁切按钮。）
                if (auto *splitter = detailPage->findChild<QSplitter *>()) {
                    const QList<int> sizes = splitter->sizes();
                    check(!sizes.isEmpty() && sizes.at(0) == sections->width(),
                          "1.3.9 config nav has no dead gap before the content card");
                }
            }
            // 「显示」分节的字段标签列定宽，值列起点一致。
            const auto labels = detailPage->findChildren<QLabel *>(
                QStringLiteral("configFieldLabel"));
            check(!labels.isEmpty(), "1.3.9 display tab has field labels");
            for (QLabel *label : labels)
                check(label->width() == 100, "1.3.9 field label column is fixed width");

            // 1.4.0：六个分节统一走同一套两列栅格。逐分节断言三件事：
            //   1) 字段值紧跟标签列（值列起点 = 标签列 + 标签宽 + 列间距）；
            //   2) 同一分节内所有字段值起点相同（一条基线）；
            //   3) 表格横跨两列，不被标签列挤到右边。
            //
            // 第 1 条锁的是本轮修掉的真实回归：固定宽度的控件直接放进栅格单元，
            // 会把整列的上限卡死，多余宽度全流到标签列——值列被压成控件那么宽，
            // 输入框跑到卡片右缘，中间空一大片。
            if (auto *nav =
                    detailPage->findChild<QListWidget *>(QStringLiteral("configSectionList"))) {
                // 每个分节的预期形态：有命名字段的分节 / 有表格的分节。
                struct SectionSpec {
                    const char *name;
                    bool hasFields;
                    const char *table;   // 该分节的主体表格（空表示没有）
                };
                const SectionSpec specs[] = {
                    {"compute", true, ""},
                    {"disk", false, "diskTable"},
                    {"snapshot", false, "snapshotTree"},
                    {"network", true, "nicTable"},
                    {"boot", true, "bootList"},
                    {"display", true, ""},
                };
                for (int row = 0; row < nav->count() && row < int(std::size(specs)); ++row) {
                    const SectionSpec &spec = specs[row];
                    nav->setCurrentRow(row);
                    app.processEvents();
                    QGridLayout *grid = currentSectionGrid(detailPage);
                    check(grid != nullptr, "1.4.0 every section is built on the shared grid");
                    if (!grid)
                        continue;

                    int valueX = -1;
                    bool aligned = true;
                    int labeled = 0;
                    for (int r = 0; r < grid->rowCount(); ++r) {
                        QLayoutItem *labelItem = grid->itemAtPosition(r, 0);
                        QLayoutItem *valueItem = grid->itemAtPosition(r, 1);
                        if (!labelItem || !valueItem)
                            continue;
                        auto *label = qobject_cast<QLabel *>(labelItem->widget());
                        if (!label
                            || label->objectName() != QLatin1String("configFieldLabel"))
                            continue;
                        ++labeled;
                        const int vx = valueItem->geometry().x();
                        if (valueX < 0)
                            valueX = vx;
                        else if (vx != valueX)
                            aligned = false;
                    }
                    if (spec.hasFields) {
                        check(labeled > 0, "1.4.0 section has labelled fields");
                        check(aligned, "1.4.0 field values share one baseline");
                        // 值列起点必须贴着标签列：标签列定宽 100，再加列间距。
                        check(valueX >= 0
                                  && valueX
                                         == grid->itemAtPosition(0, 0)->geometry().x()
                                             + ConfigGrid::kLabelWidth
                                             + grid->horizontalSpacing(),
                              "1.4.0 value column starts right after the label column");
                    } else {
                        check(labeled == 0, "1.4.0 table-only section has no stray fields");
                    }

                    // 表格横跨两列：起点就是栅格左缘，而不是标签列之后。
                    if (spec.table[0] != 0) {
                        auto *table = detailPage->findChild<QWidget *>(
                            QString::fromLatin1(spec.table));
                        check(table != nullptr, "1.4.0 section table exists");
                        QLayoutItem *item = gridItemOf(grid, table);
                        check(item != nullptr, "1.4.0 section table lives in the grid");
                        if (item)
                            check(item->geometry().x() == 0,
                                  "1.4.0 section table spans both columns");
                    }
                    // 每个分节都要有块标题，扫读时才知道分了几件事。
                    bool hasTitle = false;
                    for (int i = 0; i < grid->count(); ++i) {
                        auto *w = grid->itemAt(i) ? grid->itemAt(i)->widget() : nullptr;
                        if (w && w->objectName() == QLatin1String("configSubTitle"))
                            hasTitle = true;
                    }
                    check(hasTitle, "1.4.0 section has block titles");
                }
            }
        }
        // 1.3.5：配置页磁盘分节含页内 ISO 选择面板（默认隐藏，控件应已构造）。
        if (detailPage) {
            check(detailPage->findChild<QListWidget *>(QStringLiteral("isoInsertList")) != nullptr
                      && detailPage->findChild<QLineEdit *>(QStringLiteral("isoInsertSearch"))
                             != nullptr,
                  "1.3.5 inline ISO picker present in disk section");
        }
        const QString shotDir = qEnvironmentVariable("P1_SCREENSHOT_DIR");
        if (!shotDir.isEmpty())
            dialog.grab().save(shotDir + QStringLiteral("/P1_vmlist_config_dialog_scale%1.png").arg(scale));
        // 1.3.5：切到「磁盘与存储」并展开页内 ISO 选择面板，抓图留证。
        if (detailPage) {
            if (auto *secList =
                    detailPage->findChild<QListWidget *>(QStringLiteral("configSectionList")))
                secList->setCurrentRow(1);
            if (auto *panel =
                    detailPage->findChild<QWidget *>(QStringLiteral("isoInsertPanel")))
                panel->show();
            app.processEvents();
            if (!shotDir.isEmpty())
                dialog.grab().save(shotDir + QStringLiteral("/P1_vmlist_iso_picker_scale%1.png").arg(scale));
        }
    }

    // ── 行内点击自动化（B3/B4 交互链路）───────────────────────────────
    // 此前只有 hitTest() 的几何断言 + 源码接线断言，没有真实 event 派发；
    // 若 editorEvent 的坐标口径/事件类型与 Qt 实际转发不符，测试也会全绿。
    // 这里补两条独立验证：
    //   ① 委托直调：option.rect 局部坐标下 press+release 能发射信号（契约层）；
    //   ② 视图派发：QMouseEvent 经 viewport -> view -> delegate 的完整链路（集成层）。
    // 业务槽会真的启动/打开显示，测试中先切断 delegate->page 连线，只观测委托信号。
    if (table) {
        // 真实拖拽的前提：view 必须接受 drag 进入事件，否则光标变"禁止"、drop 永不触发。
        // B3 关掉了整行 dragEnabled 改为手柄显式 QDrag，若漏设 dragDropMode，
        // view 默认 NoDragDrop / viewport 不接收，就会表现为"手柄能按但拖不动"。
        {
            QMimeData mime;
            mime.setData(QString::fromUtf8(VmListModel::kVmNameMime),
                         QByteArray("web-prod-01"));
            const QRect probeRect = table->visualRect(table->model()->index(1, VmListModel::Name));
            check(probeRect.isValid() && probeRect.width() > 0,
                  "drag: probe row laid out");
            // 拖拽可用的三个前提——每一层单独出错都会表现为"手柄能按但拖不动、
            // 光标变禁止"，且三者都是 1.3.5 V1 手点复验实际踩到的坑：
            //  1) mode 必须是 InternalMove：Qt 只在该模式下接受"自己拖自己"的 drop；
            //  2) dragEnabled 必须是 false：整行不发起拖拽，只有手柄区显式 QDrag；
            //  3) 模型必须覆盖 canDropMimeData：基类默认返回 false，会让 view 在
            //     dragEnter 探测阶段就判定不可 drop。
            // 注意：不在此断言 QDragEnterEvent::isAccepted()——offscreen 平台没有
            // 注册原生 drop site，QWidget::event 会丢弃 drag 事件，即使实现正确
            // 也会假失败（V1 上的真实拖拽才是权威，见复验记录）。
            // 只断言"不是原始的 NoDragDrop"：dragEnabled=false 时 Qt 的
            // dragDropMode() getter 会做内部换算（DragDrop→DragOnly 等），
            // 对 InternalMove 的精确返回值不是稳定契约，断言死值会假失败。
            check(table->dragDropMode() != QAbstractItemView::NoDragDrop,
                  "drag: view is configured as a drop target");
            check(!table->dragEnabled(), "drag: view does not start row drags itself");
            check(table->acceptDrops(), "drag: view accepts drops");
            check(table->viewport()->acceptDrops(), "drag: viewport accepts drops");
            check(table->model()->canDropMimeData(&mime, Qt::MoveAction, 1, 0, QModelIndex()),
                  "drag: model accepts drop payload (Move)");
            // IgnoreAction 是 dragEnter/dragMove 的探测动作，必须同样放行。
            check(table->model()->canDropMimeData(&mime, Qt::IgnoreAction, 1, 0, QModelIndex()),
                  "drag: model accepts drop probe (IgnoreAction)");
            // 反过来：非本应用 MIME 必须拒绝，避免接受任意外部拖拽。
            QMimeData foreign;
            foreign.setText(QStringLiteral("x"));
            check(!table->model()->canDropMimeData(&foreign, Qt::MoveAction, 1, 0, QModelIndex()),
                  "drag: model rejects foreign mime");
        }

        auto *rowDelegate = qobject_cast<VmRowDelegate *>(table->itemDelegate());
        check(rowDelegate != nullptr, "inline click: VmRowDelegate installed on view");
        if (rowDelegate) {
            QObject::disconnect(rowDelegate, nullptr, &page, nullptr);

            int primaryHits = 0;
            int moreHits = 0;
            int lastPrimaryRow = -1;
            QObject::connect(rowDelegate, &VmRowDelegate::primaryActionRequested,
                             &page, [&](const QModelIndex &i) {
                                 ++primaryHits;
                                 lastPrimaryRow = i.row();
                             });
            QObject::connect(rowDelegate, &VmRowDelegate::moreRequested,
                             &page, [&](const QModelIndex &, const QPoint &) { ++moreHits; });

            const QModelIndex stateIdx = table->model()->index(0, VmListModel::State);
            const QModelIndex nameIdx = table->model()->index(0, VmListModel::Name);
            check(stateIdx.isValid() && nameIdx.isValid(), "inline click: first row exists");
            const QRect stateCell = table->visualRect(stateIdx);
            const QRect nameCell = table->visualRect(nameIdx);
            check(stateCell.width() > 0 && nameCell.width() > 0,
                  "inline click: first row laid out");

            // 胶囊 / 配置 / 更多的中心点（与 paint / hitTest 共用常量）。
            const int primaryX = stateCell.left() + VmRowDelegate::kBadgePad
                                 + VmRowDelegate::kChipWidth / 2;
            const int moreX = stateCell.left() + VmRowDelegate::kBadgePad
                              + VmRowDelegate::kChipWidth + 7 + VmRowDelegate::kConfigWidth
                              + VmRowDelegate::kButtonGap + 1 + VmRowDelegate::kButtonSize / 2;
            const int btnY = stateCell.center().y();

            // 视图派发：真实 QMouseEvent 送进 viewport。
            auto clickAt = [&](const QPoint &vp) {
                const QPointF global(table->viewport()->mapToGlobal(vp));
                QMouseEvent press(QEvent::MouseButtonPress, QPointF(vp), global,
                                  Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(table->viewport(), &press);
                QMouseEvent release(QEvent::MouseButtonRelease, QPointF(vp), global,
                                    Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(table->viewport(), &release);
                app.processEvents();
            };

            // ① 主操作按钮：一次点击恰好一次信号，且携带被点行。
            primaryHits = 0;
            lastPrimaryRow = -1;
            clickAt(QPoint(primaryX, btnY));
            check(primaryHits == 1, "inline click: primary emits exactly once");
            check(lastPrimaryRow == 0, "inline click: primary signal carries clicked row");

            // 重复点击不产生粘滞状态（press/release 成对复位）。
            clickAt(QPoint(primaryX, btnY));
            check(primaryHits == 2, "inline click: second click emits again");

            // ② 更多按钮：只发 moreRequested，不误触主操作。
            moreHits = 0;
            clickAt(QPoint(moreX, btnY));
            check(moreHits == 1, "inline click: more emits exactly once");
            check(primaryHits == 2, "inline click: more does not trigger primary");

            // ③ 名称区（手柄右侧）：不发任何行内动作，交回视图默认选中。
            primaryHits = 0;
            moreHits = 0;
            table->clearSelection();
            clickAt(QPoint(nameCell.left() + VmRowDelegate::kHandleWidth + 40,
                           nameCell.center().y()));
            check(primaryHits == 0 && moreHits == 0,
                  "inline click: name area emits no inline action");
            check(table->selectionModel()->isRowSelected(0, QModelIndex()),
                  "inline click: name area keeps default row selection");

            // ④ 手柄区：press 被消费——不发动作、也不选中行（防止误触发）。
            primaryHits = 0;
            moreHits = 0;
            table->clearSelection();
            clickAt(QPoint(nameCell.left() + 8, nameCell.center().y()));
            check(primaryHits == 0 && moreHits == 0,
                  "inline click: handle area emits no action");
            check(!table->selectionModel()->isRowSelected(0, QModelIndex()),
                  "inline click: handle press does not select row");

            // ⑤ 委托直调契约：局部坐标下 press+release 命中主操作并发信号。
            //    与 ②③④ 的视图派发互补——若 Qt 转发口径变化，②③④ 会失败，
            //    而这条仍能定位是「委托逻辑」还是「事件转发」的问题。
            {
                int directHits = 0;
                QObject::connect(rowDelegate, &VmRowDelegate::primaryActionRequested,
                                 &page, [&](const QModelIndex &) { ++directHits; });
                QStyleOptionViewItem opt;
                opt.rect = QRect(0, 0, VmRowDelegate::kStateColumnWidth,
                                 VmRowDelegate::kRowHeight);
                const QPoint local = QPoint(primaryX - stateCell.left(),
                                            VmRowDelegate::kRowHeight / 2);
                check(VmRowDelegate::hitTest(opt.rect, VmListModel::State, local)
                          == VmRowDelegate::Zone::Primary,
                      "inline click: local hitTest resolves primary");
                QMouseEvent dPress(QEvent::MouseButtonPress, QPointF(local), QPointF(local),
                                   Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QMouseEvent dRelease(QEvent::MouseButtonRelease, QPointF(local), QPointF(local),
                                     Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                rowDelegate->editorEvent(&dPress, table->model(), opt, stateIdx);
                rowDelegate->editorEvent(&dRelease, table->model(), opt, stateIdx);
                check(directHits == 1,
                      "inline click: direct editorEvent emits primary");
            }

            table->clearSelection();
            app.processEvents();
        }
    }


}

// 1.3.4：ISO 库主从布局——左侧来源/池列表 + 右侧搜索/排序/卷表格。
static void testIsoLibraryPage(DApplication &app, const QString &scale, LibvirtService *service)
{
    VmListModel model;
    IsoLibraryPage page(service, &model);
    page.resize(1080, 640);
    page.show();
    app.processEvents();

    auto *sourceList = page.findChild<QListWidget *>(QStringLiteral("isoSourceList"));
    auto *splitter = page.findChild<QSplitter *>(QStringLiteral("isoSplitter"));
    auto *table = page.findChild<QTableWidget *>(QStringLiteral("isoTable"));
    check(sourceList != nullptr, "1.3.4 iso source master list exists");
    check(splitter != nullptr, "1.3.4 iso master-detail splitter exists");
    check(table != nullptr, "1.3.4 iso volume table exists");
    check(sourceList && sourceList->count() >= 3, "1.3.4 iso source list has fixed groups");

    bool hasAll = false;
    bool hasFavorite = false;
    bool hasRecent = false;
    if (sourceList) {
        for (int i = 0; i < sourceList->count(); ++i) {
            const QString key = sourceList->item(i)->data(Qt::UserRole).toString();
            hasAll = hasAll || key == QStringLiteral("all");
            hasFavorite = hasFavorite || key == QStringLiteral("favorite");
            hasRecent = hasRecent || key == QStringLiteral("recent");
        }
    }
    check(hasAll && hasFavorite && hasRecent,
          "1.3.4 iso source groups cover all/favorite/recent");

    // 切到「收藏」应把表格收窄（本测试环境未预置收藏，行数只会不变或变少）。
    const int allRows = table ? table->rowCount() : 0;
    if (sourceList) {
        for (int i = 0; i < sourceList->count(); ++i) {
            if (sourceList->item(i)->data(Qt::UserRole).toString()
                == QStringLiteral("favorite")) {
                sourceList->setCurrentRow(i);
                break;
            }
        }
        app.processEvents();
        check(table && table->rowCount() <= allRows, "1.3.4 favorite group narrows table");
        sourceList->setCurrentRow(0);
        app.processEvents();
    }

    const QString shotDir = qEnvironmentVariable("P1_SCREENSHOT_DIR");
    if (!shotDir.isEmpty()) {
        QDir().mkpath(shotDir);
        page.grab().save(shotDir + QStringLiteral("/P1_iso_master_scale%1.png").arg(scale));
    }
}

int main(int argc, char *argv[])
{    DApplication app(argc, argv);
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

    // 单窗口标签页模式默认开启：注入会话管理器后三页仍完整；无会话时标签栏隐藏，
    // 有会话时可见性跟随 tabbedViewerMode 配置值（与运行环境是否安装 DConfig meta 解耦）。
    AppConfig viewerConfig;
    viewer::ViewerSessionManager viewerManager;
    window.setViewerIntegration(&viewerConfig, &viewerManager);
    app.processEvents();
    auto *viewerTabs = window.findChild<QWidget *>(QStringLiteral("viewerTabBar"));
    auto *stackAfterInject = window.findChild<QStackedWidget *>();
    check(viewerTabs != nullptr, "viewer tab bar installed on main window");
    check(stackAfterInject && stackAfterInject->count() == 3,
          "viewer integration keeps three pages");
    check(viewerTabs && !viewerTabs->isVisible(), "viewer tab bar hidden before any session");
    viewerManager.registerSession(QStringLiteral("vm-alpha"), 1111);
    app.processEvents();
    check(viewerTabs && viewerTabs->isVisible() == viewerConfig.tabbedViewerMode(),
          "viewer tab bar visibility follows tabbed mode with active session");

    // 标签栏控件：会话展示、切换与关闭信号（不触发真实 xdotool）。
    ViewerTabBar tabBar;
    tabBar.resize(520, 64);
    QVector<viewer::SessionInfo> sessions;
    sessions.append({QStringLiteral("vm-alpha"), 1111});
    sessions.append({QStringLiteral("vm-beta"), 2222});
    tabBar.setSessions(sessions);
    auto *tabList = tabBar.findChild<QTabBar *>(QStringLiteral("viewerTabList"));
    auto *tabCount = tabBar.findChild<QLabel *>(QStringLiteral("viewerTabCount"));
    check(tabList && tabList->count() == 2, "viewer tabs show both sessions");
    check(tabCount && tabCount->text().contains(QStringLiteral("2")), "viewer tab count label");

    QString activatedName;
    QObject::connect(&tabBar, &ViewerTabBar::activateRequested, &app,
                     [&activatedName](const QString &name) { activatedName = name; });
    QString closedName;
    QObject::connect(&tabBar, &ViewerTabBar::closeRequested, &app,
                     [&closedName](const QString &name) { closedName = name; });
    if (tabList) {
        // 一次性灌入两个会话时，当前标签停在最后打开的那个（见下方“新会话接管”断言），
        // 这里切到第 0 个来验证点击标签会请求置前。
        tabList->setCurrentIndex(0);
        app.processEvents();
        check(activatedName == QStringLiteral("vm-alpha"), "tab click requests activation");
        auto *closeButton = qobject_cast<QToolButton *>(tabList->tabButton(0, QTabBar::RightSide));
        check(closeButton != nullptr, "each tab has a close button");
        if (closeButton) {
            closeButton->click();
            app.processEvents();
            check(closedName == QStringLiteral("vm-alpha"), "close button requests close");
        }
    }
    // 新打开的显示必须接管当前标签（G6 真机验收修正：原来会停留在旧选中项）。
    if (tabList) {
        tabBar.setSessions(QVector<viewer::SessionInfo>{
            viewer::SessionInfo{QStringLiteral("vm-alpha"), 1111}});
        app.processEvents();
        check(tabList->currentIndex() == 0, "single session becomes current tab");

        tabBar.setSessions(QVector<viewer::SessionInfo>{
            viewer::SessionInfo{QStringLiteral("vm-alpha"), 1111},
            viewer::SessionInfo{QStringLiteral("vm-gamma"), 3333}});
        app.processEvents();
        check(tabList->currentIndex() == 1, "newly opened session takes over current tab");

        // 关闭当前（最后）标签后回落到剩余项，不跳空。
        tabBar.setSessions(QVector<viewer::SessionInfo>{
            viewer::SessionInfo{QStringLiteral("vm-alpha"), 1111}});
        app.processEvents();
        check(tabList->currentIndex() == 0, "closing current session falls back to remaining tab");
    }

    tabBar.show();
    app.processEvents();
    const QPixmap tabShot = tabBar.grab();
    check(!tabShot.isNull(), "viewer tab bar grab ok");
    if (!outputDir.isEmpty())
        tabShot.save(outputDir + QStringLiteral("/P1_viewer_tabs_scale%1.png").arg(scale));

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

    // P2-A：左侧分类导航 + 单页聚焦；事务栏保持在底部。
    auto *detailTabs = page.findChild<QListWidget *>(QStringLiteral("configSectionList"));
    auto *sectionPages = page.findChild<QStackedWidget *>(QStringLiteral("configSectionPages"));
    check(detailTabs && detailTabs->count() == 6, "detail section nav constructed");
    check(sectionPages && sectionPages->count() == 6, "detail section pages constructed");
    check(page.findChild<QPushButton *>(QStringLiteral("applyConfig")) != nullptr,
          "transaction bar still present");
    check(page.findChild<QPushButton *>(QStringLiteral("revertConfig")) != nullptr,
          "revert button still present");

    // M2-⑧：显示标签的「打开显示」入口截图。
    if (detailTabs && detailTabs->count() == 6) {
        detailTabs->setCurrentRow(5);
        app.processEvents();
        check(sectionPages && sectionPages->currentIndex() == 5,
              "section nav switches page");
        auto *displayButton = page.findChild<QPushButton *>(QStringLiteral("openDisplay"));
        check(displayButton && displayButton->isVisible(), "open display button visible");
        const QPixmap display = page.grab();
        check(!display.isNull() && display.width() > 0, "display tab grab ok");
        const QString m2Dir = qEnvironmentVariable("M2_SCREENSHOT_DIR");
        if (!m2Dir.isEmpty()) {
            QDir().mkpath(m2Dir);
            display.save(m2Dir + QStringLiteral("/M2_8_detail_display_scale%1.png").arg(scale));
        } else {
            saveShot(display, QStringLiteral("M2_8_detail_display_scale%1.png").arg(scale));
        }
        detailTabs->setCurrentRow(0);
        app.processEvents();
        check(sectionPages && sectionPages->currentIndex() == 0,
              "section nav returns to first page");
    }

    // P1 第二批：虚拟机列表页的文件夹导航与归类拖放。
    testVmListPage(app, scale, &service);

    // 1.3.4：ISO 库主从布局（左侧来源/池列表 + 右侧卷表格）。
    testIsoLibraryPage(app, scale, &service);

    // M1-⑦a 环境管家只读仪表盘：九卡构造 + 异步检测完成后抓图（离屏不看亮暗，只看几何与文案）。
    EnvManagerPage envPage;
    envPage.resize(960, 640);
    envPage.show();
    app.processEvents();
    QElapsedTimer detectTimer;
    detectTimer.start();
    while (detectTimer.elapsed() < 8000) {
        app.processEvents();
        QThread::msleep(50);
    }
    check(envPage.findChildren<QFrame *>().size() >= 9, "env page nine cards");

    // v3 块状状态卡片：九块定尺（124px）+ 状态动态属性 + 三条分组标签 + 整块染色走令牌。
    const auto envCards = envPage.findChildren<QFrame *>();
    int envBlocks = 0;
    int fixedBlocks = 0;
    int tintedBlocks = 0;
    for (QFrame *card : envCards) {
        if (card->objectName() != QStringLiteral("envBlock"))
            continue;
        ++envBlocks;
        if (card->height() >= 124 && card->height() <= 170)
            ++fixedBlocks;
        const QString stateKey = card->property("state").toString();
        if (stateKey == QStringLiteral("ok") || stateKey == QStringLiteral("warn")
            || stateKey == QStringLiteral("bad")) {
            ++tintedBlocks;
        }
    }
    check(envBlocks == 9, "env nine state blocks");
    check(fixedBlocks == 9, "env blocks share bounded height (124..170, text never drives layout)");
    check(tintedBlocks == 9, "env blocks all carry ok/warn/bad state property");

    int envGroupLabels = 0;
    int envBadges = 0;
    for (QLabel *label : envPage.findChildren<QLabel *>()) {
        if (label->objectName() == QStringLiteral("envGroupLabel"))
            ++envGroupLabels;
        else if (label->objectName() == QStringLiteral("envBlockBadge"))
            ++envBadges;
    }
    check(envGroupLabels == 3, "env three group labels");
    check(envBadges == 9, "env nine status badges");

    // 整块染色的底色必须来自 uitokens（亮/暗各一套），不允许写死。
    const QString envQss = envPage.styleSheet();
    check(envQss.contains(uitokens::roleColor(uitokens::Theme::Light,
                                              uitokens::Role::SuccessBg))
              || envQss.contains(uitokens::roleColor(uitokens::Theme::Dark,
                                                     uitokens::Role::SuccessBg)),
          "block tint uses design token (theme-aware)");
    check(envQss.contains(uitokens::roleColor(uitokens::Theme::Light,
                                              uitokens::Role::DangerBg))
              || envQss.contains(uitokens::roleColor(uitokens::Theme::Dark,
                                                     uitokens::Role::DangerBg)),
          "abnormal tint uses design token (theme-aware)");
    const auto envButtons = envPage.findChildren<QPushButton *>();
    int primaryCount = 0, secondaryCount = 0, dangerCount = 0;
    QPushButton *dangerButton = nullptr;
    for (QPushButton *btn : envButtons) {
        if (btn->objectName() == QStringLiteral("actionPrimary")) ++primaryCount;
        else if (btn->objectName() == QStringLiteral("actionSecondary")) ++secondaryCount;
        else if (btn->objectName() == QStringLiteral("actionDanger")) {
            ++dangerCount;
            dangerButton = btn;
        }
    }
    check(primaryCount == 2, "env primary action group");
    check(secondaryCount >= 2, "env secondary action group");
    check(dangerCount == 1, "env single danger action");

    // 1.4.1：行动横幅的两个重启模式按钮须构造存在；默认（无 orchestrator）
    // 横幅隐藏，两个行动按钮不应可见，避免把指引按钮暴露在普通仪表盘上。
    QPushButton *recheckBtn = envPage.findChild<QPushButton *>(
        QStringLiteral("envBannerRecheck"));
    QPushButton *groupsBtn = envPage.findChild<QPushButton *>(
        QStringLiteral("envBannerGroups"));
    QFrame *banner = envPage.findChild<QFrame *>(QStringLiteral("envActionBanner"));
    check(recheckBtn != nullptr && groupsBtn != nullptr,
          "env relogin banner action buttons exist");
    check(banner != nullptr && !banner->isVisible(),
          "env action banner hidden without orchestrator");
    if (recheckBtn && groupsBtn) {
        check(!recheckBtn->isVisible() && !groupsBtn->isVisible(),
              "env relogin buttons hidden by default");
        check(recheckBtn->text().contains(QStringLiteral("重新检测")),
              "env recheck button labelled");
    }
    if (dangerButton) {
        const QString lightDanger = uitokens::roleColor(
            uitokens::Theme::Light, uitokens::Role::Danger);
        const QString darkDanger = uitokens::roleColor(
            uitokens::Theme::Dark, uitokens::Role::Danger);
        check(dangerButton->styleSheet().contains(lightDanger)
                  || dangerButton->styleSheet().contains(darkDanger),
              "danger action uses design token color (theme-aware)");
    }

    const QPixmap envShot = envPage.grab();
    check(!envShot.isNull() && envShot.width() > 0, "env page grab ok");
    const QString envDir = qEnvironmentVariable("M1_SCREENSHOT_DIR");
    if (!envDir.isEmpty()) {
        QDir().mkpath(envDir);
        envShot.save(envDir + QStringLiteral("/M1_env_scale%1.png").arg(scale));
    } else {
        saveShot(envShot, QStringLiteral("M1_env_scale%1.png").arg(scale));
    }

    // v3 块状状态卡片：切到亮色主题再抓一张，验证 applyPageStyle() 的
    // themeTypeChanged 分支真的重绘了整块底色（此前这条路径零覆盖）。
    if (auto *themeHelper = DGuiApplicationHelper::instance()) {
        themeHelper->setPaletteType(DGuiApplicationHelper::LightType);
        app.processEvents();
        check(themeHelper->themeType() == DGuiApplicationHelper::LightType,
              "env page theme switch reaches light");
        const QString lightSuccessBg = uitokens::roleColor(
            uitokens::Theme::Light, uitokens::Role::SuccessBg);
        check(envPage.styleSheet().contains(lightSuccessBg),
              "env page repaints with light tokens after theme switch");
        const QPixmap lightEnvShot = envPage.grab();
        check(!lightEnvShot.isNull(), "env page light grab ok");
        if (!envDir.isEmpty())
            lightEnvShot.save(envDir + QStringLiteral("/M1_env_light_scale%1.png").arg(scale));
        else
            saveShot(lightEnvShot, QStringLiteral("M1_env_light_scale%1.png").arg(scale));
        themeHelper->setPaletteType(DGuiApplicationHelper::DarkType);
        app.processEvents();
    }


    std::printf("%s: ui-matrix %d checks, %d failures (scale=%s, dpr=%.2f, "
                "main=%dx%d, detail=%dx%d)\n",
                failures ? "FAIL" : "PASS", checks, failures, qPrintable(scale),
                qApp->devicePixelRatio(), light.width(), light.height(), detail.width(),
                detail.height());
    return failures ? 1 : 0;
}
