#include "vmdetailpage.h"

#include "base/libvirtservice.h"
#include "base/uitokens.h"
#include "base/clonelogic.h"
#include "base/domaincopy.h"
#include "base/errorl10n.h"
#include "base/appconfig.h"
#include "base/isolibrary.h"
#include "base/vmconfiglogic.h"
#include "base/sharelogic.h"
#include "base/vmstate.h"
#include "base/viewerlauncher.h"
#include "base/wizardlogic.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QMimeData>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProgressDialog>
#include <QSplitter>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QResizeEvent>
#include <QShowEvent>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QThread>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

#include <functional>

namespace {

capability::PowerState gateState(vmstate::PowerState state)
{
    switch (state) {
    case vmstate::PowerState::Shutoff:
        return capability::PowerState::Shutoff;
    case vmstate::PowerState::Running:
        return capability::PowerState::Running;
    default:
        // 暂停/休眠/崩溃/未知按更保守的“非关机”处理。
        return capability::PowerState::Paused;
    }
}

QString firmwareText(bool uefi)
{
    return uefi ? QStringLiteral("UEFI（pflash）") : QStringLiteral("BIOS");
}

QString bootDeviceText(const QString &device)
{
    if (device == QLatin1String("hd"))
        return QStringLiteral("硬盘");
    if (device == QLatin1String("cdrom"))
        return QStringLiteral("光驱");
    if (device == QLatin1String("network"))
        return QStringLiteral("网络");
    if (device == QLatin1String("fd"))
        return QStringLiteral("软盘");
    return device;
}

int hostMemoryMiB()
{
    QFile file(QStringLiteral("/proc/meminfo"));
    if (!file.open(QIODevice::ReadOnly))
        return 4096;
    const QString line = QString::fromLatin1(file.readLine());
    const QStringList parts =
        line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (parts.size() < 2)
        return 4096;
    bool ok = false;
    const qint64 kib = parts.at(1).toLongLong(&ok);
    return ok ? int(kib / 1024) : 4096;
}

QString toolsCacheDir()
{
    // 使用 AppDataLocation 而不是 CacheLocation：工具盘是可复用的安装介质，
    // 不应被系统缓存清理器轻易删除；所有虚拟机共用同一份。
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty())
        base = QDir(QDir::homePath()).filePath(QStringLiteral(".local/share/kvm-assistant"));
    return QDir(base).filePath(QStringLiteral("guest-tools"));
}

QString toolsMetaPath()
{
    return QDir(toolsCacheDir()).filePath(QStringLiteral("tools.json"));
}

QJsonObject readToolsMeta()
{
    QFile file(toolsMetaPath());
    if (!file.open(QIODevice::ReadOnly))
        return QJsonObject();
    return QJsonDocument::fromJson(file.readAll()).object();
}

bool writeToolsMeta(const QJsonObject &meta)
{
    const QString dir = toolsCacheDir();
    if (!QDir().mkpath(dir))
        return false;
    QSaveFile file(toolsMetaPath());
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(QJsonDocument(meta).toJson(QJsonDocument::Compact));
    return file.commit();
}

// 返回 ISO 生成程序与“输出文件之前/之后”的参数；找不到返回空。
bool findIsoCreator(QString *program, QStringList *prefixArgs)
{
    QString exe = QStandardPaths::findExecutable(QStringLiteral("genisoimage"));
    if (!exe.isEmpty()) {
        *program = exe;
        *prefixArgs = {QStringLiteral("-quiet"), QStringLiteral("-J"), QStringLiteral("-R"),
                       QStringLiteral("-V"), QStringLiteral("KVM-TOOLS")};
        return true;
    }
    exe = QStandardPaths::findExecutable(QStringLiteral("mkisofs"));
    if (!exe.isEmpty()) {
        *program = exe;
        *prefixArgs = {QStringLiteral("-quiet"), QStringLiteral("-J"), QStringLiteral("-R"),
                       QStringLiteral("-V"), QStringLiteral("KVM-TOOLS")};
        return true;
    }
    exe = QStandardPaths::findExecutable(QStringLiteral("xorriso"));
    if (!exe.isEmpty()) {
        *program = exe;
        *prefixArgs = {QStringLiteral("-as"), QStringLiteral("mkisofs"), QStringLiteral("-J"),
                       QStringLiteral("-R"), QStringLiteral("-V"), QStringLiteral("KVM-TOOLS")};
        return true;
    }
    return false;
}

} // namespace

VmDetailPage::VmDetailPage(const QString &domainName, LibvirtService *service, QWidget *parent)
    : QWidget(parent)
    , m_domainName(domainName)
    , m_service(service)
{
    m_toolsUrls = {
        QStringLiteral("https://www.spice-space.org/download/windows/spice-guest-tools/spice-guest-tools-latest.exe"),
        QStringLiteral("https://www.spice-space.org/download/windows/spice-webdavd/spice-webdavd-x64-latest.msi"),
        QStringLiteral("https://www.spice-space.org/download/windows/spice-webdavd/spice-webdavd-x86-latest.msi"),
    };
    m_toolsNames = {
        QStringLiteral("spice-guest-tools-latest.exe"),
        QStringLiteral("spice-webdavd-x64-latest.msi"),
        QStringLiteral("spice-webdavd-x86-latest.msi"),
    };
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 12, 16, 12);
    layout->setSpacing(8);

    // ---- 头部 ----
    auto *header = new QHBoxLayout;
    auto *title = new QLabel(domainName, this);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() + 2);
    title->setFont(titleFont);

    m_stateLabel = new QLabel(tr("正在读取…"), this);
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("statusLabel"));
    m_status->setWordWrap(true);

    auto *refresh = new QPushButton(tr("刷新"), this);
    connect(refresh, &QPushButton::clicked, this, &VmDetailPage::refreshRequested);
    m_cloneButton = new QPushButton(tr("克隆…"), this);
    m_cloneButton->setObjectName(QStringLiteral("cloneDomain"));
    connect(m_cloneButton, &QPushButton::clicked, this, &VmDetailPage::cloneDomain);

    header->addWidget(title);
    header->addWidget(m_stateLabel);
    header->addStretch();
    header->addWidget(m_status, 1);
    header->addWidget(m_cloneButton);
    header->addWidget(refresh);
    layout->addLayout(header);

    // ---- P2：左侧分类导航 + 右侧单页 ----
    // 原来是横向 QTabBar 把六个标签全摊开；改为左侧固定导航后，
    // 右侧 QStackedWidget 与六个 build*Tab() 完全不动，降低回归面。
    auto *body = new QSplitter(Qt::Horizontal, this);
    body->setObjectName(QStringLiteral("configBody"));

    m_sectionList = new QListWidget(body);
    m_sectionList->setObjectName(QStringLiteral("configSectionList"));
    m_sectionList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_sectionList->setFixedWidth(132);
    m_sectionList->setFrameShape(QFrame::NoFrame);
    m_sectionList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);

    // 虚拟机名与状态已在页面顶部展示，左侧只放六个分类，避免重复。
    const QStringList sections = {
        tr("计算"), tr("磁盘与存储"), tr("快照"), tr("网络"), tr("引导"), tr("显示")
    };
    for (const QString &section : sections)
        m_sectionList->addItem(section);
    m_sectionList->setCurrentRow(0);

    m_sectionPages = new QStackedWidget(body);
    m_sectionPages->setObjectName(QStringLiteral("configSectionPages"));
    m_sectionPages->addWidget(buildComputeTab());
    m_diskPage = buildDiskTab();
    m_sectionPages->addWidget(m_diskPage);
    m_sectionPages->addWidget(buildSnapshotTab());
    m_sectionPages->addWidget(buildNetworkTab());
    m_sectionPages->addWidget(buildBootTab());
    m_sectionPages->addWidget(buildDisplayTab());
    connect(m_sectionList, &QListWidget::currentRowChanged,
            m_sectionPages, &QStackedWidget::setCurrentIndex);

    m_bodySplitter = body;
    body->addWidget(m_sectionList);
    // 右侧内容收进一张卡片：白色卡片落在灰色页面上，层级一眼可见。
    // 原来控件直接摊在对话框底色上，左栏是白底方块、右栏是灰底，两块割裂。
    auto *contentCard = new QFrame(body);
    contentCard->setObjectName(QStringLiteral("configContentCard"));
    auto *contentLayout = new QVBoxLayout(contentCard);
    contentLayout->setContentsMargins(16, 14, 16, 16);
    contentLayout->setSpacing(0);
    contentLayout->addWidget(m_sectionPages);
    body->addWidget(contentCard);
    body->setStretchFactor(0, 0);
    body->setStretchFactor(1, 1);
    body->setChildrenCollapsible(false);
    layout->addWidget(body, 1);

    // ---- 统一事务栏 ----
    auto *bar = new QHBoxLayout;
    m_previewLabel = new QLabel(this);
    m_previewLabel->setWordWrap(true);
    m_applyButton = new QPushButton(tr("应用"), this);
    m_applyButton->setObjectName(QStringLiteral("applyConfig"));
    m_revertButton = new QPushButton(tr("恢复"), this);
    m_revertButton->setObjectName(QStringLiteral("revertConfig"));
    bar->addWidget(m_previewLabel, 1);
    bar->addWidget(m_revertButton);
    bar->addWidget(m_applyButton);
    layout->addLayout(bar);

    refreshSectionTheme();

    connect(m_applyButton, &QPushButton::clicked, this, &VmDetailPage::applyPending);
    connect(m_revertButton, &QPushButton::clicked, this, &VmDetailPage::revertPending);
    updateTransactionUi();
}

// 说明段落默认折叠：原来三段各两三行的长说明直接摊在页面上，一屏里
// 盖掉了大半真正需要设置的字段。折叠成一行「说明」，需要时点开。
QWidget *VmDetailPage::makeNoteBlock(const QString &text, QWidget *parent)
{
    auto *wrap = new QWidget(parent);
    auto *layout = new QVBoxLayout(wrap);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto *toggle = new QToolButton(wrap);
    toggle->setText(tr("说明"));
    toggle->setCheckable(true);
    toggle->setChecked(false);
    toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggle->setArrowType(Qt::RightArrow);
    toggle->setCursor(Qt::PointingHandCursor);
    QFont toggleFont = toggle->font();
    toggleFont.setPointSizeF(toggleFont.pointSizeF() - 0.5);
    toggle->setFont(toggleFont);
    toggle->setObjectName(QStringLiteral("configNoteToggle"));

    auto *body = new QLabel(text, wrap);
    body->setObjectName(QStringLiteral("configNoteBody"));
    body->setWordWrap(true);
    body->setVisible(false);

    connect(toggle, &QToolButton::toggled, body, &QWidget::setVisible);
    connect(toggle, &QToolButton::toggled, toggle, [toggle](bool on) {
        toggle->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
    });

    layout->addWidget(toggle);
    layout->addWidget(body);
    return wrap;
}

void VmDetailPage::refreshSectionTheme()
{
    if (!m_sectionList)
        return;
    // QSS 的 palette() 关键字在 DTK 主题切换时不会随控件 palette 更新，
    // 导致暗色下左栏仍是白底。这里按令牌现取现用，主题切换时重刷。
    // 主题判定走调色板亮度：QWidget 的调色板随 DTK 主题实时更新，
    // 而这个文件也被测试目标编译（那边没有 DTK 头文件路径），不必依赖 DGuiApplicationHelper。
    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    const uitokens::Theme theme = dark ? uitokens::Theme::Dark : uitokens::Theme::Light;
    const auto role = [theme](uitokens::Role r) { return uitokens::roleColor(theme, r); };

    const QString pageBg = role(uitokens::Role::Bg);
    const QString surface = role(uitokens::Role::Surface);
    const QString surface3 = role(uitokens::Role::Surface3);
    const QString textPrimary = role(uitokens::Role::TextPrimary);
    const QString textSecondary = role(uitokens::Role::TextSecondary);
    const QString textTertiary = role(uitokens::Role::TextTertiary);
    const QString brand = role(uitokens::Role::Brand);
    // 亮色下品牌色是深青，选中项配白字；暗色下品牌是浅薄荷，得配深字。
    const QString onBrand = dark ? QStringLiteral("#0d1512") : QStringLiteral("#ffffff");

    // 左侧导航：与内容卡分层——导航是页面底色，选中项是品牌色块。
    m_sectionList->setStyleSheet(QStringLiteral(
        "#configSectionList { background-color: %1; color: %2; border: none; }"
        "QListWidget::item { padding: 8px 10px; border-radius: 6px; color: %2; }"
        "QListWidget::item:hover { background-color: %3; }"
        "QListWidget::item:selected { background-color: %4; color: %5; }")
        .arg(pageBg, textPrimary, surface3, brand, onBrand));

    // 右侧内容卡：白色卡片 + 细边 + 圆角；分节页面透明，卡片底露出来。
    if (auto *card = findChild<QFrame *>(QStringLiteral("configContentCard"))) {
        card->setStyleSheet(QStringLiteral(
            "QFrame#configContentCard { background-color: %1; border: 1px solid %2;"
            " border-radius: 12px; }"
            "QWidget#configTabPage, QWidget#diskTab { background-color: transparent; }"
            "QScrollArea#configScroll, QScrollArea#configScroll > QWidget > QWidget"
            " { background: transparent; }"
            "QWidget#configSectionPages { background: transparent; }")
            .arg(surface, surface3));
    }

    // 块之间的分隔线：一条 1px 的细线，颜色用三级表面色。
    for (QFrame *line : findChildren<QFrame *>(QStringLiteral("configSeparator"))) {
        line->setStyleSheet(QStringLiteral(
            "QFrame#configSeparator { background-color: %1; border: none; max-height: 1px; }")
            .arg(surface3));
    }
    // 分节内的小标题：加粗一级文字。
    for (QLabel *label : findChildren<QLabel *>(QStringLiteral("configSubTitle"))) {
        QFont font = label->font();
        font.setBold(true);
        font.setPointSizeF(font.pointSizeF() + 0.5);
        label->setFont(font);
        label->setStyleSheet(QStringLiteral("color: %1;").arg(textPrimary));
    }
    // 字段标签次一级，字段值一级。
    for (QLabel *label : findChildren<QLabel *>(QStringLiteral("configFieldLabel"))) {
        label->setStyleSheet(QStringLiteral("color: %1;").arg(textSecondary));
    }
    for (QLabel *label : findChildren<QLabel *>(QStringLiteral("configFieldValue"))) {
        label->setStyleSheet(QStringLiteral("color: %1;").arg(textPrimary));
    }
    // 折叠说明：标题是次要色，展开正文也是次要色（比正文弱一档）。
    for (QToolButton *toggle : findChildren<QToolButton *>(QStringLiteral("configNoteToggle"))) {
        toggle->setStyleSheet(QStringLiteral(
            "QToolButton#configNoteToggle { border: none; padding: 0; color: %1; }"
            "QToolButton#configNoteToggle:hover { color: %2; }")
            .arg(textSecondary, brand));
    }
    for (QLabel *label : findChildren<QLabel *>(QStringLiteral("configNoteBody"))) {
        QFont font = label->font();
        font.setPointSizeF(font.pointSizeF() - 0.5);
        label->setFont(font);
        label->setStyleSheet(QStringLiteral("color: %1;").arg(textSecondary));
    }
    // 只读路径：无边框、无底色的字段，配三级占位文字。
    for (QLineEdit *edit : findChildren<QLineEdit *>(QStringLiteral("configPathField"))) {
        edit->setStyleSheet(QStringLiteral(
            "QLineEdit#configPathField { border: none; background: transparent;"
            " color: %1; padding: 2px 0; }"
            "QLineEdit#configPathField:focus { border: none; }")
            .arg(textPrimary));
        edit->setPlaceholderText(tr("未配置"));
    }
    // 「删除共享」是破坏性操作，用危险色描边，与普通按钮区分开。
    for (QPushButton *button : findChildren<QPushButton *>(QStringLiteral("smbRemoveShare"))) {
        button->setStyleSheet(QStringLiteral(
            "QPushButton#smbRemoveShare { color: %1; border: 1px solid %1;"
            " border-radius: 6px; padding: 4px 12px; }")
            .arg(role(uitokens::Role::Danger)));
    }
}

void VmDetailPage::alignSplitterSlots()
{
    // QSplitter 按 sizeHint 分配槽位：QListWidget 的默认 sizeHint 宽 256，
    // 而导航固定 132，于是多出的 124px 变成导航与内容卡之间的一条死空白，
    // 同时把右侧内容卡挤窄（内容需要 592，窄了就横向裁掉按钮）。
    // 与虚拟机列表页同一个根因、同一套修法。
    if (!m_bodySplitter || !m_sectionList)
        return;
    const int navWidth = m_sectionList->width();
    QList<int> sizes = m_bodySplitter->sizes();
    if (sizes.size() >= 2 && sizes.at(0) != navWidth) {
        const int delta = sizes.at(0) - navWidth;
        sizes[0] = navWidth;
        sizes[1] = qMax(200, sizes.at(1) + delta);
        m_bodySplitter->setSizes(sizes);
    }
}

void VmDetailPage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    alignSplitterSlots();
}

void VmDetailPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    // 首次显示时布局才真正算得出 splitter 的槽位，这时再纠正一次。
    alignSplitterSlots();
}

void VmDetailPage::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    // setStyleSheet 会触发 StyleChange，只响应 PaletteChange 避免递归。
    if (event->type() == QEvent::PaletteChange)
        refreshSectionTheme();
}

QString VmDetailPage::domainName() const
{
    return m_domainName;
}

QWidget *VmDetailPage::buildComputeTab()
{
    auto *page = new QWidget(this);
    page->setObjectName(QStringLiteral("configTabPage"));
    auto *layout = new QVBoxLayout(page);
    auto *form = new QFormLayout;
    // 字段不再被拉满整行：默认的 AllNonFixedFieldsGrow 会把输入框撑到卡片右缘，
    // 看起来像一张被扯开的表格；改成按内容宽度排布，右缘留白。
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(9);

    const int hostCores = qMax(1, QThread::idealThreadCount());
    const qint64 hostMiB = qMax<qint64>(512, hostMemoryMiB());

    m_vcpuSpin = new QSpinBox(page);
    m_vcpuSpin->setObjectName(QStringLiteral("vcpuSpin"));
    m_vcpuSpin->setRange(1, hostCores);
    m_vcpuSpin->setSuffix(tr(" 核"));
    m_vcpuSpin->setFixedWidth(150);
    m_memorySpin = new QSpinBox(page);
    m_memorySpin->setObjectName(QStringLiteral("memorySpin"));
    m_memorySpin->setRange(256, int(hostMiB));
    m_memorySpin->setSingleStep(256);
    m_memorySpin->setSuffix(tr(" MiB"));
    m_memorySpin->setFixedWidth(150);
    m_firmwareValue = new QLabel(QStringLiteral("-"), page);
    m_noteValue = new QLabel(QStringLiteral("-"), page);
    m_noteValue->setWordWrap(true);

    form->addRow(tr("CPU 核心数"), m_vcpuSpin);
    form->addRow(tr("内存"), m_memorySpin);
    form->addRow(tr("固件"), m_firmwareValue);
    form->addRow(tr("备注"), m_noteValue);
    layout->addLayout(form);

    m_computeHint = new QLabel(page);
    m_computeHint->setWordWrap(true);
    layout->addWidget(m_computeHint);
    layout->addStretch();

    connect(m_vcpuSpin, &QSpinBox::valueChanged, this, [this](int value) {
        m_transaction.setPending(QStringLiteral("vcpu"), QString::number(value));
        updateTransactionUi();
    });
    connect(m_memorySpin, &QSpinBox::valueChanged, this, [this](int value) {
        m_transaction.setPending(QStringLiteral("memory"), QString::number(value));
        updateTransactionUi();
    });
    return page;
}

QWidget *VmDetailPage::buildDiskTab()
{
    auto *page = new QWidget(this);
    page->setObjectName(QStringLiteral("diskTab"));
    // M3a-⑨：磁盘页接收 ISO 拖拽，具体事件由 eventFilter 处理。
    page->setAcceptDrops(true);
    page->installEventFilter(this);
    auto *layout = new QVBoxLayout(page);

    m_diskTable = new QTableWidget(page);
    m_diskTable->setObjectName(QStringLiteral("diskTable"));
    m_diskTable->setAcceptDrops(false);
    m_diskTable->viewport()->setAcceptDrops(false);
    m_diskTable->setColumnCount(8);
    m_diskTable->setHorizontalHeaderLabels(
        {tr("设备"), tr("类型"), tr("总线"), tr("格式"), tr("容量"),
         tr("已用"), tr("discard"), tr("路径")});
    m_diskTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_diskTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_diskTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_diskTable->verticalHeader()->setVisible(false);
    m_diskTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_diskTable->horizontalHeader()->setSectionResizeMode(7, QHeaderView::Stretch);
    layout->addWidget(m_diskTable, 1);

    // 4×2 网格：详情栏 620px 内 8 个按钮排一行必然截断（「插入 ISO…」曾显示成「入 ISC」）。
    auto *buttons = new QGridLayout;
    buttons->setHorizontalSpacing(6);
    buttons->setVerticalSpacing(6);
    auto *refresh = new QPushButton(tr("刷新"), page);
    m_resizeDiskButton = new QPushButton(tr("扩容…"), page);
    m_resizeDiskButton->setObjectName(QStringLiteral("resizeDisk"));
    m_migrateButton = new QPushButton(tr("迁移存储…"), page);
    m_migrateButton->setObjectName(QStringLiteral("migrateStorage"));
    m_addDiskButton = new QPushButton(tr("添加磁盘…"), page);
    m_addDiskButton->setObjectName(QStringLiteral("addDisk"));
    m_removeDiskButton = new QPushButton(tr("移除磁盘"), page);
    m_removeDiskButton->setObjectName(QStringLiteral("removeDisk"));
    m_ejectButton = new QPushButton(tr("弹出光驱"), page);
    m_ejectButton->setObjectName(QStringLiteral("ejectMedia"));
    m_insertButton = new QPushButton(tr("插入 ISO…"), page);
    m_insertButton->setObjectName(QStringLiteral("insertMedia"));
    m_exportButton = new QPushButton(tr("备份导出…"), page);
    m_exportButton->setObjectName(QStringLiteral("exportDisks"));
    buttons->addWidget(refresh, 0, 0);
    buttons->addWidget(m_resizeDiskButton, 0, 1);
    buttons->addWidget(m_migrateButton, 0, 2);
    buttons->addWidget(m_addDiskButton, 0, 3);
    buttons->addWidget(m_removeDiskButton, 1, 0);
    buttons->addWidget(m_ejectButton, 1, 1);
    buttons->addWidget(m_insertButton, 1, 2);
    buttons->addWidget(m_exportButton, 1, 3);
    layout->addLayout(buttons);

    // 1.3.5：内联 ISO 选择面板——「插入 ISO…」不再直接弹系统文件对话框，
    // 先从 ISO 库（扫描目录 + 池内卷）里页内挑选；「浏览文件…」仅作兜底。
    m_isoPanel = new QWidget(page);
    m_isoPanel->setObjectName(QStringLiteral("isoInsertPanel"));
    m_isoPanel->hide();
    auto *panelLayout = new QVBoxLayout(m_isoPanel);
    panelLayout->setContentsMargins(0, 4, 0, 4);
    panelLayout->setSpacing(6);

    auto *panelTools = new QHBoxLayout;
    panelTools->addWidget(new QLabel(tr("ISO 库"), m_isoPanel));
    m_isoSearch = new QLineEdit(m_isoPanel);
    m_isoSearch->setObjectName(QStringLiteral("isoInsertSearch"));
    m_isoSearch->setPlaceholderText(tr("搜索 ISO 文件名…"));
    m_isoSearch->setClearButtonEnabled(true);
    auto *isoRefresh = new QPushButton(tr("刷新"), m_isoPanel);
    auto *isoBrowse = new QPushButton(tr("浏览…"), m_isoPanel);
    isoBrowse->setObjectName(QStringLiteral("isoInsertBrowse"));
    isoBrowse->setToolTip(tr("ISO 不在库中时，用系统文件对话框手动选择"));
    auto *isoInsert = new QPushButton(tr("插入"), m_isoPanel);
    isoInsert->setObjectName(QStringLiteral("isoInsertApply"));
    auto *isoCollapse = new QToolButton(m_isoPanel);
    isoCollapse->setText(QStringLiteral("›"));
    isoCollapse->setAutoRaise(true);
    isoCollapse->setToolTip(tr("收起 ISO 选择"));
    panelTools->addWidget(m_isoSearch, 1);
    panelTools->addWidget(isoRefresh);
    panelTools->addWidget(isoBrowse);
    panelTools->addWidget(isoInsert);
    panelTools->addWidget(isoCollapse);
    panelLayout->addLayout(panelTools);

    m_isoList = new QListWidget(m_isoPanel);
    m_isoList->setObjectName(QStringLiteral("isoInsertList"));
    m_isoList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_isoList->setMaximumHeight(120);
    panelLayout->addWidget(m_isoList);
    layout->addWidget(m_isoPanel);
    // 面板显示即刷新候选（避免「展开后空白」；eventFilter 里处理 Show 事件）。
    m_isoPanel->installEventFilter(this);

    connect(isoRefresh, &QPushButton::clicked, this, &VmDetailPage::refreshIsoCandidates);
    connect(isoBrowse, &QPushButton::clicked, this, &VmDetailPage::browseIso);
    connect(isoInsert, &QPushButton::clicked, this, &VmDetailPage::insertSelectedIso);
    connect(m_isoList, &QListWidget::itemDoubleClicked,
            this, &VmDetailPage::insertSelectedIso);
    connect(m_isoSearch, &QLineEdit::textChanged, this, [this] { refreshIsoCandidates(); });
    connect(isoCollapse, &QToolButton::clicked, this, [this] {
        if (m_isoPanel)
            m_isoPanel->hide();
    });

    m_discardHint = new QLabel(page);
    m_discardHint->setWordWrap(true);
    layout->addWidget(m_discardHint);

    auto *guidance = new QLabel(
        tr("扩容后需在 guest 内扩展分区/文件系统：deepin 磁盘管理器、Windows 磁盘管理，"
           "或在 Linux 中执行 growpart + resize2fs/xfs_growfs。"),
        page);
    guidance->setWordWrap(true);
    layout->addWidget(guidance);

    connect(refresh, &QPushButton::clicked, this, &VmDetailPage::refreshRequested);
    connect(m_resizeDiskButton, &QPushButton::clicked, this, &VmDetailPage::resizeSelectedDisk);
    connect(m_migrateButton, &QPushButton::clicked, this, &VmDetailPage::migrateDisks);
    connect(m_addDiskButton, &QPushButton::clicked, this, &VmDetailPage::addDisk);
    connect(m_removeDiskButton, &QPushButton::clicked, this, &VmDetailPage::removeDisk);
    connect(m_ejectButton, &QPushButton::clicked, this, &VmDetailPage::ejectMedia);
    connect(m_insertButton, &QPushButton::clicked, this, &VmDetailPage::insertMedia);
    connect(m_exportButton, &QPushButton::clicked, this, &VmDetailPage::exportDisks);
    connect(m_diskTable, &QTableWidget::itemSelectionChanged,
            this, &VmDetailPage::updateDiskActions);
    return page;
}

QWidget *VmDetailPage::buildSnapshotTab()
{
    auto *page = new QWidget(this);
    page->setObjectName(QStringLiteral("configTabPage"));
    auto *layout = new QVBoxLayout(page);

    m_gateBanner = new QLabel(page);
    m_gateBanner->setObjectName(QStringLiteral("gateBanner"));
    m_gateBanner->setWordWrap(true);
    layout->addWidget(m_gateBanner);

    m_snapshotModel = new QStandardItemModel(this);
    m_snapshotModel->setHorizontalHeaderLabels(
        {tr("名称"), tr("创建时间"), tr("描述")});
    m_snapshotView = new QTreeView(page);
    m_snapshotView->setObjectName(QStringLiteral("snapshotTree"));
    m_snapshotView->setModel(m_snapshotModel);
    m_snapshotView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_snapshotView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_snapshotView->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_snapshotView->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_snapshotView->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    layout->addWidget(m_snapshotView, 1);

    auto *buttons = new QHBoxLayout;
    m_createSnapshot = new QPushButton(tr("创建快照"), page);
    m_createSnapshot->setObjectName(QStringLiteral("createSnapshot"));
    m_revertSnapshot = new QPushButton(tr("回滚"), page);
    m_deleteSnapshot = new QPushButton(tr("删除"), page);
    m_probeButton = new QPushButton(tr("检测快照能力"), page);
    m_probeButton->setObjectName(QStringLiteral("probeSnapshot"));
    buttons->addWidget(m_createSnapshot);
    buttons->addWidget(m_revertSnapshot);
    buttons->addWidget(m_deleteSnapshot);
    buttons->addWidget(m_probeButton);
    buttons->addStretch();
    layout->addLayout(buttons);

    m_snapshotHint = new QLabel(
        tr("提示：快照不是备份；快照链越深性能越差。cdrom/ISO 不参与快照。"), page);
    m_snapshotHint->setWordWrap(true);
    layout->addWidget(m_snapshotHint);

    connect(m_createSnapshot, &QPushButton::clicked, this, &VmDetailPage::createSnapshot);
    connect(m_revertSnapshot, &QPushButton::clicked, this, &VmDetailPage::revertSelectedSnapshot);
    connect(m_deleteSnapshot, &QPushButton::clicked, this, &VmDetailPage::deleteSelectedSnapshot);
    connect(m_probeButton, &QPushButton::clicked, this, &VmDetailPage::probeSnapshot);
    connect(m_snapshotView->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &VmDetailPage::updateSnapshotActions);

    return page;
}

QWidget *VmDetailPage::buildNetworkTab()
{
    auto *page = new QWidget(this);
    page->setObjectName(QStringLiteral("configTabPage"));
    auto *layout = new QVBoxLayout(page);

    auto *natTitle = new QLabel(tr("上网方式"), page);
    QFont natFont = natTitle->font();
    natFont.setBold(true);
    natTitle->setFont(natFont);
    layout->addWidget(natTitle);

    auto *natRow = new QHBoxLayout;
    m_natButton = new QPushButton(tr("一键接入 NAT（能上网，推荐）"), page);
    m_natButton->setObjectName(QStringLiteral("connectNat"));
    m_natStatus = new QLabel(tr("正在读取网络状态…"), page);
    m_natStatus->setObjectName(QStringLiteral("natStatus"));
    m_natStatus->setWordWrap(true);
    natRow->addWidget(m_natButton);
    natRow->addWidget(m_natStatus, 1);
    layout->addLayout(natRow);

    auto *hostOnlyRow = new QHBoxLayout;
    m_hostOnlyButton = new QPushButton(tr("接入仅主机（Host-Only，不能上外网）"), page);
    m_hostOnlyButton->setObjectName(QStringLiteral("connectHostOnly"));
    m_hostOnlyButton->setToolTip(
        tr("创建/复用 hostonly0 隔离网络：虚拟机可与本机互通，但无法访问外网。"));
    m_hostOnlyStatus = new QLabel(tr("正在读取网络状态…"), page);
    m_hostOnlyStatus->setObjectName(QStringLiteral("hostOnlyStatus"));
    m_hostOnlyStatus->setWordWrap(true);
    hostOnlyRow->addWidget(m_hostOnlyButton);
    hostOnlyRow->addWidget(m_hostOnlyStatus, 1);
    layout->addLayout(hostOnlyRow);

    auto *bridgeRow = new QHBoxLayout;
    m_bridgeButton = new QPushButton(tr("桥接（局域网可见）"), page);
    m_bridgeButton->setObjectName(QStringLiteral("bridgeButton"));
    m_bridgeButton->setEnabled(false);
    m_bridgeButton->setToolTip(tr("本机无有线物理网卡，桥接已移至二期"));
    auto *bridgeNote = new QLabel(
        tr("宿主仅有无线网卡，无法可靠桥接；桥接入口灰置，二期提供。"), page);
    bridgeNote->setWordWrap(true);
    bridgeRow->addWidget(m_bridgeButton);
    bridgeRow->addWidget(bridgeNote, 1);
    layout->addLayout(bridgeRow);

    m_ipLabel = new QLabel(tr("IP：-"), page);
    m_ipLabel->setObjectName(QStringLiteral("ipLabel"));
    m_ipLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_ipLabel);

    auto *note = new QLabel(tr("高级：网卡增删（一般无需修改）"), page);
    layout->addWidget(note);

    m_nicTable = new QTableWidget(page);
    m_nicTable->setObjectName(QStringLiteral("nicTable"));
    m_nicTable->setColumnCount(5);
    m_nicTable->setHorizontalHeaderLabels(
        {tr("MAC"), tr("型号"), tr("类型"), tr("来源"), tr("IP")});
    m_nicTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_nicTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_nicTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_nicTable->verticalHeader()->setVisible(false);
    m_nicTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_nicTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    layout->addWidget(m_nicTable, 1);

    auto *buttons = new QHBoxLayout;
    m_addNicButton = new QPushButton(tr("添加网卡…"), page);
    m_removeNicButton = new QPushButton(tr("移除网卡"), page);
    buttons->addWidget(m_addNicButton);
    buttons->addWidget(m_removeNicButton);
    buttons->addStretch();
    layout->addLayout(buttons);

    connect(m_natButton, &QPushButton::clicked, this, &VmDetailPage::connectNat);
    connect(m_hostOnlyButton, &QPushButton::clicked, this, &VmDetailPage::connectHostOnly);
    connect(m_addNicButton, &QPushButton::clicked, this, &VmDetailPage::addNic);
    connect(m_removeNicButton, &QPushButton::clicked, this, &VmDetailPage::removeNic);
    connect(m_nicTable, &QTableWidget::itemSelectionChanged,
            this, &VmDetailPage::updateNicActions);
    return page;
}

QWidget *VmDetailPage::buildBootTab()
{
    auto *page = new QWidget(this);
    page->setObjectName(QStringLiteral("configTabPage"));
    auto *layout = new QVBoxLayout(page);

    m_bootList = new QListWidget(page);
    m_bootList->setObjectName(QStringLiteral("bootList"));
    layout->addWidget(m_bootList, 1);

    auto *orderButtons = new QHBoxLayout;
    auto *up = new QPushButton(tr("上移"), page);
    auto *down = new QPushButton(tr("下移"), page);
    m_applyBootButton = new QPushButton(tr("保存引导顺序（重启后生效）"), page);
    orderButtons->addWidget(up);
    orderButtons->addWidget(down);
    orderButtons->addWidget(m_applyBootButton);
    orderButtons->addStretch();
    layout->addLayout(orderButtons);

    m_autostartCheck = new QCheckBox(tr("开机自启（立即生效）"), page);
    m_autostartCheck->setObjectName(QStringLiteral("autostart"));
    layout->addWidget(m_autostartCheck);

    auto *note = new QLabel(
        tr("引导顺序为冷修改，保存后需重启虚拟机生效；自启开关立即写入。"), page);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addStretch();

    connect(up, &QPushButton::clicked, this, [this] {
        const int row = m_bootList->currentRow();
        if (row <= 0)
            return;
        m_bootList->insertItem(row - 1, m_bootList->takeItem(row));
        m_bootList->setCurrentRow(row - 1);
    });
    connect(down, &QPushButton::clicked, this, [this] {
        const int row = m_bootList->currentRow();
        if (row < 0 || row >= m_bootList->count() - 1)
            return;
        m_bootList->insertItem(row + 1, m_bootList->takeItem(row));
        m_bootList->setCurrentRow(row + 1);
    });
    connect(m_applyBootButton, &QPushButton::clicked, this, &VmDetailPage::applyBootOrder);
    connect(m_autostartCheck, &QCheckBox::toggled, this, &VmDetailPage::toggleAutostart);
    return page;
}

QWidget *VmDetailPage::buildDisplayTab()
{
    auto *page = new QWidget(this);
    page->setObjectName(QStringLiteral("configTabPage"));
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    // 两列栅格（标签 | 值），而不是 QFormLayout。
    // 原实现把「显卡型号 / SPICE」addRow 之后立刻 addLayout(form)，
    // 后面「SPICE 共享目录 / SMB 共享目录」又 addRow 回同一个 form，
    // 于是这两行被排到了「文件互通」标题之下、却仍按顶部表单的列宽对齐——
    // 视觉上就是一堆东倒西歪的字段。栅格能保证所有字段共用一条标签列。
    auto *grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(16);
    grid->setVerticalSpacing(9);
    grid->setColumnStretch(0, 0);
    grid->setColumnStretch(1, 1);

    int row = 0;
    const auto addField = [&](const QString &label, QWidget *field) {
        auto *caption = new QLabel(label, page);
        caption->setObjectName(QStringLiteral("configFieldLabel"));
        // 标签列定宽：默认 Preferred 策略会让这一列吃掉全部富余宽度，
        // 值列被推到卡片最右边，中间留下一大片空白。固定 112 后标签紧贴值。
        caption->setFixedWidth(100);
        caption->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        grid->addWidget(caption, row, 0, Qt::AlignLeft | Qt::AlignVCenter);
        grid->addWidget(field, row, 1);
        ++row;
    };
    bool firstBlock = true;
    const auto addBlockTitle = [&](const QString &title) {
        // 块之间加一条细分隔线，扫读时能看出「显卡 / 文件互通 / 客机工具」是三件事。
        // 第一个块不加：卡片顶部本来就有边，再一道线就成了双线。
        if (!firstBlock) {
            auto *separator = new QFrame(page);
            separator->setObjectName(QStringLiteral("configSeparator"));
            separator->setFrameShape(QFrame::HLine);
            separator->setFixedHeight(1);
            grid->addWidget(separator, row, 0, 1, 2);
            ++row;
        }
        firstBlock = false;

        auto *titleLabel = new QLabel(title, page);
        titleLabel->setObjectName(QStringLiteral("configSubTitle"));
        grid->addWidget(titleLabel, row, 0, 1, 2, Qt::AlignLeft);
        ++row;
    };
    // 动作行、状态行、说明都放进「值列」，与它描述的字段左边缘对齐。
    const auto addValue = [&](QWidget *widget) {
        // 不加对齐约束：带对齐的控件不会撑满格子，wordWrap 的标签就按不到列宽，
        // 结果是「尚未下载 Windows 客机工具盘…」被截成「尚未下载 Windows 客」。
        grid->addWidget(widget, row, 1);
        ++row;
    };

    // ---------------- 显卡 ----------------
    addBlockTitle(tr("显卡"));

    m_videoCombo = new QComboBox(page);
    m_videoCombo->setObjectName(QStringLiteral("videoCombo"));
    for (const QString &model : vmconfiglogic::videoModels())
        m_videoCombo->addItem(model);
    m_videoCombo->setFixedWidth(180);
    addField(tr("型号"), m_videoCombo);

    m_spiceInfo = new QLabel(QStringLiteral("-"), page);
    m_spiceInfo->setWordWrap(true);
    m_spiceInfo->setObjectName(QStringLiteral("configFieldValue"));
    addField(tr("SPICE"), m_spiceInfo);

    auto *videoActions = new QHBoxLayout;
    videoActions->setSpacing(8);
    m_openDisplayButton = new QPushButton(tr("打开显示"), page);
    m_openDisplayButton->setObjectName(QStringLiteral("openDisplay"));
    m_applyVideoButton = new QPushButton(tr("保存显卡（重启后生效）"), page);
    m_applyVideoButton->setObjectName(QStringLiteral("applyVideo"));
    videoActions->addWidget(m_openDisplayButton);
    videoActions->addWidget(m_applyVideoButton);
    videoActions->addStretch();
    auto *videoActionsBox = new QWidget(page);
    videoActionsBox->setLayout(videoActions);
    addValue(videoActionsBox);

    addValue(makeNoteBlock(
        tr("剪贴板、自动分辨率与声音需要 guest 内安装 vdagent（Linux）或 virtio-win 工具"
           "（Windows）；宿主侧通道已在模板中内置。"),
        page));

    // ---------------- 文件互通 ----------------
    addBlockTitle(tr("文件互通"));

    auto *spiceRow = new QWidget(page);
    auto *spiceLayout = new QHBoxLayout(spiceRow);
    spiceLayout->setContentsMargins(0, 0, 0, 0);
    spiceLayout->setSpacing(8);
    m_sharedFolderEdit = new QLineEdit(spiceRow);
    m_sharedFolderEdit->setObjectName(QStringLiteral("configPathField"));
    m_sharedFolderEdit->setReadOnly(true);
    m_sharedFolderEdit->setPlaceholderText(tr("未配置"));
    auto *chooseShare = new QPushButton(tr("选择目录…"), spiceRow);
    auto *clearShare = new QPushButton(tr("清除"), spiceRow);
    spiceLayout->addWidget(m_sharedFolderEdit, 1);
    spiceLayout->addWidget(chooseShare);
    spiceLayout->addWidget(clearShare);
    addField(tr("SPICE 共享目录"), spiceRow);

    auto *smbRow = new QWidget(page);
    auto *smbLayout = new QHBoxLayout(smbRow);
    smbLayout->setContentsMargins(0, 0, 0, 0);
    smbLayout->setSpacing(8);
    m_smbFolderEdit = new QLineEdit(smbRow);
    m_smbFolderEdit->setObjectName(QStringLiteral("configPathField"));
    m_smbFolderEdit->setReadOnly(true);
    m_smbFolderEdit->setPlaceholderText(tr("未配置"));
    auto *chooseSmb = new QPushButton(tr("选择目录…"), smbRow);
    smbLayout->addWidget(m_smbFolderEdit, 1);
    smbLayout->addWidget(chooseSmb);
    addField(tr("SMB 共享目录"), smbRow);

    auto *smbActions = new QHBoxLayout;
    smbActions->setSpacing(8);
    m_smbReadOnly = new QCheckBox(tr("只读（客机只能读取）"), page);
    m_smbCreateButton = new QPushButton(tr("创建/更新共享"), page);
    m_smbCreateButton->setObjectName(QStringLiteral("smbCreateShare"));
    m_smbRemoveButton = new QPushButton(tr("删除共享"), page);
    m_smbRemoveButton->setObjectName(QStringLiteral("smbRemoveShare"));
    smbActions->addWidget(m_smbReadOnly);
    smbActions->addSpacing(12);
    smbActions->addWidget(m_smbCreateButton);
    smbActions->addWidget(m_smbRemoveButton);
    smbActions->addStretch();
    auto *smbActionsBox = new QWidget(page);
    smbActionsBox->setLayout(smbActions);
    addValue(smbActionsBox);

    m_smbUrlLabel = new QLabel(page);
    m_smbUrlLabel->setObjectName(QStringLiteral("configFieldValue"));
    m_smbUrlLabel->setWordWrap(true);
    m_smbUrlLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_smbUrlLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    addValue(m_smbUrlLabel);

    addValue(makeNoteBlock(
        tr("SPICE 共享目录通过 virt-viewer 的文件通道提供给客机：Linux 客机需安装 "
           "spice-vdagent（剪贴板）和 spice-webdavd（共享目录）；Windows 客机需安装 "
           "spice-guest-tools（剪贴板/自动分辨率）和 spice-webdavd（共享目录，两者是独立安装包）。"
           "也可直接把文件拖入显示窗口传输。SMB 共享适合 Windows 98/XP 等无 SPICE 工具的系统："
           "创建后按上方地址在客机中映射网络驱动器。"),
        page));

    // ---------------- 客机工具 ----------------
    addBlockTitle(tr("客机工具"));

    auto *toolsActions = new QHBoxLayout;
    toolsActions->setSpacing(8);
    m_windowsToolsButton = new QPushButton(tr("下载 Windows 工具…"), page);
    m_windowsToolsButton->setObjectName(QStringLiteral("downloadGuestTools"));
    m_linuxToolsButton = new QPushButton(tr("复制 Linux 命令"), page);
    m_checkToolsButton = new QPushButton(tr("检查工具更新"), page);
    toolsActions->addWidget(m_windowsToolsButton);
    toolsActions->addWidget(m_checkToolsButton);
    toolsActions->addWidget(m_linuxToolsButton);
    toolsActions->addStretch();
    auto *toolsActionsBox = new QWidget(page);
    toolsActionsBox->setLayout(toolsActions);
    addValue(toolsActionsBox);

    m_toolsStatusLabel = new QLabel(page);
    m_toolsStatusLabel->setObjectName(QStringLiteral("configFieldValue"));
    m_toolsStatusLabel->setWordWrap(true);
    m_toolsStatusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_toolsStatusLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    addValue(m_toolsStatusLabel);

    addValue(makeNoteBlock(
        tr("Windows 客机工具盘包含 spice-guest-tools（剪贴板/自动分辨率）和 "
           "spice-webdavd（共享目录）安装包，挂载后在客机光驱中依次运行即可，需 Windows 7 及以上；"
           "Windows 98/XP 不支持。Linux 客机请复制命令到客机终端执行。"),
        page));

    layout->addLayout(grid);
    layout->addStretch();

    connect(chooseShare, &QPushButton::clicked, this, &VmDetailPage::chooseSharedFolder);
    connect(clearShare, &QPushButton::clicked, this, &VmDetailPage::clearSharedFolder);
    connect(chooseSmb, &QPushButton::clicked, this, &VmDetailPage::chooseSmbFolder);
    connect(m_smbCreateButton, &QPushButton::clicked, this, &VmDetailPage::createSmbShare);
    connect(m_smbRemoveButton, &QPushButton::clicked, this, &VmDetailPage::removeSmbShare);
    connect(m_windowsToolsButton, &QPushButton::clicked, this, &VmDetailPage::downloadWindowsTools);
    connect(m_checkToolsButton, &QPushButton::clicked, this, &VmDetailPage::checkToolsUpdate);
    connect(m_linuxToolsButton, &QPushButton::clicked, this, &VmDetailPage::copyLinuxToolsCommand);

    connect(m_applyVideoButton, &QPushButton::clicked, this, &VmDetailPage::applyVideo);
    connect(m_openDisplayButton, &QPushButton::clicked, this, &VmDetailPage::openDisplay);
    refreshShareUi();
    refreshToolsUi();
    return page;
}

void VmDetailPage::setDetail(const QString &name, const libvirtdata::DomainDetail &detail)
{
    if (name != m_domainName)
        return;

    m_detail = detail;
    m_detailLoaded = true;
    m_stateLabel->setText(vmstate::text(detail.state));
    m_firmwareValue->setText(firmwareText(detail.uefi));
    m_noteValue->setText(detail.note.isEmpty() ? tr("（无）") : detail.note);

    m_diskTable->setRowCount(detail.disks.size());
    bool anyDiscard = false;
    bool qcow2WithoutDiscard = false;
    for (int row = 0; row < detail.disks.size(); ++row) {
        const libvirtdata::DiskInfo &disk = detail.disks.at(row);
        const QString kind = disk.device == QLatin1String("cdrom") ? tr("光驱") : tr("磁盘");
        const QString discard = disk.device == QLatin1String("disk")
            ? (disk.discard ? tr("已启用") : tr("未启用"))
            : QStringLiteral("-");
        const QStringList cells{
            disk.target,
            kind,
            disk.bus,
            disk.format,
            QStringLiteral("%1 GiB").arg(disk.capacityGiB),
            QStringLiteral("%1 GiB").arg(disk.allocationGiB),
            discard,
            disk.path,
        };
        for (int column = 0; column < cells.size(); ++column) {
            auto *item = new QTableWidgetItem(cells.at(column));
            item->setData(Qt::UserRole, row);
            m_diskTable->setItem(row, column, item);
        }
        if (disk.device == QLatin1String("disk")) {
            anyDiscard = anyDiscard || disk.discard;
            if (disk.format == QLatin1String("qcow2") && !disk.discard)
                qcow2WithoutDiscard = true;
        }
    }

    if (qcow2WithoutDiscard) {
        m_discardHint->setText(
            tr("部分 qcow2 磁盘未启用 discard=unmap，guest 内 fstrim 无法回收宿主空间；"
               "需要回收时请重建磁盘（后续批次提供）。"));
        m_discardHint->setStyleSheet(uitokens::errorTextStyle());
    } else if (anyDiscard) {
        m_discardHint->setText(
            tr("qcow2 磁盘已启用 discard=unmap：guest 内执行 fstrim 后，宿主实际占用可下降。"));
        m_discardHint->setStyleSheet(QString());
    } else {
        m_discardHint->setText(tr("未发现可展示的磁盘设备。"));
        m_discardHint->setStyleSheet(QString());
    }
    updateDiskActions();

    // 网络网卡列表
    m_nicTable->setRowCount(detail.nics.size());
    for (int row = 0; row < detail.nics.size(); ++row) {
        const libvirtdata::NicInfo &nic = detail.nics.at(row);
        const QStringList cells{nic.mac, nic.model, nic.type, nic.source, nic.ip};
        for (int column = 0; column < cells.size(); ++column) {
            auto *item = new QTableWidgetItem(cells.at(column));
            item->setData(Qt::UserRole, nic.mac);
            m_nicTable->setItem(row, column, item);
        }
    }
    updateNicActions();

    bool natConnected = false;
    bool hostOnlyConnected = false;
    for (const libvirtdata::NicInfo &nic : detail.nics) {
        if (nic.type != QLatin1String("network"))
            continue;
        if (nic.source == QLatin1String("default"))
            natConnected = true;
        else if (nic.source == QLatin1String("hostonly0"))
            hostOnlyConnected = true;
    }
    m_natStatus->setText(natConnected ? tr("已接入 default NAT 网络（可上外网）")
                                      : tr("未接入 default NAT 网络"));
    m_natStatus->setStyleSheet(natConnected ? uitokens::successTextStyle()
                                            : QString());
    m_hostOnlyStatus->setText(
        hostOnlyConnected ? tr("已接入仅主机网络 hostonly0（与宿主互通，不能上外网）")
                          : tr("未接入仅主机网络"));
    m_hostOnlyStatus->setStyleSheet(hostOnlyConnected ? uitokens::successTextStyle()
                                                      : QString());

    // 逐网卡展示租约 IP；无租约时区分「未运行」与「运行中未获取」。
    QStringList ipParts;
    for (const libvirtdata::NicInfo &nic : detail.nics) {
        if (!nic.ip.isEmpty())
            ipParts << tr("%1：%2").arg(nic.source, nic.ip);
    }
    if (!ipParts.isEmpty()) {
        m_ipLabel->setText(tr("IP：%1").arg(ipParts.join(tr("；"))));
    } else if (detail.ip.isEmpty()) {
        const bool running = detail.state == vmstate::PowerState::Running
                             || detail.state == vmstate::PowerState::Paused;
        m_ipLabel->setText(running ? tr("IP：未获取（等待 DHCP 租约）")
                                   : tr("IP：虚拟机未运行"));
    } else {
        m_ipLabel->setText(tr("IP：%1").arg(detail.ip));
    }

    // 引导顺序与自启
    m_bootList->clear();
    QStringList order = detail.bootOrder;
    if (order.isEmpty())
        order << QStringLiteral("hd");
    for (const QString &device : order) {
        auto *item = new QListWidgetItem(bootDeviceText(device));
        item->setData(Qt::UserRole, device);
        m_bootList->addItem(item);
    }
    {
        const QSignalBlocker blocker(m_autostartCheck);
        m_autostartCheck->setChecked(detail.autostart);
    }

    // 显示
    if (!detail.videoModel.isEmpty()) {
        int index = m_videoCombo->findText(detail.videoModel);
        if (index < 0) {
            m_videoCombo->addItem(detail.videoModel);
            index = m_videoCombo->count() - 1;
        }
        m_videoCombo->setCurrentIndex(index);
    }
    m_spiceInfo->setText(
        detail.spice
            ? tr("已启用 SPICE：监听 %1，端口 %2")
                  .arg(detail.spiceListen.isEmpty() ? QStringLiteral("127.0.0.1")
                                                    : detail.spiceListen)
                  .arg(detail.spicePort)
            : tr("未配置 SPICE"));

    refreshComputeInputs();
    updateGating();
    updateSnapshotActions();
}

void VmDetailPage::setSnapshots(const QString &name,
                                const QVector<libvirtdata::SnapshotInfo> &snapshots)
{
    if (name != m_domainName)
        return;
    m_snapshots = snapshots;
    rebuildSnapshotTree();
    updateSnapshotActions();
}

void VmDetailPage::showResult(bool ok, const QString &message)
{
    if (m_progress) {
        m_progress->close();
        m_progress->deleteLater();
        m_progress = nullptr;
    }
    if (m_probePending) {
        m_probePending = false;
        m_probeAllowed = ok;
        m_probeDenied = !ok;
        m_probeReason = message;
        updateGating();
        updateSnapshotActions();
    }
    m_status->setText(message);
    m_status->setStyleSheet(ok ? uitokens::successTextStyle()
                               : uitokens::errorTextStyle());
    if (ok) {
        m_status->setToolTip(QString());
    } else {
        const errorl10n::Result translated = errorl10n::translate(message);
        m_status->setText(translated.message);
        m_status->setToolTip(translated.mapped && translated.detail != translated.message
                                 ? tr("原文：%1").arg(translated.detail)
                                 : QString());
    }
    if (ok && m_pendingApply) {
        m_transaction.markApplied();
        m_pendingApply = false;
    } else if (!ok) {
        m_pendingApply = false;
    }
    updateTransactionUi();
    if (ok)
        emit refreshRequested();
}

void VmDetailPage::setPools(const QVector<libvirtdata::PoolDetail> &pools)
{
    m_pools = pools;
    updateDiskActions();
}

void VmDetailPage::showCopyProgress(int percent, const QString &message)
{
    if (!m_progress)
        return;
    m_progress->setValue(qBound(0, percent, 100));
    if (!message.isEmpty())
        m_progress->setLabelText(message);
}

void VmDetailPage::beginCopy(const QString &label)
{
    if (m_progress) {
        m_progress->close();
        m_progress->deleteLater();
    }
    auto *dialog = new QProgressDialog(label, tr("取消"), 0, 100, this);
    dialog->setWindowTitle(label);
    dialog->setWindowModality(Qt::WindowModal);
    dialog->setMinimumDuration(0);
    dialog->setAutoClose(false);
    dialog->setAutoReset(false);
    connect(dialog, &QProgressDialog::canceled, this, [this] {
        if (m_service)
            m_service->cancelCopy();
    });
    m_progress = dialog;
    dialog->show();
}

void VmDetailPage::showReadError(const QString &target, const QString &message)
{
    m_status->setText(tr("%1读取失败：%2").arg(target, message));
    m_status->setStyleSheet(uitokens::errorTextStyle());
}

void VmDetailPage::updateGating()
{
    capability::SnapshotFacts facts;
    facts.firmware = m_detail.uefi ? capability::FirmwareKind::UefiPflash
                                   : capability::FirmwareKind::Bios;
    facts.state = gateState(m_detail.state);
    facts.hasRawDisk = m_detail.hasRawDisk;
    facts.hasHostdev = m_detail.hasHostdev;
    m_capability = capability::snapshotCapability(facts);

    if (m_probeDenied) {
        m_capability.allowed = false;
        m_capability.needShutdown = false;
        m_capability.reason =
            tr("运行时探测未通过：%1").arg(m_probeReason);
        m_capability.source = capability::GateSource::RuntimeProbe;
    } else if (m_probeAllowed) {
        m_capability.allowed = true;
        m_capability.needShutdown = false;
        m_capability.reason.clear();
        m_capability.source = capability::GateSource::RuntimeProbe;
    }

    if (m_capability.allowed) {
        m_gateBanner->setText(
            m_capability.source == capability::GateSource::RuntimeProbe
                ? tr("快照可用（运行时探测通过）。")
                : tr("快照可用（判定来源：静态能力表，未做实例探测）。"));
        m_gateBanner->setStyleSheet(QString());
    } else {
        m_gateBanner->setText(tr("快照不可用：%1").arg(m_capability.reason));
        m_gateBanner->setStyleSheet(uitokens::errorTextStyle());
    }
}

void VmDetailPage::rebuildSnapshotTree()
{
    m_snapshotModel->removeRows(0, m_snapshotModel->rowCount());
    m_tree = snapshotlogic::buildTree(m_snapshots);

    std::function<void(QStandardItem *, const snapshotlogic::Node &)> append =
        [&](QStandardItem *parent, const snapshotlogic::Node &node) {
            auto *nameItem = new QStandardItem(
                node.info.current
                    ? tr("%1（当前）").arg(node.info.name)
                    : node.info.name);
            nameItem->setData(node.info.name, Qt::UserRole);
            auto *timeItem = new QStandardItem(
                node.info.createdAt.isValid()
                    ? node.info.createdAt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                    : QString());
            auto *descItem = new QStandardItem(node.info.description);
            if (parent)
                parent->appendRow({nameItem, timeItem, descItem});
            else
                m_snapshotModel->appendRow({nameItem, timeItem, descItem});
            for (const snapshotlogic::Node &child : node.children)
                append(nameItem, child);
        };

    for (const snapshotlogic::Node &node : m_tree)
        append(nullptr, node);

    m_snapshotView->expandAll();
}

const libvirtdata::SnapshotInfo *VmDetailPage::snapshotInfo(const QString &name) const
{
    for (const libvirtdata::SnapshotInfo &info : m_snapshots) {
        if (info.name == name)
            return &info;
    }
    return nullptr;
}

QString VmDetailPage::selectedSnapshotName() const
{
    if (!m_snapshotView->selectionModel())
        return QString();
    const QModelIndexList rows = m_snapshotView->selectionModel()->selectedRows(0);
    if (rows.size() != 1)
        return QString();
    return rows.first().data(Qt::UserRole).toString();
}

int VmDetailPage::directChildCount(const QString &name) const
{
    std::function<int(const QVector<snapshotlogic::Node> &)> count =
        [&](const QVector<snapshotlogic::Node> &nodes) -> int {
        for (const snapshotlogic::Node &node : nodes) {
            if (node.info.name == name)
                return node.children.size();
            const int found = count(node.children);
            if (found >= 0)
                return found;
        }
        return -1;
    };
    return qMax(0, count(m_tree));
}

void VmDetailPage::updateSnapshotActions()
{
    const bool createAllowed = m_detailLoaded && m_capability.allowed;
    m_createSnapshot->setEnabled(createAllowed);
    const bool hasSelection = !selectedSnapshotName().isEmpty();
    m_revertSnapshot->setEnabled(createAllowed && hasSelection);
    m_deleteSnapshot->setEnabled(m_detailLoaded && hasSelection);
    if (m_probeButton) {
        const bool shutoff = m_detail.state == vmstate::PowerState::Shutoff;
        m_probeButton->setEnabled(m_detailLoaded && shutoff && !m_probePending);
        m_probeButton->setToolTip(shutoff ? QString() : tr("请先关机再检测快照能力"));
    }
}

void VmDetailPage::createSnapshot()
{
    if (!m_detailLoaded || !m_capability.allowed)
        return;

    QStringList existing;
    for (const libvirtdata::SnapshotInfo &info : m_snapshots)
        existing << info.name;

    QDialog dialog(this);
    dialog.setWindowTitle(tr("创建快照"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    // 字段不再被拉满整行：默认的 AllNonFixedFieldsGrow 会把输入框撑到卡片右缘，
    // 看起来像一张被扯开的表格；改成按内容宽度排布，右缘留白。
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(9);
    auto *nameEdit = new QLineEdit(&dialog);
    nameEdit->setText(QStringLiteral("snapshot-%1")
                          .arg(QDateTime::currentDateTime().toString(
                              QStringLiteral("yyyyMMdd-HHmmss"))));
    auto *descriptionEdit = new QLineEdit(&dialog);
    auto *memoryCheck = new QCheckBox(tr("包含内存状态（运行中）"), &dialog);
    const bool running = m_detail.state == vmstate::PowerState::Running;
    memoryCheck->setChecked(running && !m_detail.uefi);
    memoryCheck->setEnabled(running && !m_detail.uefi);

    form->addRow(tr("名称"), nameEdit);
    form->addRow(tr("描述"), descriptionEdit);
    form->addRow(QString(), memoryCheck);
    layout->addLayout(form);

    auto *warning = new QLabel(
        running && !m_detail.uefi
            ? tr("运行中创建含内存快照会让虚拟机短暂暂停数秒至数十秒。")
            : QString(),
        &dialog);
    warning->setWordWrap(true);
    layout->addWidget(warning);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted)
        return;

    const QString problem = snapshotlogic::nameError(nameEdit->text(), existing);
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("创建快照"), problem);
        return;
    }

    m_service->createSnapshot(m_domainName, nameEdit->text().trimmed(),
                              descriptionEdit->text(), memoryCheck->isChecked());
}

void VmDetailPage::revertSelectedSnapshot()
{
    const QString name = selectedSnapshotName();
    const libvirtdata::SnapshotInfo *info = snapshotInfo(name);
    if (!info)
        return;

    const bool active = m_detail.state == vmstate::PowerState::Running
                        || m_detail.state == vmstate::PowerState::Paused;
    if (QMessageBox::warning(this, tr("回滚快照"),
                             snapshotlogic::revertWarning(info->includesMemory, active),
                             QMessageBox::Yes | QMessageBox::No)
        == QMessageBox::Yes) {
        m_service->revertSnapshot(m_domainName, name);
    }
}

void VmDetailPage::deleteSelectedSnapshot()
{
    const QString name = selectedSnapshotName();
    const libvirtdata::SnapshotInfo *info = snapshotInfo(name);
    if (!info)
        return;

    if (QMessageBox::warning(
            this, tr("删除快照"),
            snapshotlogic::deleteWarning(*info, directChildCount(name)),
            QMessageBox::Yes | QMessageBox::No)
        == QMessageBox::Yes) {
        m_service->deleteSnapshot(m_domainName, name, false);
    }
}

const libvirtdata::DiskInfo *VmDetailPage::selectedDisk() const
{
    if (!m_diskTable)
        return nullptr;
    const int row = m_diskTable->currentRow();
    if (row < 0 || row >= m_detail.disks.size())
        return nullptr;
    return &m_detail.disks.at(row);
}

void VmDetailPage::updateDiskActions()
{
    const bool shutoff = m_detail.state == vmstate::PowerState::Shutoff;
    const bool hasPools = !m_pools.isEmpty();
    if (m_migrateButton) {
        const bool enabled = m_detailLoaded && shutoff && hasPools;
        m_migrateButton->setEnabled(enabled);
        m_migrateButton->setToolTip(
            shutoff ? QString() : tr("请先关机再迁移存储位置"));
    }
    if (m_cloneButton) {
        m_cloneButton->setEnabled(m_detailLoaded && shutoff && hasPools);
        m_cloneButton->setToolTip(shutoff ? QString() : tr("请先关机再克隆"));
    }
    if (m_exportButton) {
        m_exportButton->setEnabled(m_detailLoaded && shutoff);
        m_exportButton->setToolTip(shutoff ? QString() : tr("请先关机再备份导出"));
    }

    const libvirtdata::DiskInfo *disk = selectedDisk();
    const bool usable = m_detailLoaded && disk
                        && disk->device == QLatin1String("disk")
                        && !disk->path.isEmpty();
    const bool cdrom = m_detailLoaded && disk
                       && disk->device == QLatin1String("cdrom");
    if (m_addDiskButton) {
        m_addDiskButton->setEnabled(m_detailLoaded && hasPools);
        m_addDiskButton->setToolTip(hasPools ? QString() : tr("没有可用存储池"));
    }
    if (m_removeDiskButton)
        m_removeDiskButton->setEnabled(usable);
    if (m_ejectButton)
        m_ejectButton->setEnabled(cdrom);
    if (m_insertButton)
        m_insertButton->setEnabled(cdrom);
    if (!m_resizeDiskButton)
        return;

    if (!usable) {
        m_resizeDiskButton->setEnabled(false);
        m_resizeDiskButton->setToolTip(tr("请选择一个本地磁盘"));
        return;
    }

    // 含内部快照时预先禁用并说明，而不是点开后才报错。
    const capability::ResizeRule gate =
        capability::resizeRule(m_detail.snapshotCount, disk->capacityGiB, disk->capacityGiB + 1);
    m_resizeDiskButton->setEnabled(gate.allowed);
    m_resizeDiskButton->setToolTip(gate.allowed ? QString() : gate.reason);
}

void VmDetailPage::cloneDomain()
{
    if (!m_detailLoaded)
        return;
    if (m_detail.state != vmstate::PowerState::Shutoff) {
        QMessageBox::warning(this, tr("克隆"), tr("请先关机再克隆。"));
        return;
    }

    const qint64 required = domaincopy::requiredGiB(m_detail.disks);
    QVector<libvirtdata::PoolDetail> usable;
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        if (pool.availableGiB >= required)
            usable << pool;
    }
    if (usable.isEmpty()) {
        QMessageBox::warning(
            this, tr("克隆"),
            tr("没有满足空间要求的目标池（需要约 %1 GiB）。").arg(required));
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("克隆虚拟机"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    // 字段不再被拉满整行：默认的 AllNonFixedFieldsGrow 会把输入框撑到卡片右缘，
    // 看起来像一张被扯开的表格；改成按内容宽度排布，右缘留白。
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(9);
    auto *nameEdit = new QLineEdit(QStringLiteral("%1-clone").arg(m_domainName), &dialog);
    auto *poolCombo = new QComboBox(&dialog);
    for (const libvirtdata::PoolDetail &pool : usable) {
        poolCombo->addItem(tr("%1（可用 %2 GiB）").arg(pool.name).arg(pool.availableGiB),
                           pool.name);
    }
    form->addRow(tr("新名称"), nameEdit);
    form->addRow(tr("目标存储池"), poolCombo);
    auto *linked = new QCheckBox(tr("链接克隆（快速，不复制磁盘）"), &dialog);
    form->addRow(QString(), linked);
    layout->addLayout(form);
    auto *note = new QLabel(
        tr("克隆会完整复制磁盘（保留内部快照），新域使用新 UUID、MAC 与磁盘路径；"
           "克隆后需手动开机。"),
        &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    connect(linked, &QCheckBox::toggled, note, [this, note](bool on) {
        note->setText(on ? clonelogic::dependencyNote(m_domainName)
                         : tr("克隆会完整复制磁盘（保留内部快照），新域使用新 UUID、MAC "
                              "与磁盘路径；克隆后需手动开机。"));
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted)
        return;

    const QString newName = nameEdit->text().trimmed();
    const QString problem = domaincopy::nameError(newName, QStringList{m_domainName});
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("克隆"), problem);
        return;
    }

    if (linked->isChecked()) {
        beginCopy(tr("正在创建链接克隆…"));
        m_service->cloneDomainLinked(m_domainName, newName,
                                     poolCombo->currentData().toString());
        return;
    }

    beginCopy(tr("正在克隆…"));
    m_service->cloneDomain(m_domainName, newName, poolCombo->currentData().toString());
}

void VmDetailPage::migrateDisks()
{
    if (!m_detailLoaded)
        return;
    if (m_detail.state != vmstate::PowerState::Shutoff) {
        QMessageBox::warning(this, tr("迁移存储"), tr("请先关机再迁移存储位置。"));
        return;
    }

    const qint64 required = domaincopy::requiredGiB(m_detail.disks);
    QVector<libvirtdata::PoolDetail> usable;
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        bool sourcePool = false;
        for (const libvirtdata::DiskInfo &disk : m_detail.disks) {
            if (!disk.path.isEmpty() && disk.path.startsWith(pool.path + QLatin1Char('/')))
                sourcePool = true;
        }
        if (!sourcePool && pool.availableGiB >= required)
            usable << pool;
    }
    if (usable.isEmpty()) {
        QMessageBox::warning(
            this, tr("迁移存储"),
            tr("没有可用的目标池（需要约 %1 GiB，且不能是当前磁盘所在池）。").arg(required));
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("迁移存储位置"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    // 字段不再被拉满整行：默认的 AllNonFixedFieldsGrow 会把输入框撑到卡片右缘，
    // 看起来像一张被扯开的表格；改成按内容宽度排布，右缘留白。
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(9);
    auto *poolCombo = new QComboBox(&dialog);
    for (const libvirtdata::PoolDetail &pool : usable) {
        poolCombo->addItem(tr("%1（可用 %2 GiB）").arg(pool.name).arg(pool.availableGiB),
                           pool.name);
    }
    auto *deleteOld = new QCheckBox(tr("迁移成功后删除旧卷"), &dialog);
    form->addRow(tr("目标存储池"), poolCombo);
    form->addRow(QString(), deleteOld);
    layout->addLayout(form);
    auto *note = new QLabel(
        tr("迁移采用字节级复制，qcow2 内部快照会保留；复制完成后更新虚拟机配置。"),
        &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted)
        return;

    beginCopy(tr("正在迁移存储…"));
    m_service->migrateDisks(m_domainName, poolCombo->currentData().toString(),
                            deleteOld->isChecked());
}

void VmDetailPage::updateTransactionUi()
{
    if (!m_applyButton || !m_revertButton || !m_previewLabel)
        return;
    const bool dirty = m_transaction.isDirty();
    const bool running = m_detail.state == vmstate::PowerState::Running;
    m_applyButton->setEnabled(dirty);
    m_revertButton->setEnabled(dirty);
    m_applyButton->setText(running ? tr("保存并重启") : tr("保存"));
    m_previewLabel->setText(dirty ? m_transaction.previewText() : tr("无未应用修改"));
}

void VmDetailPage::refreshComputeInputs()
{
    if (!m_vcpuSpin || !m_memorySpin)
        return;

    const QSignalBlocker vcpuBlocker(m_vcpuSpin);
    const QSignalBlocker memoryBlocker(m_memorySpin);
    const int vcpu = qMax(1, m_detail.vcpu);
    const int memory = qMax(256, m_detail.memoryMiB);
    m_vcpuSpin->setValue(vcpu);
    m_memorySpin->setValue(memory);

    m_transaction.setApplied(QStringLiteral("vcpu"), tr("CPU 核心数"),
                             QString::number(vcpu));
    m_transaction.setApplied(QStringLiteral("memory"), tr("内存"), QString::number(memory));

    if (m_computeHint) {
        m_computeHint->setText(
            m_detail.state == vmstate::PowerState::Running
                ? tr("冷修改：保存后需重启生效；多项修改会合并为一次保存。")
                : tr("虚拟机未运行：保存后下次开机生效。"));
    }
    updateTransactionUi();
}

void VmDetailPage::applyPending()
{
    if (!m_transaction.isDirty())
        return;

    const int vcpu = m_transaction.pendingValue(QStringLiteral("vcpu")).toInt();
    const int memory = m_transaction.pendingValue(QStringLiteral("memory")).toInt();
    const QString problem =
        vmconfiglogic::computeError(vcpu, memory, QThread::idealThreadCount(),
                                    hostMemoryMiB());
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("计算配置"), problem);
        return;
    }

    const bool reboot = m_detail.state == vmstate::PowerState::Running;
    if (reboot) {
        if (QMessageBox::question(
                this, tr("保存并重启"),
                tr("运行中的修改需要重启虚拟机才能生效，现在保存并重启？"),
                QMessageBox::Yes | QMessageBox::No)
            != QMessageBox::Yes) {
            return;
        }
    }

    m_pendingApply = true;
    m_service->applyComputeConfig(m_domainName, vcpu, memory, reboot);
}

void VmDetailPage::revertPending()
{
    m_transaction.revert();
    refreshComputeInputs();
    updateTransactionUi();
}

void VmDetailPage::applyBootOrder()
{
    if (!m_detailLoaded)
        return;
    QStringList devices;
    for (int i = 0; i < m_bootList->count(); ++i)
        devices << m_bootList->item(i)->data(Qt::UserRole).toString();

    const QString problem = vmconfiglogic::bootOrderError(devices);
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("引导顺序"), problem);
        return;
    }
    m_service->setBootOrder(m_domainName, devices);
}

void VmDetailPage::toggleAutostart(bool enabled)
{
    if (!m_detailLoaded)
        return;
    m_service->setAutostart(m_domainName, enabled);
}

const libvirtdata::NicInfo *VmDetailPage::selectedNic() const
{
    if (!m_nicTable)
        return nullptr;
    const int row = m_nicTable->currentRow();
    if (row < 0 || row >= m_detail.nics.size())
        return nullptr;
    return &m_detail.nics.at(row);
}

void VmDetailPage::updateNicActions()
{
    if (m_addNicButton)
        m_addNicButton->setEnabled(m_detailLoaded);
    if (m_removeNicButton)
        m_removeNicButton->setEnabled(selectedNic() != nullptr);
}

void VmDetailPage::connectNat()
{
    if (!m_detailLoaded)
        return;
    m_service->connectNat(m_domainName);
}

void VmDetailPage::connectHostOnly()
{
    if (!m_detailLoaded)
        return;
    m_service->connectHostOnly(m_domainName);
}

void VmDetailPage::addNic()
{
    if (!m_detailLoaded)
        return;

    QDialog dialog(this);
    dialog.setWindowTitle(tr("添加网卡"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    // 字段不再被拉满整行：默认的 AllNonFixedFieldsGrow 会把输入框撑到卡片右缘，
    // 看起来像一张被扯开的表格；改成按内容宽度排布，右缘留白。
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(9);
    auto *modelCombo = new QComboBox(&dialog);
    for (const QString &model : vmconfiglogic::nicModels())
        modelCombo->addItem(model);
    auto *macEdit = new QLineEdit(&dialog);
    macEdit->setPlaceholderText(tr("留空自动生成"));
    auto *networkEdit = new QLineEdit(QStringLiteral("default"), &dialog);
    form->addRow(tr("型号"), modelCombo);
    form->addRow(tr("MAC"), macEdit);
    form->addRow(tr("网络"), networkEdit);
    layout->addLayout(form);
    auto *note = new QLabel(
        tr("网络可填 default（NAT，能上外网）或 hostonly0（仅主机，不能上外网）。"),
        &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted)
        return;

    const QString model = modelCombo->currentText();
    const QString mac = macEdit->text().trimmed();
    const QString network = networkEdit->text().trimmed();
    const QString problem = vmconfiglogic::nicError(m_detail.nics.size(), model, mac);
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("添加网卡"), problem);
        return;
    }
    if (network.isEmpty()) {
        QMessageBox::warning(this, tr("添加网卡"), tr("网络不能为空"));
        return;
    }

    m_service->addNic(m_domainName, model, mac, network);
}

void VmDetailPage::removeNic()
{
    const libvirtdata::NicInfo *nic = selectedNic();
    if (!nic)
        return;
    if (QMessageBox::question(
            this, tr("移除网卡"),
            tr("确定移除网卡 %1？运行中的虚拟机会立即断开该网卡。").arg(nic->mac),
            QMessageBox::Yes | QMessageBox::No)
        == QMessageBox::Yes) {
        m_service->removeNic(m_domainName, nic->mac);
    }
}

void VmDetailPage::applyVideo()
{
    if (!m_detailLoaded)
        return;
    const QString model = m_videoCombo->currentText();
    if (model == m_detail.videoModel) {
        QMessageBox::information(this, tr("显示"), tr("显卡型号未变化。"));
        return;
    }
    if (QMessageBox::question(
            this, tr("保存显卡"),
            tr("显卡修改需要重启虚拟机才能生效，现在保存？"),
            QMessageBox::Yes | QMessageBox::No)
        != QMessageBox::Yes) {
        return;
    }
    m_service->setVideoModel(m_domainName, model);
}

void VmDetailPage::addDisk()
{
    if (!m_detailLoaded || m_pools.isEmpty())
        return;

    QDialog dialog(this);
    dialog.setWindowTitle(tr("添加磁盘"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    // 字段不再被拉满整行：默认的 AllNonFixedFieldsGrow 会把输入框撑到卡片右缘，
    // 看起来像一张被扯开的表格；改成按内容宽度排布，右缘留白。
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(9);
    auto *poolCombo = new QComboBox(&dialog);
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        poolCombo->addItem(tr("%1（可用 %2 GiB）").arg(pool.name).arg(pool.availableGiB),
                           pool.name);
    }
    auto *sizeSpin = new QSpinBox(&dialog);
    sizeSpin->setRange(1, 1024);
    sizeSpin->setValue(32);
    sizeSpin->setSuffix(tr(" GiB"));
    form->addRow(tr("存储池"), poolCombo);
    form->addRow(tr("容量"), sizeSpin);
    layout->addLayout(form);
    auto *note = new QLabel(
        tr("后台自动创建 qcow2 卷（discard=unmap）并以 virtio 挂载；运行中立即生效。"),
        &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted)
        return;
    m_service->addDisk(m_domainName, poolCombo->currentData().toString(), sizeSpin->value());
}

void VmDetailPage::removeDisk()
{
    const libvirtdata::DiskInfo *disk = selectedDisk();
    if (!disk || disk->device != QLatin1String("disk"))
        return;

    QDialog dialog(this);
    dialog.setWindowTitle(tr("移除磁盘"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *label = new QLabel(
        tr("确定移除磁盘 %1（%2）？").arg(disk->target, disk->path), &dialog);
    label->setWordWrap(true);
    layout->addWidget(label);
    auto *deleteVolume = new QCheckBox(tr("同时删除磁盘卷（不可恢复）"), &dialog);
    layout->addWidget(deleteVolume);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;

    m_service->removeDisk(m_domainName, disk->target, deleteVolume->isChecked());
}

void VmDetailPage::ejectMedia()
{
    const libvirtdata::DiskInfo *disk = selectedDisk();
    if (!disk || disk->device != QLatin1String("cdrom"))
        return;
    if (QMessageBox::question(this, tr("弹出光驱"),
                              tr("确定弹出光驱中的 ISO？"), QMessageBox::Yes | QMessageBox::No)
        == QMessageBox::Yes) {
        m_service->ejectMedia(m_domainName);
    }
}

void VmDetailPage::insertMedia()
{
    const libvirtdata::DiskInfo *disk = selectedDisk();
    if (!disk || disk->device != QLatin1String("cdrom"))
        return;
    if (!m_isoPanel)
        return;
    // 1.3.5：展开/刷新页内 ISO 选择面板，不再直接弹系统文件对话框。
    refreshIsoCandidates();
    m_isoPanel->show();
    if (m_isoList)
        m_isoList->setFocus();
}

void VmDetailPage::refreshIsoCandidates()
{
    if (!m_isoList)
        return;
    const QString query = m_isoSearch ? m_isoSearch->text().trimmed() : QString();

    QStringList dirs = isolibrary::defaultScanDirs();
    if (m_appConfig) {
        const QStringList configured = m_appConfig->isoScanDirs();
        for (const QString &dir : configured) {
            if (!dirs.contains(dir))
                dirs << dir;
        }
    }
    QStringList warnings;
    const QVector<isolibrary::IsoEntry> scanned =
        isolibrary::scanDirectories(dirs, 200, &warnings);

    m_isoList->clear();
    for (const isolibrary::IsoEntry &entry : scanned) {
        if (!query.isEmpty() && !entry.fileName.contains(query, Qt::CaseInsensitive))
            continue;
        auto *item = new QListWidgetItem(tr("%1（扫描目录）").arg(entry.fileName), m_isoList);
        item->setData(Qt::UserRole, entry.path);
        item->setToolTip(entry.path);
    }
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        for (const libvirtdata::PoolVolumeInfo &volume : pool.volumes) {
            if (!volume.name.endsWith(QStringLiteral(".iso"), Qt::CaseInsensitive))
                continue;
            if (!query.isEmpty() && !volume.name.contains(query, Qt::CaseInsensitive))
                continue;
            auto *item = new QListWidgetItem(
                tr("%1（池内 · %2）").arg(volume.name, pool.name), m_isoList);
            item->setData(Qt::UserRole, volume.path);
            item->setToolTip(volume.path);
        }
    }
    if (m_isoList->count() == 0) {
        auto *hint = new QListWidgetItem(
            tr("没有可用 ISO；可点「浏览…」手动选择"), m_isoList);
        hint->setFlags(Qt::NoItemFlags);
    }
    if (m_isoList->count() > 0 && m_isoList->currentRow() < 0)
        m_isoList->setCurrentRow(0);
}

void VmDetailPage::insertSelectedIso()
{
    if (!m_isoList)
        return;
    const QListWidgetItem *item = m_isoList->currentItem();
    if (!item)
        return;
    const QString path = item->data(Qt::UserRole).toString();
    if (path.isEmpty())
        return;
    m_service->changeMedia(m_domainName, path);
    if (m_isoPanel)
        m_isoPanel->hide();
}

void VmDetailPage::browseIso()
{
    // 兜底路径：ISO 不在库中时仍需系统文件对话框（平台原生，无法内嵌）。
    const QString iso = QFileDialog::getOpenFileName(
        this, tr("选择 ISO"), QString(), tr("ISO 镜像 (*.iso);;所有文件 (*)"));
    if (iso.isEmpty())
        return;
    m_service->changeMedia(m_domainName, iso);
    if (m_isoPanel)
        m_isoPanel->hide();
}

void VmDetailPage::showDiskSection()
{
    if (m_sectionList)
        m_sectionList->setCurrentRow(1);
}

bool VmDetailPage::eventFilter(QObject *watched, QEvent *event)
{
    // 1.3.5：ISO 选择面板一旦显示就填充候选，避免展开后列表空白。
    if (watched == m_isoPanel && event->type() == QEvent::Show) {
        refreshIsoCandidates();
        return QWidget::eventFilter(watched, event);
    }
    if (watched != m_diskPage)
        return QWidget::eventFilter(watched, event);

    switch (event->type()) {
    case QEvent::DragEnter:
    case QEvent::DragMove: {
        auto *drag = static_cast<QDragMoveEvent *>(event);
        if (wizardlogic::dropIsoError(drag->mimeData()->urls()).isEmpty())
            drag->acceptProposedAction();
        else
            drag->ignore();
        return true;
    }
    case QEvent::Drop: {
        auto *drop = static_cast<QDropEvent *>(event);
        const QList<QUrl> urls = drop->mimeData()->urls();
        const QString problem = wizardlogic::dropIsoError(urls);
        if (!problem.isEmpty()) {
            showResult(false, problem);
            drop->ignore();
            return true;
        }
        drop->acceptProposedAction();
        mountDroppedIso(urls.first().toLocalFile());
        return true;
    }
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

void VmDetailPage::mountDroppedIso(const QString &path)
{
    if (!m_service)
        return;
    if (!m_detailLoaded) {
        showResult(false, tr("虚拟机信息还没加载完，请稍后重试。"));
        return;
    }

    bool hasCdrom = false;
    for (const libvirtdata::DiskInfo &disk : m_detail.disks) {
        if (disk.device == QLatin1String("cdrom")) {
            hasCdrom = true;
            break;
        }
    }
    if (!hasCdrom) {
        showResult(false, tr("当前虚拟机没有光驱，请先在创建向导中添加光驱。"));
        return;
    }

    if (!wizardlogic::needsImportForQemu(path)) {
        m_service->changeMedia(m_domainName, path);
        return;
    }

    const QString pool = dropImportPool();
    if (pool.isEmpty()) {
        showResult(false,
                   tr("没有可用的存储池，无法导入私有权限的 ISO。请先在「存储池」页创建目录池。"));
        return;
    }

    // 导入完成后由 handleIsoImported() 拿到池内卷路径再挂载。
    m_pendingDropIso = path;
    beginCopy(tr("正在准备安装镜像…"));
    m_service->importIso(pool, path);
}

QString VmDetailPage::dropImportPool() const
{
    const auto findPool = [this](const QString &name) {
        for (const libvirtdata::PoolDetail &pool : m_pools) {
            if (pool.name == name)
                return pool.name;
        }
        return QString();
    };

    if (m_appConfig) {
        const QString preferred = findPool(m_appConfig->poolDefault());
        if (!preferred.isEmpty())
            return preferred;
    }
    const QString fallback = findPool(QStringLiteral("default"));
    if (!fallback.isEmpty())
        return fallback;
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        if (pool.active)
            return pool.name;
    }
    return m_pools.isEmpty() ? QString() : m_pools.first().name;
}

void VmDetailPage::handleIsoImported(bool ok, const QString &sourcePath,
                                     const QString &volumePath)
{
    if (m_pendingDropIso.isEmpty() || sourcePath != m_pendingDropIso)
        return;
    m_pendingDropIso.clear();
    if (!ok || volumePath.isEmpty() || !m_service)
        return;    // 失败文案由 operationFinished → showResult 展示
    m_service->changeMedia(m_domainName, volumePath);
}

void VmDetailPage::exportDisks()
{
    if (!m_detailLoaded || !m_service)
        return;
    if (m_detail.state != vmstate::PowerState::Shutoff) {
        QMessageBox::warning(this, tr("备份导出"), tr("请先关机再备份导出。"));
        return;
    }

    const QString dir =
        QFileDialog::getExistingDirectory(this, tr("选择备份导出目录"));
    if (dir.isEmpty())
        return;

    beginCopy(tr("正在备份导出…"));
    m_service->exportDomainDisks(m_domainName, dir);
}

void VmDetailPage::openDisplay()
{
    if (!vmstate::canOpenDisplay(m_detail.state)) {
        QMessageBox::information(this, tr("打开显示"), tr("请先启动虚拟机。"));
        return;
    }

    QString error;
    if (!viewer::launch(m_domainName, false, &error, sharelogic::spiceFolder(m_domainName)))
        QMessageBox::warning(this, tr("打开显示"), tr("无法打开显示：%1").arg(error));
}

void VmDetailPage::refreshShareUi()
{
    if (!m_sharedFolderEdit)
        return;

    const QString spiceDir = sharelogic::spiceFolder(m_domainName);
    m_sharedFolderEdit->setText(spiceDir);

    const QString smbDir = sharelogic::smbFolder(m_domainName);
    m_smbFolderEdit->setText(smbDir);
    m_smbCreateButton->setEnabled(!smbDir.isEmpty());
    m_smbRemoveButton->setEnabled(!smbDir.isEmpty());

    if (smbDir.isEmpty()) {
        m_smbUrlLabel->setText(tr("未创建 SMB 共享。"));
        return;
    }

    const QString host = sharelogic::hostShareAddress();
    const QString name = sharelogic::shareName(m_domainName);
    if (host.isEmpty()) {
        m_smbUrlLabel->setText(tr("未找到 virbr 网桥地址；请确认虚拟机使用 NAT 或 Host-Only 网络。"));
        return;
    }
    m_smbUrlLabel->setText(
        tr("Windows 客机：%1　　Linux 客机：%2")
            .arg(sharelogic::windowsUncPath(host, name), sharelogic::smbUrl(host, name)));
}

void VmDetailPage::chooseSharedFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("选择 SPICE 共享目录"), QDir::homePath());
    if (dir.isEmpty())
        return;
    if (!QFileInfo(dir).isDir()) {
        QMessageBox::warning(this, tr("SPICE 共享目录"), tr("所选路径不是目录。"));
        return;
    }
    if (!sharelogic::setSpiceFolder(m_domainName, dir)) {
        QMessageBox::warning(this, tr("SPICE 共享目录"), tr("保存共享目录失败。"));
        return;
    }
    refreshShareUi();
}

void VmDetailPage::clearSharedFolder()
{
    if (!sharelogic::setSpiceFolder(m_domainName, QString()))
        QMessageBox::warning(this, tr("SPICE 共享目录"), tr("清除共享目录失败。"));
    refreshShareUi();
}

void VmDetailPage::chooseSmbFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("选择 SMB 共享目录"), QDir::homePath());
    if (dir.isEmpty())
        return;
    if (!sharelogic::setSmbFolder(m_domainName, dir)) {
        QMessageBox::warning(this, tr("SMB 共享"), tr("保存共享目录失败。"));
        return;
    }
    refreshShareUi();
}

void VmDetailPage::createSmbShare()
{
    const QString dir = m_smbFolderEdit->text();
    const bool readOnly = m_smbReadOnly->isChecked();
    const QString problem = sharelogic::validateFolder(dir, readOnly);
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("SMB 共享"), problem);
        return;
    }

    const QString name = sharelogic::shareName(m_domainName);
    if (QMessageBox::question(
            this, tr("创建 SMB 共享"),
            tr("将在宿主机创建 Samba 共享「%1」，指向：\n%2\n\n"
               "共享会以 guest 身份开放给局域网访问（%3）。"
               "请仅共享专门用于交换文件的目录，是否继续？")
                .arg(name, dir, readOnly ? tr("只读") : tr("可读写")),
            QMessageBox::Yes | QMessageBox::No)
        != QMessageBox::Yes) {
        return;
    }

    const QString net = QStandardPaths::findExecutable(QStringLiteral("net"));
    if (net.isEmpty()) {
        QMessageBox::warning(this, tr("SMB 共享"),
                             tr("未找到 net 命令，请先安装 samba-common-bin。"));
        return;
    }

    QProcess process;
    process.start(net, sharelogic::usershareAddArgs(name, dir, readOnly));
    if (!process.waitForFinished(10000)) {
        process.kill();
        QMessageBox::warning(this, tr("SMB 共享"), tr("创建共享超时。"));
        return;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        QMessageBox::warning(this, tr("SMB 共享"),
                             tr("创建共享失败：%1")
                                 .arg(QString::fromLocal8Bit(process.readAllStandardError()).trimmed()));
        return;
    }
    QMessageBox::information(this, tr("SMB 共享"), tr("共享已创建。"));
    refreshShareUi();
}

void VmDetailPage::removeSmbShare()
{
    const QString name = sharelogic::shareName(m_domainName);
    const QString net = QStandardPaths::findExecutable(QStringLiteral("net"));
    if (net.isEmpty()) {
        QMessageBox::warning(this, tr("SMB 共享"),
                             tr("未找到 net 命令，请先安装 samba-common-bin。"));
        return;
    }
    if (QMessageBox::question(this, tr("删除 SMB 共享"),
                              tr("确定删除共享「%1」？共享目录中的文件不会被删除。").arg(name),
                              QMessageBox::Yes | QMessageBox::No)
        != QMessageBox::Yes) {
        return;
    }

    QProcess process;
    process.start(net, sharelogic::usershareDeleteArgs(name));
    if (!process.waitForFinished(10000)) {
        process.kill();
        QMessageBox::warning(this, tr("SMB 共享"), tr("删除共享超时。"));
        return;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        QMessageBox::warning(this, tr("SMB 共享"),
                             tr("删除共享失败：%1")
                                 .arg(QString::fromLocal8Bit(process.readAllStandardError()).trimmed()));
        return;
    }
    sharelogic::setSmbFolder(m_domainName, QString());
    refreshShareUi();
}

void VmDetailPage::downloadWindowsTools()
{
    if (!m_service || m_toolsReply || m_checkReply)
        return;

    QString program;
    QStringList prefix;
    if (!findIsoCreator(&program, &prefix)) {
        QMessageBox::warning(this, tr("Windows 客机工具"),
                             tr("未找到 genisoimage / mkisofs / xorriso，无法生成工具盘。"));
        return;
    }

    m_toolsDir = toolsCacheDir();
    if (!QDir().mkpath(m_toolsDir)) {
        QMessageBox::warning(this, tr("Windows 客机工具"), tr("无法创建缓存目录：%1").arg(m_toolsDir));
        return;
    }

    const QString isoPath = QDir(m_toolsDir).filePath(QStringLiteral("spice-guest-tools.iso"));
    if (QFileInfo::exists(isoPath)) {
        QMessageBox box(QMessageBox::Question, tr("Windows 客机工具"),
                        tr("已存在工具盘（所有虚拟机共用，无需重复下载）：\n%1\n\n"
                           "直接挂载到光驱，还是重新下载？\n"
                           "如需检查上游是否有新版本，请使用“检查工具更新”。")
                            .arg(isoPath),
                        QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, this);
        box.setButtonText(QMessageBox::Yes, tr("直接挂载"));
        box.setButtonText(QMessageBox::No, tr("重新下载"));
        const int ret = box.exec();
        if (ret == QMessageBox::Cancel)
            return;
        if (ret == QMessageBox::Yes) {
            m_service->changeMedia(m_domainName, isoPath);
            QMessageBox::information(
                this, tr("Windows 客机工具"),
                tr("工具盘已挂载到光驱。\n\n请在客机中打开光驱：\n"
                   "1. 运行 spice-guest-tools-latest.exe\n"
                   "2. 64 位系统运行 spice-webdavd-x64-latest.msi，32 位系统运行 x86 版本\n"
                   "3. 重启客机"));
            return;
        }
    }

    if (QMessageBox::question(
            this, tr("Windows 客机工具"),
            tr("将从 spice-space.org 下载约 33 MB 的官方安装包，生成 ISO 并挂到光驱。\n"
               "工具盘会保存在本机，供所有虚拟机重复使用。\n"
               "需要网络连接，是否继续？"),
            QMessageBox::Yes | QMessageBox::No)
        != QMessageBox::Yes) {
        return;
    }

    startToolsDownload();
}

void VmDetailPage::startToolsDownload()
{
    m_toolsUrls = {
        QStringLiteral("https://www.spice-space.org/download/windows/spice-guest-tools/spice-guest-tools-latest.exe"),
        QStringLiteral("https://www.spice-space.org/download/windows/spice-webdavd/spice-webdavd-x64-latest.msi"),
        QStringLiteral("https://www.spice-space.org/download/windows/spice-webdavd/spice-webdavd-x86-latest.msi"),
    };
    m_toolsNames = {
        QStringLiteral("spice-guest-tools-latest.exe"),
        QStringLiteral("spice-webdavd-x64-latest.msi"),
        QStringLiteral("spice-webdavd-x86-latest.msi"),
    };
    m_toolsIndex = 0;
    m_toolsCancelled = false;
    m_toolsFileMeta = QJsonArray();
    if (!m_toolsNetwork)
        m_toolsNetwork = new QNetworkAccessManager(this);

    m_toolsProgress = new QProgressDialog(tr("准备下载客机工具…"), tr("取消"), 0, 100, this);
    m_toolsProgress->setWindowModality(Qt::WindowModal);
    m_toolsProgress->setMinimumDuration(0);
    m_toolsProgress->setAutoClose(false);
    m_toolsProgress->setAutoReset(false);
    connect(m_toolsProgress, &QProgressDialog::canceled, this, &VmDetailPage::cancelToolsDownload);
    m_toolsProgress->show();

    m_windowsToolsButton->setEnabled(false);
    m_checkToolsButton->setEnabled(false);
    startNextToolsDownload();
}

void VmDetailPage::startNextToolsDownload()
{
    if (m_toolsCancelled)
        return;
    if (m_toolsIndex >= m_toolsUrls.size()) {
        finishToolsDownload();
        return;
    }

    const QString target = QDir(m_toolsDir).filePath(m_toolsNames.at(m_toolsIndex));
    m_toolsSave = new QSaveFile(target, this);
    if (!m_toolsSave->open(QIODevice::WriteOnly)) {
        const QString error = m_toolsSave->errorString();
        delete m_toolsSave;
        m_toolsSave = nullptr;
        cancelToolsDownload();
        QMessageBox::warning(this, tr("Windows 客机工具"), tr("无法写入缓存文件：%1").arg(error));
        return;
    }

    QNetworkRequest request{QUrl(m_toolsUrls.at(m_toolsIndex))};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KVM-Assistant/1.0"));
    m_toolsReply = m_toolsNetwork->get(request);

    connect(m_toolsReply, &QNetworkReply::readyRead, this, [this] {
        if (m_toolsSave)
            m_toolsSave->write(m_toolsReply->readAll());
    });
    connect(m_toolsReply, &QNetworkReply::downloadProgress, this,
            [this](qint64 received, qint64 total) {
                if (!m_toolsProgress)
                    return;
                const int filePercent = total > 0 ? int(received * 100 / total) : 0;
                const int overall = int((m_toolsIndex * 100.0 + filePercent)
                                        / qMax(1, m_toolsUrls.size()));
                m_toolsProgress->setValue(overall);
                m_toolsProgress->setLabelText(
                    tr("正在下载 %1/%2：%3")
                        .arg(m_toolsIndex + 1)
                        .arg(m_toolsUrls.size())
                        .arg(m_toolsNames.at(m_toolsIndex)));
            });
    connect(m_toolsReply, &QNetworkReply::finished, this, [this] {
        QNetworkReply *reply = m_toolsReply;
        m_toolsReply = nullptr;

        if (m_toolsCancelled) {
            if (m_toolsSave) {
                m_toolsSave->cancelWriting();
                delete m_toolsSave;
                m_toolsSave = nullptr;
            }
            reply->deleteLater();
            return;
        }

        if (reply->error() != QNetworkReply::NoError) {
            const QString error = reply->errorString();
            reply->deleteLater();
            if (m_toolsSave) {
                m_toolsSave->cancelWriting();
                delete m_toolsSave;
                m_toolsSave = nullptr;
            }
            cancelToolsDownload();
            QMessageBox::warning(this, tr("Windows 客机工具"), tr("下载失败：%1").arg(error));
            return;
        }

        if (m_toolsSave) {
            m_toolsSave->write(reply->readAll());
            if (!m_toolsSave->commit()) {
                const QString error = m_toolsSave->errorString();
                delete m_toolsSave;
                m_toolsSave = nullptr;
                reply->deleteLater();
                cancelToolsDownload();
                QMessageBox::warning(this, tr("Windows 客机工具"),
                                     tr("保存安装包失败：%1").arg(error));
                return;
            }
            delete m_toolsSave;
            m_toolsSave = nullptr;
        }

        QJsonObject entry;
        entry.insert(QStringLiteral("name"), m_toolsNames.at(m_toolsIndex));
        entry.insert(QStringLiteral("url"), m_toolsUrls.at(m_toolsIndex));
        entry.insert(QStringLiteral("lastModified"),
                     QString::fromLatin1(reply->rawHeader("Last-Modified")));
        entry.insert(QStringLiteral("etag"), QString::fromLatin1(reply->rawHeader("ETag")));
        entry.insert(QStringLiteral("size"),
                     static_cast<double>(reply->header(QNetworkRequest::ContentLengthHeader)
                                             .toLongLong()));
        m_toolsFileMeta.append(entry);

        reply->deleteLater();
        ++m_toolsIndex;
        startNextToolsDownload();
    });
}

void VmDetailPage::finishToolsDownload()
{
    if (m_toolsProgress) {
        m_toolsProgress->setValue(100);
        m_toolsProgress->setLabelText(tr("正在生成工具盘…"));
    }
    buildAndMountToolsIso();
}

void VmDetailPage::buildAndMountToolsIso()
{
    const QString isoPath = QDir(m_toolsDir).filePath(QStringLiteral("spice-guest-tools.iso"));

    QFile readme(QDir(m_toolsDir).filePath(QStringLiteral("README.txt")));
    if (readme.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        readme.write("Windows SPICE 客机工具\n"
                     "=====================\n"
                     "1. 运行 spice-guest-tools-latest.exe（剪贴板、自动分辨率）\n"
                     "2. 64 位系统运行 spice-webdavd-x64-latest.msi，32 位系统运行 x86 版本（共享目录）\n"
                     "3. 重启客机\n\n"
                     "Windows 98/XP 不支持以上工具，请使用 SMB 共享或 USB 直通。\n");
        readme.close();
    }

    QString program;
    QStringList args;
    if (!findIsoCreator(&program, &args)) {
        cancelToolsDownload();
        QMessageBox::warning(this, tr("Windows 客机工具"),
                             tr("未找到 ISO 生成工具，无法制作工具盘。"));
        return;
    }
    QFile::remove(isoPath);
    args << QStringLiteral("-o") << isoPath << m_toolsDir;

    QProcess process;
    process.start(program, args);
    if (!process.waitForFinished(60000)) {
        process.kill();
        cancelToolsDownload();
        QMessageBox::warning(this, tr("Windows 客机工具"), tr("生成工具盘超时。"));
        return;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QString error = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
        cancelToolsDownload();
        QMessageBox::warning(this, tr("Windows 客机工具"),
                             tr("生成工具盘失败：%1").arg(error));
        return;
    }

    QJsonObject meta;
    meta.insert(QStringLiteral("downloadedAt"),
                QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    meta.insert(QStringLiteral("files"), m_toolsFileMeta);
    writeToolsMeta(meta);

    cancelToolsDownload();
    refreshToolsUi();
    m_service->changeMedia(m_domainName, isoPath);
    QMessageBox::information(
        this, tr("Windows 客机工具"),
        tr("工具盘已挂载到光驱。\n\n请在客机中打开光驱：\n"
           "1. 运行 spice-guest-tools-latest.exe\n"
           "2. 64 位系统运行 spice-webdavd-x64-latest.msi，32 位系统运行 x86 版本\n"
           "3. 重启客机\n\n之后重新打开显示，即可使用剪贴板和共享目录。"));
}

void VmDetailPage::cancelToolsDownload()
{
    m_toolsCancelled = true;
    if (m_toolsReply)
        m_toolsReply->abort();
    if (m_toolsSave) {
        m_toolsSave->cancelWriting();
        delete m_toolsSave;
        m_toolsSave = nullptr;
    }
    if (m_toolsProgress) {
        m_toolsProgress->close();
        m_toolsProgress->deleteLater();
        m_toolsProgress = nullptr;
    }
    if (m_windowsToolsButton)
        m_windowsToolsButton->setEnabled(true);
    refreshToolsUi();
}

void VmDetailPage::refreshToolsUi()
{
    if (!m_toolsStatusLabel || !m_checkToolsButton)
        return;

    const QString isoPath = QDir(toolsCacheDir()).filePath(QStringLiteral("spice-guest-tools.iso"));
    const bool cached = QFileInfo::exists(isoPath);
    m_checkToolsButton->setEnabled(cached && !m_toolsReply && !m_checkReply);

    if (!cached) {
        m_toolsStatusLabel->setText(
            tr("尚未下载 Windows 客机工具盘。下载一次后保存在本机，所有虚拟机共用。"));
        return;
    }

    const QJsonObject meta = readToolsMeta();
    const QDateTime at = QDateTime::fromString(meta.value(QStringLiteral("downloadedAt")).toString(),
                                               Qt::ISODate);
    const QString when = at.isValid() ? at.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"))
                                      : tr("未知");
    m_toolsStatusLabel->setText(
        tr("工具盘缓存（所有虚拟机共用）：%1\n下载于 %2；点击“检查工具更新”可与上游版本对比。")
            .arg(isoPath, when));
}

void VmDetailPage::checkToolsUpdate()
{
    if (m_checkReply || m_toolsReply)
        return;

    const QString isoPath = QDir(toolsCacheDir()).filePath(QStringLiteral("spice-guest-tools.iso"));
    if (!QFileInfo::exists(isoPath)) {
        QMessageBox::information(this, tr("检查工具更新"),
                                 tr("尚未下载工具盘，请先点击“下载并挂载 Windows 客机工具”。"));
        return;
    }
    if (readToolsMeta().value(QStringLiteral("files")).toArray().isEmpty()) {
        QMessageBox::information(
            this, tr("检查工具更新"),
            tr("工具盘没有下载记录，无法判断版本；可点击“下载并挂载”重新获取最新版本。"));
        return;
    }
    if (!m_toolsNetwork)
        m_toolsNetwork = new QNetworkAccessManager(this);

    m_checkIndex = 0;
    m_checkChanged = 0;
    m_checkFailed = 0;
    m_checkToolsButton->setEnabled(false);
    m_windowsToolsButton->setEnabled(false);
    m_toolsStatusLabel->setText(tr("正在检查工具更新…"));
    startNextToolsUpdateCheck();
}

void VmDetailPage::startNextToolsUpdateCheck()
{
    if (m_checkIndex >= m_toolsUrls.size()) {
        const int changed = m_checkChanged;
        const int failed = m_checkFailed;
        refreshToolsUi();
        if (m_windowsToolsButton)
            m_windowsToolsButton->setEnabled(true);

        if (changed > 0) {
            if (QMessageBox::question(
                    this, tr("检查工具更新"),
                    tr("发现 %1 个安装包在上游有更新（共检查 %2 个），是否重新下载并挂载？")
                        .arg(changed)
                        .arg(m_toolsUrls.size()),
                    QMessageBox::Yes | QMessageBox::No)
                == QMessageBox::Yes) {
                startToolsDownload();
            }
            return;
        }
        if (failed > 0) {
            QMessageBox::information(
                this, tr("检查工具更新"),
                tr("部分安装包无法检查更新（网络错误或缺少下载记录）。\n"
                   "可点击“下载并挂载”重新获取最新版本。"));
            return;
        }
        QMessageBox::information(this, tr("检查工具更新"), tr("工具盘已是上游最新版本。"));
        return;
    }

    QNetworkRequest request{QUrl(m_toolsUrls.at(m_checkIndex))};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KVM-Assistant/1.0"));
    m_checkReply = m_toolsNetwork->head(request);
    const int index = m_checkIndex;

    connect(m_checkReply, &QNetworkReply::finished, this, [this, index] {
        QNetworkReply *reply = m_checkReply;
        m_checkReply = nullptr;
        if (!reply)
            return;

        if (reply->error() != QNetworkReply::NoError) {
            ++m_checkFailed;
        } else {
            const QJsonArray storedFiles = readToolsMeta().value(QStringLiteral("files")).toArray();
            QJsonObject stored;
            for (const QJsonValue &value : storedFiles) {
                const QJsonObject object = value.toObject();
                if (object.value(QStringLiteral("name")).toString() == m_toolsNames.at(index)) {
                    stored = object;
                    break;
                }
            }

            const QString lastModified = QString::fromLatin1(reply->rawHeader("Last-Modified"));
            const QString etag = QString::fromLatin1(reply->rawHeader("ETag"));
            const qint64 size =
                reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();

            bool compared = false;
            bool changed = false;
            if (!stored.isEmpty()) {
                const QString oldLastModified =
                    stored.value(QStringLiteral("lastModified")).toString();
                const QString oldEtag = stored.value(QStringLiteral("etag")).toString();
                const qint64 oldSize =
                    static_cast<qint64>(stored.value(QStringLiteral("size")).toDouble());
                if (!lastModified.isEmpty() && !oldLastModified.isEmpty()) {
                    compared = true;
                    changed = lastModified != oldLastModified;
                } else if (!etag.isEmpty() && !oldEtag.isEmpty()) {
                    compared = true;
                    changed = etag != oldEtag;
                } else if (size > 0 && oldSize > 0) {
                    compared = true;
                    changed = size != oldSize;
                }
            }
            if (!compared)
                ++m_checkFailed;
            else if (changed)
                ++m_checkChanged;
        }

        reply->deleteLater();
        ++m_checkIndex;
        startNextToolsUpdateCheck();
    });
}

void VmDetailPage::copyLinuxToolsCommand()
{
    const QString command = QStringLiteral(
        "if command -v apt-get >/dev/null 2>&1; then "
        "sudo apt-get update && sudo apt-get install -y spice-vdagent spice-webdavd; "
        "elif command -v dnf >/dev/null 2>&1; then "
        "sudo dnf install -y spice-vdagent spice-webdavd; "
        "elif command -v pacman >/dev/null 2>&1; then "
        "sudo pacman -S --noconfirm spice-vdagent spice-webdavd; "
        "else echo '请用发行版包管理器安装 spice-vdagent 和 spice-webdavd'; fi");

    QApplication::clipboard()->setText(command);
    QMessageBox::information(this, tr("Linux 客机工具"),
                             tr("安装命令已复制到剪贴板。\n\n"
                                "请在 Linux 客机终端中粘贴执行，完成后重启客机。"));
}

void VmDetailPage::probeSnapshot()
{
    if (!m_detailLoaded)
        return;
    if (m_detail.state != vmstate::PowerState::Shutoff) {
        QMessageBox::warning(this, tr("检测快照能力"), tr("请先关机再检测快照能力。"));
        return;
    }
    if (QMessageBox::question(
            this, tr("检测快照能力"),
            tr("将在关机态创建并立即删除一个临时快照以探测实际能力，是否继续？"),
            QMessageBox::Yes | QMessageBox::No)
        != QMessageBox::Yes) {
        return;
    }
    m_probePending = true;
    updateSnapshotActions();
    m_service->probeSnapshot(m_domainName);
}

void VmDetailPage::resizeSelectedDisk()
{
    const libvirtdata::DiskInfo *selected = selectedDisk();
    if (!selected)
        return;
    const libvirtdata::DiskInfo disk = *selected;

    const capability::ResizeRule gate =
        capability::resizeRule(m_detail.snapshotCount, disk.capacityGiB, disk.capacityGiB + 1);
    if (!gate.allowed) {
        QMessageBox::warning(this, tr("扩容磁盘"), gate.reason);
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("扩容磁盘 %1").arg(disk.target));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    // 字段不再被拉满整行：默认的 AllNonFixedFieldsGrow 会把输入框撑到卡片右缘，
    // 看起来像一张被扯开的表格；改成按内容宽度排布，右缘留白。
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(9);
    form->addRow(tr("磁盘"), new QLabel(disk.target, &dialog));
    form->addRow(tr("当前容量"),
                 new QLabel(tr("%1 GiB").arg(disk.capacityGiB), &dialog));
    auto *sizeSpin = new QSpinBox(&dialog);
    sizeSpin->setRange(int(disk.capacityGiB) + 1, 4096);
    sizeSpin->setValue(int(disk.capacityGiB) + 1);
    sizeSpin->setSuffix(tr(" GiB"));
    form->addRow(tr("新容量"), sizeSpin);
    layout->addLayout(form);

    const bool running = m_detail.state == vmstate::PowerState::Running;
    auto *note = new QLabel(
        running ? tr("运行中扩容将立即生效；仍需在 guest 内扩展分区/文件系统。")
                : tr("虚拟机未运行：容量将在下次开机时生效。"),
        &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted)
        return;

    const qint64 newGiB = sizeSpin->value();
    if (newGiB <= disk.capacityGiB) {
        QMessageBox::warning(this, tr("扩容磁盘"),
                             tr("新容量必须大于当前容量，不支持缩小。"));
        return;
    }

    m_service->resizeDisk(m_domainName, disk.target, newGiB * 1024LL * 1024 * 1024);
}
