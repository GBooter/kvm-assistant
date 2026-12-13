#include "vmlistpage.h"

#include <DGuiApplicationHelper>

#include "base/appconfig.h"
#include "base/uitokens.h"
#include "base/domaincopy.h"
#include "base/errorl10n.h"
#include "base/helperclient.h"
#include "base/importlogic.h"
#include "base/libvirtservice.h"
#include "base/vmstate.h"
#include "base/sharelogic.h"
#include "base/viewerlauncher.h"
#include "base/appconfig.h"
#include "base/viewersession.h"

#include "statebadgedelegate.h"
#include "vmrowdelegate.h"
#include "vmlistmodel.h"
#include "vmdetailpage.h"   // 1.3.3 配置页内嵌

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAction>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QGraphicsOpacityEffect>
#include <QDropEvent>
#include <QEvent>
#include <QFileDialog>
#include <QFrame>
#include <QFont>
#include <QFontMetrics>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QPushButton>
#include <QResizeEvent>
#include <QPushButton>
#include <QListWidget>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QPolygon>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableView>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

DGUI_USE_NAMESPACE

VmListPage::VmListPage(VmListModel *model, LibvirtService *service, HelperClient *helper,
                       QWidget *parent)
    : QWidget(parent)
    , m_model(model)
    , m_service(service)
    , m_helper(helper)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 12, 16, 16);
    layout->setSpacing(8);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(tr("虚拟机"), this);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() + 2);
    title->setFont(titleFont);

    m_status = new QLabel(tr("正在连接 libvirt…"), this);
    auto *refresh = new QToolButton(this);
    refresh->setText(tr("刷新"));
    refresh->setToolButtonStyle(Qt::ToolButtonTextOnly);

    // 详情栏开关：宽屏默认展开；窄屏自动收起，用户仍可手动打开。
    m_detailToggle = new QToolButton(this);
    m_detailToggle->setObjectName(QStringLiteral("vmDetailToggle"));
    m_detailToggle->setText(tr("详情"));
    m_detailToggle->setCheckable(true);
    m_detailToggle->setChecked(true);
    m_detailToggle->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_detailToggle->setToolTip(tr("显示或收起右侧详情栏"));

    header->addWidget(title);
    header->addStretch();
    header->addWidget(m_status);
    header->addSpacing(8);
    header->addWidget(m_detailToggle);
    header->addWidget(refresh);
    layout->addLayout(header);

    // ---- 操作栏 ----
    auto *actions = new QHBoxLayout;
    actions->setSpacing(6);

    const auto makeButton = [this](QAction *action) {
        auto *button = new QToolButton(this);
        button->setDefaultAction(action);
        button->setToolButtonStyle(Qt::ToolButtonTextOnly);
        return button;
    };

    m_startAction = new QAction(tr("启动"), this);
    m_createAction = new QAction(tr("新建"), this);
    m_importAction = new QAction(tr("导入…"), this);
    m_shutdownAction = new QAction(tr("关机"), this);
    m_deleteAction = new QAction(tr("删除"), this);

    // 常规电源操作（安全：通知客机正常执行）。
    m_rebootAction = new QAction(tr("重启"), this);
    m_pauseAction = new QAction(tr("暂停"), this);
    m_resumeAction = new QAction(tr("恢复"), this);
    // 强制电源操作（危险：宿主机层面断电，客机卡死时使用）。
    m_forceRebootAction = new QAction(tr("强制重启"), this);
    m_forceOffAction = new QAction(tr("强制关机"), this);
    m_saveAction = new QAction(tr("保存状态"), this);
    m_restoreAction = new QAction(tr("恢复状态"), this);
    m_discardAction = new QAction(tr("放弃保存"), this);
    m_renameAction = new QAction(tr("重命名"), this);
    m_noteAction = new QAction(tr("备注"), this);
    m_mediaAction = new QAction(tr("更换 ISO"), this);
    m_sendKeyAction = new QAction(tr("发送 Ctrl+Alt+Del"), this);
    m_configureAction = new QAction(tr("配置…"), this);
    m_logAction = new QAction(tr("查看日志"), this);
    m_viewAction = new QAction(tr("打开显示"), this);

    auto *moreMenu = new QMenu(this);
    moreMenu->addAction(m_viewAction);
    moreMenu->addAction(m_configureAction);
    moreMenu->addAction(m_logAction);
    moreMenu->addSeparator();
    // 常规电源操作。
    moreMenu->addAction(m_rebootAction);
    moreMenu->addAction(m_pauseAction);
    moreMenu->addAction(m_resumeAction);
    moreMenu->addSeparator();
    // 强制电源操作（危险，卡死时用）。
    moreMenu->addAction(m_forceRebootAction);
    moreMenu->addAction(m_forceOffAction);
    moreMenu->addSeparator();
    moreMenu->addAction(m_saveAction);
    moreMenu->addAction(m_restoreAction);
    moreMenu->addAction(m_discardAction);
    moreMenu->addSeparator();
    moreMenu->addAction(m_renameAction);
    moreMenu->addAction(m_noteAction);
    moreMenu->addAction(m_mediaAction);
    moreMenu->addAction(m_sendKeyAction);

    m_moreButton = new QToolButton(this);
    m_moreButton->setText(tr("更多"));
    m_moreButton->setPopupMode(QToolButton::InstantPopup);
    m_moreButton->setMenu(moreMenu);
    m_moreButton->setToolButtonStyle(Qt::ToolButtonTextOnly);

    // 窄屏时文件夹导航退化为下拉，避免左栏吃掉列表宽度。
    m_folderCombo = new QComboBox(this);
    m_folderCombo->setObjectName(QStringLiteral("vmFolderCombo"));
    m_folderCombo->setMinimumWidth(150);
    m_folderCombo->setVisible(false);
    actions->addWidget(m_folderCombo);

    actions->addWidget(makeButton(m_createAction));
    actions->addWidget(makeButton(m_importAction));
    actions->addWidget(makeButton(m_startAction));
    actions->addWidget(makeButton(m_shutdownAction));
    actions->addWidget(m_moreButton);
    actions->addWidget(makeButton(m_deleteAction));
    actions->addStretch();
    layout->addLayout(actions);

    // ---- 文件夹 + 列表（主从布局） ----
    m_splitter = new QSplitter(Qt::Horizontal, this);
    auto *splitter = m_splitter;

    m_folderPane = new QWidget(splitter);
    m_folderPane->setObjectName(QStringLiteral("vmFolderPane"));
    auto *folderPane = m_folderPane;
    auto *folderLayout = new QVBoxLayout(folderPane);
    folderLayout->setContentsMargins(0, 0, 0, 0);
    folderLayout->setSpacing(4);

    auto *folderHeader = new QHBoxLayout;
    folderHeader->setContentsMargins(4, 0, 0, 0);
    auto *folderTitle = new QLabel(tr("文件夹"), folderPane);
    QFont folderTitleFont = folderTitle->font();
    folderTitleFont.setPointSizeF(folderTitleFont.pointSizeF() - 1);
    folderTitle->setFont(folderTitleFont);


    auto *newFolderButton = new QToolButton(folderPane);
    newFolderButton->setText(QStringLiteral("+"));
    newFolderButton->setToolTip(tr("新建文件夹"));
    newFolderButton->setAutoRaise(true);
    newFolderButton->setFixedSize(24, 24);
    folderHeader->addWidget(folderTitle);
    folderHeader->addStretch();
    folderHeader->addWidget(newFolderButton);
    folderLayout->addLayout(folderHeader);

    m_folderList = new QListWidget(folderPane);
    m_folderList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_folderList->setContextMenuPolicy(Qt::CustomContextMenu);
    m_folderList->setAcceptDrops(true);
    // 只接收外来的虚拟机拖放，自身不允许排序。
    m_folderList->setDragDropMode(QAbstractItemView::DropOnly);
    m_folderList->setDropIndicatorShown(false);
    m_folderList->setObjectName(QStringLiteral("vmFolderList"));
    m_folderList->setUniformItemSizes(true);
    m_folderList->setFrameShape(QFrame::NoFrame);
    // 颜色在 applyThemeChrome() 里按当前主题现取（构造末尾与每次 PaletteChange 都会调）。
    m_folderList->setToolTip(tr("把虚拟机拖到文件夹上即可归类"));
    m_folderList->installEventFilter(this);
    // 拖放事件实际投递到 viewport，需要一并过滤，否则会被视图默认逻辑吃掉。
    m_folderList->viewport()->installEventFilter(this);
    folderLayout->addWidget(m_folderList, 1);
    folderPane->setFixedWidth(168);
    splitter->addWidget(folderPane);
    connect(newFolderButton, &QToolButton::clicked, this, &VmListPage::createFolder);

    // ---- 列表容器 ----
    // 列表本身不画边框，改由外层卡片承载：只有两台虚拟机时，整片白底一直铺到
    // 详情栏，看着像「没加载完」。加一层 surface 卡片 + 6px 内边距后，留白变成
    // 「容器里的留白」，与左栏、右栏形成三块可辨识的区域。
    auto *listCard = new QFrame(splitter);
    listCard->setObjectName(QStringLiteral("vmListCard"));
    auto *listCardLayout = new QVBoxLayout(listCard);
    listCardLayout->setContentsMargins(6, 6, 6, 6);
    listCardLayout->setSpacing(0);

    m_stack = new QStackedWidget(listCard);
    m_stack->setObjectName(QStringLiteral("vmListStack"));
    listCardLayout->addWidget(m_stack);
    splitter->addWidget(listCard);
    m_view = new QTableView(m_stack);
    m_view->setObjectName(QStringLiteral("vmTableView"));
    m_view->setModel(m_model);
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    // 斑马纹与 56px 行高叠在一起会显得很“表格”，改由 delegate 在行底画一条淡线。
    m_view->setAlternatingRowColors(false);
    // 去掉表格网格线，让它更像“一行一台”的列表，而不是电子表格。
    m_view->setShowGrid(false);
    m_view->setFrameShape(QFrame::NoFrame);
    // B3：整行拖拽改为仅手柄区可拖（委托 editorEvent 显式 QDrag），
    // 否则会从任意位置发起拖拽、吞掉行内 D/E 按钮的点击。
    // 必须是 InternalMove：Qt 只在 InternalMove 下接受"自己拖自己"的 drop
    // （QAbstractItemViewPrivate::canDrop 对 source==view 且非 InternalMove 直接拒绝）。
    // 但 B3 要求整行不可拖、只有手柄能发起，所以紧接着把 dragEnabled 关掉——
    // 拖拽由 delegate 在手柄区显式 new QDrag(view) 发起。
    // 坑一：默认 NoDragDrop 时 viewport 根本不接收拖拽，手柄能按但拖不动、
    //       光标变"禁止"（1.3.5 V1 手点复验实测）。
    // 坑二：不能写 DragDrop + setDragEnabled(false)——dragDropMode() 在
    //       dragEnabled 为 false 时会把 DragDrop 退化成 DragOnly，同样拒收。
    // 另：模型侧还必须覆盖 canDropMimeData（基类默认返回 false），见 VmListModel。
    m_view->setDragDropMode(QAbstractItemView::InternalMove);
    m_view->setDragEnabled(false);
    m_view->setAcceptDrops(true);
    m_view->setDropIndicatorShown(true);
    // 行内拖拽是“插入到某行前后”，不是覆盖该行内容。
    m_view->setDragDropOverwriteMode(false);
    m_view->setDefaultDropAction(Qt::MoveAction);
    m_view->verticalHeader()->setVisible(false);
    m_view->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    m_view->verticalHeader()->setDefaultSectionSize(VmRowDelegate::kRowHeight);
    m_view->setWordWrap(false);
    // 长名字单行省略，悬停看全名（模型在 ToolTipRole 里给全名 + UUID）。
    m_view->setTextElideMode(Qt::ElideRight);
    // 卡片式行：不再需要列标题，省下的高度留给行本身。
    m_view->horizontalHeader()->setVisible(false);
    m_view->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    m_view->horizontalHeader()->setSectionResizeMode(VmListModel::Name, QHeaderView::Stretch);
    // B3：State 列加宽以容纳「状态徽章 + 主操作 + 更多」（见分区稿）。
    m_view->horizontalHeader()->resizeSection(VmListModel::State,
                                               VmRowDelegate::kStateColumnWidth);
    m_view->horizontalHeader()->resizeSection(VmListModel::Note, 176);
    // CPU / 内存 / IP 并入名称下方摘要，列本身不再占宽度。
    m_view->setColumnHidden(VmListModel::Vcpu, true);
    m_view->setColumnHidden(VmListModel::Memory, true);
    m_view->setColumnHidden(VmListModel::Ip, true);
    auto *rowDelegate = new VmRowDelegate(m_model, m_view);
    m_view->setItemDelegate(rowDelegate);
    // B3：行内主操作 / 更多菜单由委托发信号，回到页面接现有业务槽。
    connect(rowDelegate, &VmRowDelegate::primaryActionRequested,
            this, &VmListPage::onRowPrimaryAction);
    connect(rowDelegate, &VmRowDelegate::moreRequested,
            this, &VmListPage::onRowMoreRequested);
    m_stack->addWidget(m_view);

    m_emptyLabel = new QLabel(tr("暂无虚拟机。若刚启动 libvirtd，请点击「刷新」。"), m_stack);
    m_emptyLabel->setObjectName(QStringLiteral("vmEmptyLabel"));
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setWordWrap(true);
    m_stack->addWidget(m_emptyLabel);

    // ---- 右侧详情栏：未选中=总览，单选=详情，多选=批量摘要 ----
    m_detailPane = new QWidget(splitter);
    // 只在分割处画一条淡线，避免三栏糊成一片；用 ID 选择器防止样式透给子控件。
    m_detailPane->setObjectName(QStringLiteral("vmDetailPane"));
    auto *detailLayout = new QVBoxLayout(m_detailPane);
    // 右侧留 8：原来右内边距为 0，收起按钮的「›」会被窗口右缘切掉半个字形。
    detailLayout->setContentsMargins(12, 2, 8, 0);
    detailLayout->setSpacing(8);

    auto *detailHeader = new QHBoxLayout;
    m_detailTitle = new QLabel(tr("详情"), m_detailPane);
    QFont detailTitleFont = m_detailTitle->font();
    detailTitleFont.setBold(true);
    m_detailTitle->setFont(detailTitleFont);
    // B4a：pin 按钮——固定后详情栏在窄屏/切换选择时保持可见。
    m_detailPin = new QToolButton(m_detailPane);
    m_detailPin->setObjectName(QStringLiteral("vmDetailPin"));
    m_detailPin->setCheckable(true);
    m_detailPin->setAutoRaise(true);
    // 原来用 📌 emoji：在部分字体回落下会被画成彩色小图标，与旁边矢量的界面元素
    // 完全不是一个语言，还看不清。改成文字开关，语义直白、随主题变色。
    m_detailPin->setText(tr("钉住"));
    m_detailPin->setToolTip(tr("固定详情栏（切换虚拟机/窄屏不再自动收起）"));
    // 两个工具按钮统一 24×24 命中区：原来只有字形大小，点起来偏难、基线也不齐。
    m_detailPin->setFixedSize(24, 24);
    // pin 选中态样式同样交给 applyThemeChrome()：品牌色在亮/暗主题下是两套值。
    // 这里不再放「› 收起」：顶部工具栏已有「详情」开关做同一件事，
    // 同一动作留两条入口只会让人犹豫点哪个（原来那个还贴着窗口右缘被切掉半个字形）。
    detailHeader->addWidget(m_detailTitle);
    detailHeader->addStretch();
    detailHeader->addWidget(m_detailPin);
    detailLayout->addLayout(detailHeader);

    m_detailStack = new QStackedWidget(m_detailPane);
    m_detailStack->setObjectName(QStringLiteral("vmDetailStack"));

    // 页 0：未选中 → 总览
    auto *overview = new QWidget(m_detailStack);
    auto *overviewLayout = new QVBoxLayout(overview);
    overviewLayout->setContentsMargins(0, 0, 0, 0);
    overviewLayout->setSpacing(6);
    m_overviewCount = new QLabel(overview);
    m_overviewCount->setObjectName(QStringLiteral("vmOverviewCount"));
    QFont countFont = m_overviewCount->font();
    countFont.setPointSizeF(countFont.pointSizeF() + 5);
    countFont.setBold(true);
    m_overviewCount->setFont(countFont);
    m_overviewBreakdown = new QLabel(overview);
    m_overviewBreakdown->setWordWrap(true);
    m_overviewHint = new QLabel(tr("选中一台虚拟机查看详情；把虚拟机拖到左侧文件夹即可归类。"),
                                overview);
    m_overviewHint->setWordWrap(true);
    // 文字色交给 applyThemeChrome()：textColorStyle 吃的是当时调色板里的 Text 色，
    // 构造时固化会在切换暗色后变成「深灰压深底」。
    overviewLayout->addWidget(m_overviewCount);
    overviewLayout->addWidget(m_overviewBreakdown);
    overviewLayout->addSpacing(8);
    overviewLayout->addWidget(m_overviewHint);
    overviewLayout->addStretch();
    m_detailStack->addWidget(overview);

    // 页 1：单选 → 详情
    auto *single = new QWidget(m_detailStack);
    auto *singleLayout = new QVBoxLayout(single);
    singleLayout->setContentsMargins(0, 0, 0, 0);
    singleLayout->setSpacing(6);
    m_detailName = new QLabel(single);
    m_detailName->setObjectName(QStringLiteral("vmDetailName"));
    QFont nameFont = m_detailName->font();
    nameFont.setPointSizeF(nameFont.pointSizeF() + 1);
    nameFont.setBold(true);
    m_detailName->setFont(nameFont);
    m_detailName->setWordWrap(true);
    m_detailName->setTextInteractionFlags(Qt::TextSelectableByMouse);
    // 1.3.2：名称行支持内联重命名（只读标签 / 编辑框切换，不弹 QInputDialog）。
    m_nameEdit = new QLineEdit(single);
    m_nameEdit->setObjectName(QStringLiteral("vmNameEdit"));
    m_nameEdit->setFont(nameFont);
    m_nameEdit->setPlaceholderText(tr("虚拟机名称（回车保存）"));
    m_nameEdit->hide();
    m_nameStack = new QStackedWidget(single);
    m_nameStack->setObjectName(QStringLiteral("vmNameStack"));
    // 名称行只占自己需要的高度，不参与纵向拉伸。
    // 原来它会被详情栈的高度（约 550px）撑成 148px，文字又在框内垂直居中，
    // 「详情」标题和虚拟机名之间就空出一大块——量出来的 nameH=148 就是这个。
    m_nameStack->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    m_detailName->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    m_nameStack->addWidget(m_detailName);
    m_nameStack->addWidget(m_nameEdit);
    auto *renameButton = new QToolButton(single);
    renameButton->setObjectName(QStringLiteral("vmInlineRenameButton"));
    renameButton->setText(QStringLiteral("✎"));
    renameButton->setAutoRaise(true);
    renameButton->setToolTip(tr("在详情栏内重命名（不弹窗）"));
    // 原来只有「✎」字形大小（约 10px），既难点也看不出是按钮；给足命中区与字号。
    QFont renameFont = renameButton->font();
    renameFont.setPointSizeF(renameFont.pointSizeF() + 1.5);
    renameButton->setFont(renameFont);
    renameButton->setFixedSize(22, 22);
    m_renameButton = renameButton;

    // 名称行：名字 + 紧随其后的重命名入口。
    // 之前 ✎ 被推到 stateRow 最右（离名字最远），看起来像贴在边缘的杂点；
    // 放到名字右侧 8px，并做成「平时半隐、悬停该行才实显」，既安静又找得到。
    m_nameRow = new QWidget(single);
    m_nameRow->setObjectName(QStringLiteral("vmNameRow"));
    auto *nameRow = new QHBoxLayout(m_nameRow);
    nameRow->setContentsMargins(0, 0, 0, 0);
    nameRow->setSpacing(8);
    nameRow->addWidget(m_nameStack, 1);
    nameRow->addWidget(renameButton, 0, Qt::AlignVCenter);
    m_nameRow->installEventFilter(this);
    renameButton->installEventFilter(this);
    auto *renameFade = new QGraphicsOpacityEffect(renameButton);
    renameFade->setOpacity(0.0);
    renameButton->setGraphicsEffect(renameFade);
    m_renameFade = renameFade;

    m_detailState = new QLabel(single);
    m_detailState->setObjectName(QStringLiteral("vmDetailState"));
    auto *stateRow = new QHBoxLayout;
    stateRow->addWidget(m_detailState);
    stateRow->addStretch();
    m_detailCpu = new QLabel(single);
    m_detailMemory = new QLabel(single);
    m_detailIp = new QLabel(single);
    m_detailAutostart = new QLabel(single);
    m_detailAutostart->setObjectName(QStringLiteral("vmDetailAutostart"));
    m_detailNote = new QLabel(single);
    m_detailNote->setWordWrap(true);
    m_noteEdit = new QLineEdit(single);
    m_noteEdit->setObjectName(QStringLiteral("vmNoteEdit"));
    m_noteEdit->setPlaceholderText(tr("备注（留空清除，回车保存）"));
    m_noteEdit->hide();
    m_detailUuid = new QLabel(single);
    m_detailUuid->setObjectName(QStringLiteral("vmDetailUuid"));
    m_detailUuid->setTextInteractionFlags(Qt::TextSelectableByMouse);
    // 单行 + 中部省略，避免在连字符处折行（完整值放 ToolTip）。
    m_detailUuid->setWordWrap(false);
    // B4b：备注行用 QStackedWidget 在「只读标签 / 内联编辑框」间切换，不弹顶层窗。
    auto *noteStack = new QStackedWidget(single);
    noteStack->setObjectName(QStringLiteral("vmNoteStack"));
    // 备注行同样不参与纵向拉伸：QStackedWidget 默认会把卡片剩余高度吃掉，
    // 结果「位置与标识」卡里备注那一行被撑高、文字浮在中间，卡片跟着变高。
    noteStack->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    m_detailNote->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    noteStack->addWidget(m_detailNote);
    noteStack->addWidget(m_noteEdit);
    // 两张卡：规格（用来判断够不够用）/ 位置与标识（用来找它、复制它）。
    // 原来四行规格 + 备注 + UUID 平铺成一条表单，扫读时没有停顿点。
    const auto makeCard = [single](const QString &caption, QLayout *body) {
        auto *card = new QFrame(single);
        card->setObjectName(QStringLiteral("vmDetailCard"));
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(10, 8, 10, 10);
        cardLayout->setSpacing(6);
        auto *captionLabel = new QLabel(caption, card);
        captionLabel->setObjectName(QStringLiteral("vmDetailCardCaption"));
        QFont captionFont = captionLabel->font();
        captionFont.setPointSizeF(captionFont.pointSizeF() - 1);
        captionLabel->setFont(captionFont);
        cardLayout->addWidget(captionLabel);
        cardLayout->addLayout(body);
        return card;
    };

    auto *specForm = new QFormLayout;
    specForm->setContentsMargins(0, 0, 0, 0);
    specForm->setHorizontalSpacing(12);
    specForm->setVerticalSpacing(5);
    specForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    specForm->addRow(tr("CPU"), m_detailCpu);
    specForm->addRow(tr("内存"), m_detailMemory);
    specForm->addRow(tr("IP"), m_detailIp);
    specForm->addRow(tr("开机自启"), m_detailAutostart);
    for (const auto &row : {std::pair{QStringLiteral("CPU"), static_cast<QWidget *>(m_detailCpu)},
                            std::pair{QStringLiteral("内存"), static_cast<QWidget *>(m_detailMemory)},
                            std::pair{QStringLiteral("IP"), static_cast<QWidget *>(m_detailIp)},
                            std::pair{QStringLiteral("开机自启"), static_cast<QWidget *>(m_detailAutostart)}}) {
        if (auto *label = qobject_cast<QLabel *>(specForm->labelForField(row.second)))
            m_formLabels << label;
    }

    auto *placeForm = new QFormLayout;
    placeForm->setContentsMargins(0, 0, 0, 0);
    placeForm->setHorizontalSpacing(12);
    placeForm->setVerticalSpacing(5);
    placeForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    placeForm->addRow(tr("备注"), noteStack);
    placeForm->addRow(tr("UUID"), m_detailUuid);
    m_detailUuidLabel = qobject_cast<QLabel *>(placeForm->labelForField(m_detailUuid));
    if (auto *label = qobject_cast<QLabel *>(placeForm->labelForField(noteStack)))
        m_formLabels << label;

    singleLayout->addWidget(m_nameRow);
    singleLayout->addLayout(stateRow);
    singleLayout->addWidget(makeCard(tr("运行规格"), specForm));
    singleLayout->addWidget(makeCard(tr("位置与标识"), placeForm));
    singleLayout->addSpacing(8);
    // 详情栏是“主要操作一次可达”的位置，这里用真按钮而不是扁平工具按钮。
    auto *singleActions = new QHBoxLayout;
    auto *openButton = new QPushButton(tr("打开显示"), single);
    openButton->setObjectName(QStringLiteral("vmOpenButton"));
    openButton->setDefault(true);
    m_openButton = openButton;
    openButton->setEnabled(m_viewAction->isEnabled());
    connect(m_viewAction, &QAction::changed, openButton, [this, openButton] {
        openButton->setEnabled(m_viewAction->isEnabled());
    });
    connect(openButton, &QPushButton::clicked, this, &VmListPage::openDisplayForSelection);
    auto *configureButton = new QPushButton(tr("配置…"), single);
    configureButton->setEnabled(m_configureAction->isEnabled());
    connect(m_configureAction, &QAction::changed, configureButton, [this, configureButton] {
        configureButton->setEnabled(m_configureAction->isEnabled());
    });
    connect(configureButton, &QPushButton::clicked, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            emit configureRequested(name);
    });
    auto *editNoteButton = new QPushButton(tr("改备注"), single);
    editNoteButton->setObjectName(QStringLiteral("vmEditNoteButton"));
    editNoteButton->setToolTip(tr("在详情栏内编辑备注（不弹窗）"));
    singleActions->addWidget(openButton);
    singleActions->addWidget(configureButton);
    singleActions->addWidget(editNoteButton);
    singleActions->addStretch();
    singleLayout->addLayout(singleActions);
    singleLayout->addStretch();
    m_detailStack->addWidget(single);

    // 页 2：多选 → 批量摘要
    auto *multi = new QWidget(m_detailStack);
    auto *multiLayout = new QVBoxLayout(multi);
    multiLayout->setContentsMargins(0, 0, 0, 0);
    multiLayout->setSpacing(6);
    m_multiSummary = new QLabel(multi);
    QFont multiFont = m_multiSummary->font();
    multiFont.setBold(true);
    m_multiSummary->setFont(multiFont);
    m_multiSummary->setWordWrap(true);
    auto *multiHint = new QLabel(tr("批量操作可用：启动、关机；其余操作请单选一台。"), multi);
    multiHint->setWordWrap(true);
    m_multiHint = multiHint;
    multiLayout->addWidget(m_multiSummary);
    multiLayout->addWidget(multiHint);
    multiLayout->addSpacing(8);
    auto *multiActions = new QHBoxLayout;
    multiActions->addWidget(makeButton(m_startAction));
    multiActions->addWidget(makeButton(m_shutdownAction));
    multiActions->addStretch();
    multiLayout->addLayout(multiActions);
    multiLayout->addStretch();
    m_detailStack->addWidget(multi);

    // 页 3（B4b）：日志子页——替代原 QDialog，日志在详情栏内展开。
    auto *logPage = new QWidget(m_detailStack);
    logPage->setObjectName(QStringLiteral("vmLogPane"));
    auto *logLayout = new QVBoxLayout(logPage);
    logLayout->setContentsMargins(0, 0, 0, 0);
    logLayout->setSpacing(6);
    auto *logHeader = new QHBoxLayout;
    m_logName = QString();
    auto *logTitle = new QLabel(tr("日志"), logPage);
    logTitle->setObjectName(QStringLiteral("vmLogTitle"));
    QFont logTitleFont = logTitle->font();
    logTitleFont.setBold(true);
    logTitle->setFont(logTitleFont);
    auto *logBack = new QToolButton(logPage);
    logBack->setText(QStringLiteral("‹"));
    logBack->setAutoRaise(true);
    logBack->setToolTip(tr("返回详情"));
    logHeader->addWidget(logTitle);
    logHeader->addStretch();
    logHeader->addWidget(logBack);
    logLayout->addLayout(logHeader);
    m_logView = new QPlainTextEdit(logPage);
    m_logView->setObjectName(QStringLiteral("vmLogView"));
    m_logView->setReadOnly(true);
    m_logView->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_logView->setMinimumWidth(240);
    logLayout->addWidget(m_logView, 1);
    m_detailStack->addWidget(logPage);
    connect(logBack, &QToolButton::clicked, this, [this] {
        m_logName.clear();
        m_detailStack->setCurrentIndex(selectedNames().size() >= 2 ? 2
                                       : (selectedNames().isEmpty() ? 0 : 1));
    });

    // 页 4（1.3.3）：配置内嵌宿主——按需放入 VmDetailPage（900px 表单，进入时加宽详情栏）。
    m_configHost = new QWidget(m_detailStack);
    m_configHost->setObjectName(QStringLiteral("vmConfigHost"));
    auto *configLayout = new QVBoxLayout(m_configHost);
    configLayout->setContentsMargins(0, 0, 0, 0);
    configLayout->setSpacing(4);
    auto *configHeader = new QHBoxLayout;
    auto *configTitle = new QLabel(tr("配置"), m_configHost);
    QFont configTitleFont = configTitle->font();
    configTitleFont.setBold(true);
    configTitle->setFont(configTitleFont);
    auto *configBack = new QToolButton(m_configHost);
    configBack->setObjectName(QStringLiteral("vmConfigBack"));
    configBack->setText(QStringLiteral("‹"));
    configBack->setAutoRaise(true);
    configBack->setToolTip(tr("返回详情"));
    configHeader->addWidget(configTitle);
    configHeader->addStretch();
    configHeader->addWidget(configBack);
    configLayout->addLayout(configHeader);
    connect(configBack, &QToolButton::clicked, this, [this] {
        if (!confirmDiscardConfigChanges())
            return;
        m_detailStack->setCurrentIndex(selectedNames().size() >= 2 ? 2
                                       : (selectedNames().isEmpty() ? 0 : 1));
        restoreConfigLayout();
    });
    m_detailStack->addWidget(m_configHost);

    detailLayout->addWidget(m_detailStack, 1);
    m_detailPane->setMinimumWidth(216);
    m_detailPane->setMaximumWidth(300);
    splitter->addWidget(m_detailPane);

    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setStretchFactor(2, 0);
    splitter->setChildrenCollapsible(false);

    layout->addWidget(splitter, 1);

    // 1.3.3：配置请求在页内消化（不再由 main.cpp 弹顶层 QDialog）。
    connect(this, &VmListPage::configureRequested,
            this, &VmListPage::showConfigInline);
    connect(m_detailToggle, &QToolButton::toggled, this, [this](bool on) {
        m_detailPreferred = on;
        m_detailPane->setVisible(on);
        if (!on && m_detailPinned && m_detailPin) {
            // 用户主动从工具栏关掉详情，视为取消 pin。
            m_detailPinned = false;
            m_detailPin->setChecked(false);
        }
    });
    // B4a：pin 切换。固定后窄屏不再自动收起（见 applyResponsiveLayout）。
    connect(m_detailPin, &QToolButton::toggled, this, [this](bool on) {
        m_detailPinned = on;
        if (on) {
            m_detailPreferred = true;
            m_detailPane->setVisible(true);
            {
                const QSignalBlocker blocker(m_detailToggle);
                m_detailToggle->setChecked(true);
            }
        }
    });
    // B4b：备注内联编辑——进入编辑、回车/失焦保存，全程不弹顶层窗。
    connect(editNoteButton, &QPushButton::clicked, this, [this, noteStack] {
        const QString name = singleSelectedName();
        if (name.isEmpty())
            return;
        const auto *info = selectedInfo();
        m_noteEdit->setText(info ? info->note : QString());
        noteStack->setCurrentIndex(1);
        m_noteEdit->setFocus();
        m_noteEdit->selectAll();
    });
    const auto commitNote = [this, noteStack] {
        if (noteStack->currentIndex() != 1)
            return;
        noteStack->setCurrentIndex(0);
        const QString name = singleSelectedName();
        if (name.isEmpty())
            return;
        const auto *info = selectedInfo();
        const QString oldNote = info ? info->note : QString();
        const QString newNote = m_noteEdit->text().trimmed();
        if (newNote != oldNote)
            m_service->setNote(name, newNote);
    };
    connect(m_noteEdit, &QLineEdit::returnPressed, this, commitNote);
    connect(m_noteEdit, &QLineEdit::editingFinished, this, commitNote);

    // 1.3.2：重命名内联——复用 m_renameAction 的 enabled 校验（UEFI 域禁用），
    // 点击编辑→回车/失焦保存，走同一 service 路径（NVRAM 校验仍在底层）。
    renameButton->setEnabled(m_renameAction->isEnabled());
    connect(m_renameAction, &QAction::changed, renameButton, [this, renameButton] {
        renameButton->setEnabled(m_renameAction->isEnabled());
    });
    connect(renameButton, &QToolButton::clicked, this, [this] {
        beginInlineRename();
    });
    const auto commitName = [this] {
        if (m_nameStack->currentIndex() != 1)
            return;
        m_nameStack->setCurrentIndex(0);
        const QString name = singleSelectedName();
        const QString newName = m_nameEdit->text().trimmed();
        if (!name.isEmpty() && !newName.isEmpty() && newName != name)
            m_service->renameDomain(name, newName);
    };
    connect(m_nameEdit, &QLineEdit::returnPressed, this, commitName);
    connect(m_nameEdit, &QLineEdit::editingFinished, this, commitName);

    // ---- 文件夹与拖拽 ----
    m_org = m_orgStore.load();
    m_model->setOrganization(m_org);
    rebuildFolderList();
    connect(m_folderList, &QListWidget::currentRowChanged, this, &VmListPage::onFolderSelected);
    connect(m_folderList, &QListWidget::customContextMenuRequested,
            this, &VmListPage::onFolderContextMenu);
    // 下拉和文件夹栏是同一份数据的两种呈现，始终以列表为准。
    connect(m_folderCombo, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
        if (index >= 0 && index < m_folderList->count())
            m_folderList->setCurrentRow(index);
    });
    connect(m_view, &QTableView::customContextMenuRequested,
            this, &VmListPage::onViewContextMenu);
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            [this] {
                // 1.3.3：在配置页切换虚拟机 → 提示后放弃未保存修改（拦截在此处，
                // updateDetailPanel 随后把栈切回单选页）。
                if (m_detailStack && m_detailStack->currentIndex() == 4
                    && !confirmDiscardConfigChanges()) {
                    // 用户拒绝放弃：把选择恢复到配置页那台，保持状态一致。
                    const QSignalBlocker blocker(m_view->selectionModel());
                    for (int r = 0; r < m_model->rowCount(); ++r) {
                        if (m_model->data(m_model->index(r, VmListModel::Name)).toString()
                            == (m_configPage ? m_configPage->domainName() : QString())) {
                            m_view->selectionModel()->select(
                                m_model->index(r, 0),
                                QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                            break;
                        }
                    }
                    return;
                }
                if (m_detailStack && m_detailStack->currentIndex() == 4)
                    restoreConfigLayout();
                updateDetailPanel();
            });
    connect(m_model, &VmListModel::orderChanged, this, &VmListPage::onOrderChanged);
    // 重命名后归属与顺序都以域名为键，必须跟着改名，否则会掉进“未分类”。
    if (m_service) {
        connect(m_service, &LibvirtService::domainRenamed, this,
            [this](const QString &oldName, const QString &newName) {
                vmorg::renameDomain(&m_org, oldName, newName);
                m_model->setOrganization(m_org);
                saveOrganization();
                rebuildFolderList();
            });
    }

    // ---- 连接 ----
    // 列表约每 3 秒刷新一次；模型 reset 会清空选中，导致「更多」菜单/操作按钮失效。
    // 刷新前后按名称恢复选中，保证用户的选择不因后台刷新丢失。
    connect(m_model, &QAbstractItemModel::modelAboutToBeReset, this, [this] {
        m_selectionBeforeReset = selectedNames();
    });
    connect(m_model, &QAbstractItemModel::modelReset, this, [this] {
        if (!m_selectionBeforeReset.isEmpty())
            restoreSelection(m_selectionBeforeReset);
        else if (!m_model->lastDragNames().isEmpty())
            restoreSelection(m_model->lastDragNames());
        // 刷新后域名集合可能变化，文件夹计数需要跟着更新。
        rebuildFolderList();
        updateActions();
        updateDetailPanel();
        openPendingViewers();
    });
    connect(refresh, &QToolButton::clicked, this, &VmListPage::refreshRequested);
    connect(m_createAction, &QAction::triggered, this, &VmListPage::createRequested);
    connect(m_importAction, &QAction::triggered, this, &VmListPage::importBackup);
    connect(m_startAction, &QAction::triggered, this, [this] {
        const QStringList names = selectedNames();
        if (names.isEmpty())
            return;
        m_pendingAutoOpen.clear();
        if (m_appConfig && m_appConfig->autoOpenViewer())
            m_pendingAutoOpen = names;
        m_service->startDomains(names);
    });
    connect(m_shutdownAction, &QAction::triggered, this, [this] {
        const QStringList names = selectedNames();
        if (!names.isEmpty())
            m_service->shutdownDomains(names);
    });

    connect(m_pauseAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            m_service->pauseDomain(name);
    });
    connect(m_resumeAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            m_service->resumeDomain(name);
    });
    // 强制操作统一二次确认：可通过设置里的 confirmForceOff 关掉确认。
    const auto confirmForce = [this](const QString &title, const QString &text) {
        const bool needConfirm = !m_appConfig || m_appConfig->confirmForceOff();
        return !needConfirm
               || QMessageBox::warning(this, title, text,
                                       QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes;
    };
    connect(m_forceOffAction, &QAction::triggered, this, [this, confirmForce] {
        const QString name = singleSelectedName();
        if (name.isEmpty())
            return;
        if (!confirmForce(tr("强制关机"),
                          tr("强制关机相当于直接断电，「%1」中未保存的数据可能丢失。确定继续？").arg(name)))
            return;
        m_service->forceOffDomain(name);
    });
    connect(m_forceRebootAction, &QAction::triggered, this, [this, confirmForce] {
        const QString name = singleSelectedName();
        if (name.isEmpty())
            return;
        if (!confirmForce(tr("强制重启"),
                          tr("强制重启相当于先断电再开机，「%1」中未保存的数据可能丢失。"
                             "仅在系统卡死、正常重启无响应时使用。确定继续？").arg(name)))
            return;
        m_service->forceRebootDomain(name);
    });
    connect(m_rebootAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (name.isEmpty())
            return;
        if (QMessageBox::question(this, tr("重启"), tr("确定重启「%1」？").arg(name))
            == QMessageBox::Yes) {
            m_service->rebootDomain(name);
        }
    });
    connect(m_saveAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            m_service->saveState(name);
    });
    connect(m_restoreAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            m_service->restoreState(name);
    });
    connect(m_discardAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            m_service->discardSavedState(name);
    });
    // 1.3.2：重命名统一走详情栏内联编辑（工具栏/右键/详情✎ 同一入口，不弹 QInputDialog）。
    connect(m_renameAction, &QAction::triggered, this, [this] { beginInlineRename(); });
    connect(m_noteAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (name.isEmpty())
            return;
        const auto *info = selectedInfo();
        bool ok = false;
        const QString note = QInputDialog::getText(this, tr("备注"),
                                                   tr("备注（留空清除）"), QLineEdit::Normal,
                                                   info ? info->note : QString(), &ok);
        if (ok)
            m_service->setNote(name, note);
    });
    connect(m_mediaAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (name.isEmpty())
            return;
        // 1.3.5：换 ISO 不再弹系统文件对话框，落到内嵌配置页「磁盘与存储」分节，
        // 由页内 ISO 库选择面板完成（磁盘页仍留「浏览文件…」兜底）。
        showConfigInline(name);
        if (m_configPage)
            m_configPage->showDiskSection();
    });
    connect(m_sendKeyAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            m_service->sendKey(name, QStringLiteral("Ctrl+Alt+Del"));
    });
    connect(m_configureAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            emit configureRequested(name);
    });
    connect(m_viewAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            openDisplay(name);
    });
    connect(m_logAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (name.isEmpty() || !m_helper)
            return;
        m_pendingLogName = name;
        m_helper->readVmLog(name);
    });
    if (m_helper) {
        connect(m_helper, &HelperClient::finished, this,
                [this](HelperClient::Result result, const QString &output,
                       const QString &error) {
                    if (m_pendingLogName.isEmpty())
                        return;
                    const QString name = m_pendingLogName;
                    m_pendingLogName.clear();

                    // B4b：日志在详情栏内子页展开，不再新建顶层 QDialog。
                    if (!m_logView || !m_detailStack)
                        return;
                    if (result == HelperClient::Result::Success)
                        m_logView->setPlainText(output.isEmpty() ? tr("（日志为空）") : output);
                    else if (result == HelperClient::Result::Cancelled)
                        m_logView->setPlainText(tr("已取消授权。"));
                    else
                        m_logView->setPlainText(error.isEmpty()
                                                    ? tr("读取日志失败，可能需要管理员授权。")
                                                    : error);
                    m_logName = name;
                    if (auto *title = findChild<QLabel *>(QStringLiteral("vmLogTitle")))
                        title->setText(tr("日志 - %1").arg(name));
                    m_detailPane->setVisible(true);
                    {
                        const QSignalBlocker blocker(m_detailToggle);
                        m_detailToggle->setChecked(true);
                    }
                    m_detailStack->setCurrentIndex(3);
                });
    }
    connect(m_view, &QTableView::doubleClicked, this, [this](const QModelIndex &index) {
        const auto *info = m_model->domainAt(index.row());
        if (!info)
            return;
        // D1：运行中/暂停双击打开显示，其余仍进入配置。
        if (vmstate::canOpenDisplay(info->state))
            openDisplay(info->name);
        else
            emit configureRequested(info->name);
    });
    connect(m_deleteAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (name.isEmpty())
            return;
        QMessageBox box(this);
        box.setIcon(QMessageBox::Warning);
        box.setWindowTitle(tr("删除虚拟机"));
        box.setText(tr("确定删除「%1」？将同时删除其全部快照。").arg(name));
        QAbstractButton *keep = box.addButton(tr("删除，保留磁盘"), QMessageBox::DestructiveRole);
        QAbstractButton *wipe = box.addButton(tr("删除并删除磁盘"), QMessageBox::DestructiveRole);
        box.addButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() == keep)
            m_service->removeDomain(name, false);
        else if (box.clickedButton() == wipe)
            m_service->removeDomain(name, true);
    });

    connect(m_model, &QAbstractItemModel::modelReset, this, &VmListPage::updateActions);
    connect(m_model, &QAbstractItemModel::rowsInserted, this, &VmListPage::updateActions);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &VmListPage::updateActions);
    // 模型变化时同步「空列表」占位页，否则首次连接后加载到的虚拟机会被占位页挡住。
    connect(m_model, &QAbstractItemModel::modelReset, this, &VmListPage::updateEmptyState);
    connect(m_model, &QAbstractItemModel::rowsInserted, this, &VmListPage::updateEmptyState);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &VmListPage::updateEmptyState);
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &VmListPage::updateActions);

    updateEmptyState();
    updateActions();
    applyThemeChrome();
}

void VmListPage::applyThemeChrome()
{
    const auto helper = DGuiApplicationHelper::instance();
    const bool dark = helper && helper->themeType() == DGuiApplicationHelper::DarkType;
    const uitokens::Theme theme = dark ? uitokens::Theme::Dark : uitokens::Theme::Light;
    const auto role = [theme](uitokens::Role r) { return uitokens::roleColor(theme, r); };

    // 选中项底色用品牌色：亮色下实心配白字；暗色下品牌是浅薄荷，
    // 实心会变成一块刺眼的亮块，改用 22% 透明度的薄荷底 + 薄荷字。
    QColor selectBgColor(role(uitokens::Role::Brand));
    QString selectFg;
    if (dark) {
        selectBgColor.setAlpha(56);
        selectFg = role(uitokens::Role::Brand);
    } else {
        selectFg = QStringLiteral("#ffffff");
    }
    const QString selectBg = QStringLiteral("rgba(%1,%2,%3,%4)")
                                 .arg(selectBgColor.red())
                                 .arg(selectBgColor.green())
                                 .arg(selectBgColor.blue())
                                 .arg(selectBgColor.alpha());

    if (m_folderList) {
        m_folderList->setStyleSheet(
            QStringLiteral("#vmFolderList { background-color: %1; color: %2;"
                           " selection-background-color: %3; selection-color: %4; }"
                           "QListWidget::item { padding: 5px 6px; border-radius: 6px; }"
                           "QListWidget::item:selected { background: %3; color: %4; }")
                .arg(role(uitokens::Role::Surface2), role(uitokens::Role::TextPrimary),
                     selectBg, selectFg));
    }
    if (m_detailPane) {
        m_detailPane->setStyleSheet(
            QStringLiteral("#vmDetailPane { border-left: 1px solid %1; }")
                .arg(role(uitokens::Role::Surface3)));
    }
    // 列表容器与详情卡：亮色下「更白」，暗色下「更亮一档」，靠表面色差分块，
    // 不额外画分隔线（三栏已经有一条竖线，再多就花了）。
    if (auto *listCard = findChild<QWidget *>(QStringLiteral("vmListCard"))) {
        // 卡片用第二级表面色：亮色下比白底暗一档、暗色下比页面亮一档，
        // 若用纯表面白，在亮色里就与列表自身的白底重合成一片（第一版就是这样没显出来）。
        // 列表本体背景设透明，让卡片的底色从行间与空白区透出来。
        listCard->setStyleSheet(
            QStringLiteral("#vmListCard { background-color: %1; border: 1px solid %2;"
                           " border-radius: 12px; }"
                           "#vmListCard QTableView { background: transparent; }")
                .arg(role(uitokens::Role::Surface2), role(uitokens::Role::Surface3)));
    }
    for (QFrame *card : findChildren<QFrame *>(QStringLiteral("vmDetailCard"))) {
        card->setStyleSheet(
            QStringLiteral("#vmDetailCard { background-color: %1; border: 1px solid %2;"
                           " border-radius: 10px; }")
                .arg(role(uitokens::Role::Surface), role(uitokens::Role::Surface3)));
    }
    for (QLabel *caption : findChildren<QLabel *>(QStringLiteral("vmDetailCardCaption"))) {
        // 卡标题是分组的锚点，用次要文字色而不是三级：三级在暗色下几乎糊掉。
        caption->setStyleSheet(
            QStringLiteral("color: %1;").arg(role(uitokens::Role::TextSecondary)));
    }
    // 详情栏主按钮：三个按钮原来同权重，用户不知道该点哪个。只留一个实心。
    if (m_openButton) {
        const QString onPrimary = dark ? QStringLiteral("#0d1512") : QStringLiteral("#ffffff");
        m_openButton->setStyleSheet(
            QStringLiteral("QPushButton#vmOpenButton { background-color: %1; color: %2;"
                           " border: none; border-radius: 6px; padding: 5px 14px; }"
                           "QPushButton#vmOpenButton:disabled { background-color: %3; color: %4; }")
                .arg(role(uitokens::Role::Brand), onPrimary,
                     role(uitokens::Role::Surface3), role(uitokens::Role::TextTertiary)));
    }
    if (m_detailPin) {
        m_detailPin->setStyleSheet(
            QStringLiteral("QToolButton#vmDetailPin:checked { background: %1;"
                           " border-radius: 4px; color: %2; }")
                .arg(selectBg, selectFg));
    }
    if (m_renameButton)
        m_renameButton->setStyleSheet(QStringLiteral("color: %1;").arg(role(uitokens::Role::Brand)));

    // 表单标签 / 说明文字：次要层级，亮暗各自一套，且不再依赖构造时的调色板快照。
    const QString secondaryStyle =
        QStringLiteral("color: %1;").arg(role(uitokens::Role::TextSecondary));
    for (QLabel *label : m_formLabels) {
        if (label)
            label->setStyleSheet(secondaryStyle);
    }
    if (m_overviewHint)
        m_overviewHint->setStyleSheet(secondaryStyle);
    if (m_multiHint)
        m_multiHint->setStyleSheet(secondaryStyle);
    // UUID 用三级文字：亮色 #5f6b76（原 palette(mid) 在白底上只有 2.2:1，几乎看不见）。
    if (m_detailUuid)
        m_detailUuid->setStyleSheet(
            QStringLiteral("color: %1;").arg(role(uitokens::Role::TextTertiary)));
}

void VmListPage::setConnectionState(bool connected, const QString &message)
{
    m_connected = connected;
    if (connected) {
        m_status->setText(tr("已连接 qemu:///system"));
        m_status->setStyleSheet(QString());
    } else {
        m_status->setText(message.isEmpty() ? tr("libvirt 未连接") : message);
        m_status->setStyleSheet(uitokens::errorTextStyle());
    }
    updateActions();
}

void VmListPage::showOperationResult(bool ok, const QString &message)
{
    if (m_importProgress) {
        m_importProgress->close();
        m_importProgress->deleteLater();
        m_importProgress = nullptr;
    }
    if (ok) {
        m_status->setText(message);
        m_status->setToolTip(QString());
    } else {
        // 启动失败时不要再打开显示，避免 virt-viewer 一直等待。
        m_pendingAutoOpen.clear();
        const errorl10n::Result translated = errorl10n::translate(message);
        m_status->setText(translated.message);
        m_status->setToolTip(translated.mapped && translated.detail != translated.message
                                 ? tr("原文：%1").arg(translated.detail)
                                 : QString());
    }
    m_status->setStyleSheet(ok ? uitokens::successTextStyle()
                               : uitokens::errorTextStyle());
}

void VmListPage::setPools(const QVector<libvirtdata::PoolDetail> &pools)
{
    m_pools = pools;
}

void VmListPage::showImportProgress(int percent, const QString &message)
{
    if (!m_importProgress)
        return;
    m_importProgress->setValue(qBound(0, percent, 100));
    if (!message.isEmpty())
        m_importProgress->setLabelText(message);
}

void VmListPage::importBackup()
{
    if (!m_service)
        return;

    const QString dir = QFileDialog::getExistingDirectory(this, tr("选择备份目录"));
    if (dir.isEmpty())
        return;

    const importlogic::BackupInfo backup = importlogic::inspectBackupDir(dir);
    if (!backup.ok) {
        QMessageBox::warning(this, tr("导入恢复"), backup.error);
        return;
    }
    if (m_pools.isEmpty()) {
        QMessageBox::warning(
            this, tr("导入恢复"),
            tr("没有可用的存储池，请先在「存储池」页创建，或点击刷新后重试。"));
        return;
    }

    QStringList existingNames;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        if (const auto *info = m_model->domainAt(row))
            existingNames << info->name;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("导入恢复"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *nameEdit = new QLineEdit(
        importlogic::defaultRestoreName(backup.domainName, existingNames), &dialog);
    auto *poolCombo = new QComboBox(&dialog);
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        poolCombo->addItem(tr("%1（可用 %2 GiB）").arg(pool.name).arg(pool.availableGiB),
                           pool.name);
    }
    form->addRow(tr("来源虚拟机"), new QLabel(backup.domainName, &dialog));
    form->addRow(tr("磁盘数量"), new QLabel(QString::number(backup.disks.size()), &dialog));
    form->addRow(tr("新名称"), nameEdit);
    form->addRow(tr("目标存储池"), poolCombo);
    layout->addLayout(form);

    auto *note = new QLabel(
        tr("备份磁盘会复制到所选存储池，并生成新的 UUID、MAC 与磁盘路径；"
           "恢复后需手动开机。"),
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

    const QString name = nameEdit->text().trimmed();
    const QString problem = domaincopy::nameError(name, existingNames);
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("导入恢复"), problem);
        return;
    }
    if (poolCombo->currentIndex() < 0) {
        QMessageBox::warning(this, tr("导入恢复"), tr("请选择目标存储池。"));
        return;
    }

    if (m_importProgress) {
        m_importProgress->close();
        m_importProgress->deleteLater();
    }
    auto *progress = new QProgressDialog(tr("正在导入恢复…"), tr("取消"), 0, 100, this);
    progress->setWindowTitle(tr("导入恢复"));
    progress->setWindowModality(Qt::WindowModal);
    progress->setMinimumDuration(0);
    progress->setAutoClose(false);
    progress->setAutoReset(false);
    connect(progress, &QProgressDialog::canceled, this, [this] {
        if (m_service)
            m_service->cancelCopy();
    });
    m_importProgress = progress;
    progress->show();

    m_service->importDomainBackup(dir, name, poolCombo->currentData().toString());
}

QStringList VmListPage::selectedNames() const
{
    QStringList names;
    const QModelIndexList rows = m_view->selectionModel()->selectedRows(0);
    for (const QModelIndex &index : rows) {
        const auto *info = m_model->domainAt(index.row());
        if (info)
            names << info->name;
    }
    return names;
}

void VmListPage::restoreSelection(const QStringList &names)
{
    QItemSelectionModel *selection = m_view->selectionModel();
    if (!selection)
        return;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const auto *info = m_model->domainAt(row);
        if (info && names.contains(info->name))
            selection->select(m_model->index(row, 0),
                              QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
}

QString VmListPage::singleSelectedName()
{
    const QStringList names = selectedNames();
    if (names.size() == 1)
        return names.first();
    m_status->setText(tr("请先选择一台虚拟机"));
    m_status->setStyleSheet(uitokens::errorTextStyle());
    return QString();
}

const libvirtdata::DomainInfo *VmListPage::selectedInfo() const
{
    const QModelIndexList rows = m_view->selectionModel()->selectedRows(0);
    if (rows.size() != 1)
        return nullptr;
    return m_model->domainAt(rows.first().row());
}

void VmListPage::updateActions()
{
    const bool enabled = m_connected && m_service;
    const QStringList names = selectedNames();
    const auto *info = selectedInfo();
    const vmstate::PowerState state = info ? info->state : vmstate::PowerState::Unknown;

    bool anyStart = false;
    bool anyShutdown = false;
    for (const QString &name : names) {
        for (int row = 0; row < m_model->rowCount(); ++row) {
            const auto *rowInfo = m_model->domainAt(row);
            if (rowInfo && rowInfo->name == name) {
                anyStart = anyStart || vmstate::canStart(rowInfo->state);
                anyShutdown = anyShutdown || vmstate::canShutdown(rowInfo->state);
                break;
            }
        }
    }

    const bool one = info != nullptr;
    m_createAction->setEnabled(enabled);
    m_importAction->setEnabled(enabled);
    m_startAction->setEnabled(enabled && anyStart);
    m_shutdownAction->setEnabled(enabled && anyShutdown);
    m_deleteAction->setEnabled(enabled && one && state == vmstate::PowerState::Shutoff);
    m_forceOffAction->setEnabled(enabled && one && state != vmstate::PowerState::Shutoff
                                 && state != vmstate::PowerState::Unknown);
    m_forceRebootAction->setEnabled(enabled && one && state != vmstate::PowerState::Shutoff
                                    && state != vmstate::PowerState::Unknown);
    m_pauseAction->setEnabled(enabled && one && state == vmstate::PowerState::Running);
    m_resumeAction->setEnabled(enabled && one && state == vmstate::PowerState::Paused);
    m_rebootAction->setEnabled(enabled && one && state == vmstate::PowerState::Running);
    m_saveAction->setEnabled(enabled && one && vmstate::canSave(state));
    m_restoreAction->setEnabled(enabled && one && state == vmstate::PowerState::Shutoff);
    m_discardAction->setEnabled(enabled && one && state == vmstate::PowerState::Shutoff);
    const auto *selected = selectedInfo();
    const bool uefiRenameBlocked = selected && selected->uefi;
    m_renameAction->setEnabled(enabled && one && state == vmstate::PowerState::Shutoff
                               && !uefiRenameBlocked);
    m_renameAction->setToolTip(uefiRenameBlocked
                                   ? tr("UEFI 虚拟机重命名后 NVRAM 不会同步，已禁用")
                                   : QString());
    m_noteAction->setEnabled(enabled && one);
    m_mediaAction->setEnabled(enabled && one);
    m_sendKeyAction->setEnabled(enabled && one && state == vmstate::PowerState::Running);
    m_configureAction->setEnabled(enabled && one);
    m_viewAction->setEnabled(enabled && one);
    m_logAction->setEnabled(enabled && one);
    m_moreButton->setEnabled(enabled && one);
    updateDetailPanel();
}

void VmListPage::openDisplay(const QString &name)
{
    const libvirtdata::DomainInfo *info = nullptr;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const auto *candidate = m_model->domainAt(row);
        if (candidate && candidate->name == name) {
            info = candidate;
            break;
        }
    }
    if (!info)
        return;
    if (!vmstate::canOpenDisplay(info->state)) {
        QMessageBox::information(this, tr("打开显示"), tr("请先启动「%1」。").arg(name));
        return;
    }

    const QString shareDir = sharelogic::spiceFolder(name);
    QString error;
    bool ok = false;
    if (m_viewerConfig && m_viewerConfig->tabbedViewerMode() && m_viewerSessions) {
        ok = m_viewerSessions->open(name, shareDir, QString(), &error);
    } else {
        ok = viewer::launch(name, false, &error, shareDir);
    }
    if (!ok)
        showOperationResult(false, tr("打开显示失败：%1").arg(error));
}

void VmListPage::setViewerIntegration(AppConfig *config,
                                      viewer::ViewerSessionManager *manager)
{
    m_viewerConfig = config;
    m_viewerSessions = manager;
}

void VmListPage::openDisplayForSelection()
{
    const QString name = singleSelectedName();
    if (!name.isEmpty())
        openDisplay(name);
}

void VmListPage::openPendingViewers()
{
    if (m_pendingAutoOpen.isEmpty())
        return;
    QStringList remaining;
    for (const QString &name : m_pendingAutoOpen) {
        const libvirtdata::DomainInfo *info = nullptr;
        for (int row = 0; row < m_model->rowCount(); ++row) {
            const auto *candidate = m_model->domainAt(row);
            if (candidate && candidate->name == name) {
                info = candidate;
                break;
            }
        }
        if (!info)
            continue;
        if (vmstate::canOpenDisplay(info->state)) {
            const QString shareDir = sharelogic::spiceFolder(name);
            QString error;
            bool ok = false;
            if (m_viewerConfig && m_viewerConfig->tabbedViewerMode() && m_viewerSessions) {
                ok = m_viewerSessions->open(name, shareDir, QString(), &error);
            } else {
                ok = viewer::launch(name, false, &error, shareDir);
            }
            if (!ok)
                showOperationResult(false, tr("启动后打开显示失败：%1").arg(error));
        } else {
            remaining << name;
        }
    }
    m_pendingAutoOpen = remaining;
}

// ---------------- 详情栏与分档适配 ----------------

void VmListPage::setDetailVisible(bool visible)
{
    // 1.3.3：收起详情栏时若在配置页且有未保存修改 → 提示后放弃。
    if (!visible && m_detailStack && m_detailStack->currentIndex() == 4) {
        if (!confirmDiscardConfigChanges())
            return;
        restoreConfigLayout();
    }
    m_detailPreferred = visible;
    // 用户主动收起（collapse 按钮）视为取消 pin。
    if (!visible && m_detailPinned && m_detailPin) {
        m_detailPinned = false;
        m_detailPin->setChecked(false);
    }
    {
        const QSignalBlocker blocker(m_detailToggle);
        m_detailToggle->setChecked(visible);
    }
    m_detailPane->setVisible(visible);
}

void VmListPage::beginInlineRename()
{
    const QString name = singleSelectedName();
    if (name.isEmpty() || !m_renameAction->isEnabled())
        return;
    // 详情栏收起时先展开，确保在窄屏/总览态下操作项也一步可达。
    if (!m_detailPane->isVisible())
        setDetailVisible(true);
    updateDetailPanel();          // 确保单选页数据已填充（可能刚从总览/多选切回）。
    if (m_detailStack->currentIndex() != 1)
        m_detailStack->setCurrentIndex(1);
    m_nameEdit->setText(name);
    m_nameStack->setCurrentIndex(1);
    m_nameEdit->setFocus();
    m_nameEdit->selectAll();
}

void VmListPage::restoreConfigLayout()
{
    m_detailPane->setMaximumWidth(300);
    if (m_splitter && !m_splitSizesBeforeConfig.isEmpty()) {
        m_splitter->setSizes(m_splitSizesBeforeConfig);
        m_splitSizesBeforeConfig.clear();
    }
}

bool VmListPage::confirmDiscardConfigChanges()
{
    if (!m_configPage || !m_configPage->hasUnsavedChanges())
        return true;
    const int ret = QMessageBox::question(
        this, tr("未保存的修改"),
        tr("配置有未保存的修改，切换或返回将放弃这些修改。是否继续？"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret == QMessageBox::Yes) {
        m_configPage->discardChanges();
        return true;
    }
    return false;
}

void VmListPage::showConfigInline(const QString &name)
{
    if (name.isEmpty())
        return;
    // 已打开同一台 → 直接切回配置页（不重复请求数据）。
    if (m_configPage && m_configPage->domainName() == name) {
        m_detailStack->setCurrentIndex(4);
        return;
    }
    // 换机或首次：先确认放弃未保存修改，再销毁旧实例。
    if (!confirmDiscardConfigChanges())
        return;
    if (m_configPage) {
        m_configHost->layout()->removeWidget(m_configPage);
        m_configPage->deleteLater();
        m_configPage = nullptr;
    }
    m_configPage = new VmDetailPage(name, m_service, m_configHost);
    m_configPage->setAppConfig(m_appConfig);
    m_configHost->layout()->addWidget(m_configPage);

    // 1.3.3：6 条 libvirt 信号从 main.cpp 搬来（与 QDialog 时完全相同的接线）。
    connect(m_service, &LibvirtService::domainDetailReady,
            m_configPage, &VmDetailPage::setDetail);
    connect(m_service, &LibvirtService::snapshotsReady,
            m_configPage, &VmDetailPage::setSnapshots);
    connect(m_service, &LibvirtService::poolsReady,
            m_configPage, &VmDetailPage::setPools);
    connect(m_service, &LibvirtService::importProgress,
            m_configPage, &VmDetailPage::showCopyProgress);
    connect(m_service, &LibvirtService::isoImported,
            m_configPage, &VmDetailPage::handleIsoImported);
    connect(m_service, &LibvirtService::operationFinished,
            m_configPage, &VmDetailPage::showResult);
    connect(m_service, &LibvirtService::readFailed, m_configPage,
            [this, name](const QString &target, const QString &message) {
                if (target == name && m_configPage)
                    m_configPage->showReadError(tr("虚拟机"), message);
            });
    connect(m_configPage, &VmDetailPage::refreshRequested, this, [this, name] {
        m_service->requestDomainDetail(name);
        m_service->requestSnapshots(name);
    });

    // 表单需要更宽：保存当前分栏比例，强制详情栏约 620px（列表让出空间）。
    if (m_splitSizesBeforeConfig.isEmpty() && m_splitter)
        m_splitSizesBeforeConfig = m_splitter->sizes();
    if (m_splitter) {
        const int total = m_splitter->width();
        const int detailW = qMin(620, qMax(480, int(total * 0.52)));
        const int folderW = m_splitSizesBeforeConfig.isEmpty() ? 180 : m_splitSizesBeforeConfig.value(0, 180);
        m_splitter->setSizes({folderW, qMax(260, total - folderW - detailW), detailW});
    }
    m_detailPane->setMaximumWidth(660);
    m_detailStack->setCurrentIndex(4);
    m_service->requestDomainDetail(name);
    m_service->requestSnapshots(name);
    m_service->requestPools();
}

void VmListPage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    applyResponsiveLayout();
}

void VmListPage::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    // 只对调色板变化做响应：StyleChange 是 updateDetailPanel / applyThemeChrome 自己
    // 写样式引起的，响应它会形成 changeEvent → setStyleSheet → changeEvent 的递归。
    if (event->type() == QEvent::PaletteChange) {
        applyThemeChrome();  // 重新下发主题相关样式（QSS 里的 palette() 不会自己重算）
        updateDetailPanel(); // 徽章底色依赖主题亮度
    }
}

void VmListPage::applyResponsiveLayout()
{
    const int w = width();
    // 备注列是“有富余才给”的信息：列表窄时把宽度让给名称，备注仍可在详情栏看。
    if (m_view)
        m_view->setColumnHidden(VmListModel::Note, w < 1220);
    // 三档：宽屏三栏；中屏收起详情栏但保留文件夹；窄屏文件夹栏退化为下拉。
    const bool foldFolder = w < 940;
    const bool roomForDetail = w >= 1140;

    // 档位没变就不干预，用户手动开的详情栏不会被一次微小 resize 关掉。
    if (foldFolder == m_folderFolded && roomForDetail == m_roomy)
        return;
    m_folderFolded = foldFolder;
    m_roomy = roomForDetail;

    if (m_folderPane)
        m_folderPane->setVisible(!foldFolder);
    if (m_folderCombo)
        m_folderCombo->setVisible(foldFolder);

    // B4a：pin 后忽略窄屏档位限制，详情栏保持可见（用户已明确表达优先级）。
    const bool detailVisible = m_detailPinned || (m_detailPreferred && roomForDetail);
    if (m_detailPane)
        m_detailPane->setVisible(detailVisible);
    if (m_detailToggle) {
        const QSignalBlocker blocker(m_detailToggle);
        m_detailToggle->setChecked(detailVisible);
    }
}

void VmListPage::updateDetailPanel()
{
    if (!m_detailStack || m_updatingDetail)
        return;
    m_updatingDetail = true;
    struct Guard {
        bool *flag;
        ~Guard() { *flag = false; }
    } guard{&m_updatingDetail};

    const QStringList names = selectedNames();
    const bool dark = palette().color(QPalette::Window).lightness() < 128;

    // 总览数据始终要更新，切回来才不是旧数字。
    int running = 0;
    int paused = 0;
    int shutoff = 0;
    int other = 0;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const auto *info = m_model->domainAt(row);
        if (!info)
            continue;
        switch (info->state) {
        case vmstate::PowerState::Running: ++running; break;
        case vmstate::PowerState::Paused:
        case vmstate::PowerState::Pmsuspended: ++paused; break;
        case vmstate::PowerState::Shutoff: ++shutoff; break;
        default: ++other; break;
        }
    }
    m_overviewCount->setText(tr("%1 台虚拟机").arg(m_model->rowCount()));
    QStringList parts;
    parts << tr("运行中 %1").arg(running);
    if (paused > 0)
        parts << tr("暂停/休眠 %1").arg(paused);
    parts << tr("已关机 %1").arg(shutoff);
    if (other > 0)
        parts << tr("异常 %1").arg(other);
    m_overviewBreakdown->setText(parts.join(QStringLiteral(" · ")));

    if (names.size() >= 2) {
        m_multiSummary->setText(tr("已选择 %1 台").arg(names.size()));
        m_detailStack->setCurrentIndex(2);
        m_detailTitle->setText(tr("批量操作"));
        return;
    }

    const libvirtdata::DomainInfo *info = selectedInfo();
    if (!info) {
        m_detailStack->setCurrentIndex(0);
        m_detailTitle->setText(tr("总览"));
        return;
    }

    m_detailStack->setCurrentIndex(1);
    m_detailTitle->setText(tr("详情"));
    // 切换虚拟机时退出备注编辑态，避免把上一台的草稿写到新机。
    if (auto *noteStack = findChild<QStackedWidget *>(QStringLiteral("vmNoteStack")))
        if (noteStack->currentIndex() != 0)
            noteStack->setCurrentIndex(0);
    // 1.3.2：切换虚拟机时退出名称编辑态（beginInlineRename 会在之后重新进入）。
    if (m_nameStack && m_nameStack->currentIndex() != 0)
        m_nameStack->setCurrentIndex(0);
    // 长名字要能完整读，同时不把详情栏撑破。
    m_detailName->setText(info->name);
    // 只有真的放不下才给 tooltip：名称完整可见时再弹一个同名提示，纯属噪音。
    const int nameAvail = qMax(60, m_detailPane->width() - 60);
    m_detailName->setToolTip(
        QFontMetrics(m_detailName->font()).horizontalAdvance(info->name) > nameAvail
            ? info->name
            : QString());
    // 名称容器宽度收紧到文字宽度：否则它会吃满整行，把重命名入口推到行末，
    // 又变回「贴着边缘的杂点」。长名字在这里被夹到可用宽度，仍走换行。
    const int nameTextWidth = QFontMetrics(m_detailName->font()).horizontalAdvance(info->name);
    m_nameStack->setMaximumWidth(qMin(nameAvail, nameTextWidth + 8));
    m_detailState->setText(vmstate::text(info->state));
    const QString badgeStyle = StateBadgeDelegate::badgeStyleSheet(info->state, dark);
    if (m_detailState->styleSheet() != badgeStyle)
        m_detailState->setStyleSheet(badgeStyle);
    m_detailCpu->setText(vmstate::vcpuText(info->vcpu));
    m_detailMemory->setText(vmstate::memoryText(info->memoryMiB));
    m_detailIp->setText(info->ip.isEmpty() ? tr("未获取到地址") : info->ip);
    m_detailAutostart->setText(info->autostart ? tr("是") : tr("否"));
    m_detailNote->setText(info->note.isEmpty() ? tr("—") : info->note);
    // UUID 比详情栏宽，原来 wordWrap 会在连字符处折成两行且断点难看（G6 验收发现）。
    // 改为单行中部省略，完整值放 ToolTip，需要时仍可看到/抄全。
    // 行标签已写「UUID」，值里不再重复前缀；取不到 UUID 时整行（标签 + 值）一起隐藏，
    // 免得留一个空的「UUID」标签挂在那儿像少画了一半。
    const bool hasUuid = !info->uuid.isEmpty();
    if (hasUuid) {
        const int avail = m_detailUuid->width() > 60 ? m_detailUuid->width() : 190;
        m_detailUuid->setText(QFontMetrics(m_detailUuid->font())
                                  .elidedText(info->uuid, Qt::ElideMiddle, avail));
        m_detailUuid->setToolTip(info->uuid);
    } else {
        m_detailUuid->setText(QString());
        m_detailUuid->setToolTip(QString());
    }
    m_detailUuid->setVisible(hasUuid);
    if (m_detailUuidLabel)
        m_detailUuidLabel->setVisible(hasUuid);
    m_detailUuid->setWordWrap(false);
    m_detailUuid->setTextInteractionFlags(Qt::TextSelectableByMouse);
}

void VmListPage::updateEmptyState()
{
    // 空态文案要区分“真没有虚拟机”和“这个文件夹里没有”（G6 真机验收发现）。
    if (m_emptyLabel) {
        const QString folder = m_model->currentFolder();
        if (folder.isEmpty() || folder == QLatin1String(VmListModel::kAllFolders)) {
            m_emptyLabel->setText(tr("暂无虚拟机。若刚启动 libvirtd，请点击「刷新」。"));
        } else if (folder == QLatin1String(VmListModel::kUncategorized)) {
            m_emptyLabel->setText(tr("所有虚拟机都已归类。选「全部虚拟机」可查看全部，或点左侧文件夹查看。"));
        } else {
            m_emptyLabel->setText(tr("「%1」里还没有虚拟机。拖到左侧文件夹即可归类。")
                                      .arg(folder));
        }
    }
    m_stack->setCurrentIndex(m_model->rowCount() == 0 ? 1 : 0);
}

// ---------------- 文件夹与拖拽归类 ----------------

void VmListPage::rebuildFolderList()
{
    const QString prev = m_folderList->currentItem()
        ? m_folderList->currentItem()->data(Qt::UserRole).toString()
        : m_model->currentFolder();

    const QStringList allNames = m_model->domainNames();
    const auto countIn = [this, &allNames](const QString &folder) {
        int n = 0;
        for (const QString &name : allNames)
            if (m_org.assignments.value(name) == folder)
                ++n;
        return n;
    };

    // 重建期间屏蔽 currentRowChanged：过滤状态由模型自己维护，这里只同步显示。
    {
        const QSignalBlocker blocker(m_folderList);
        m_folderList->clear();

        const auto add = [this](const QString &key, const QString &label, const QString &tip) {
            auto *item = new QListWidgetItem(label, m_folderList);
            item->setData(Qt::UserRole, key);
            item->setSizeHint(QSize(0, 30));
            item->setToolTip(tip.isEmpty() ? label : tip);
        };
        add(QString::fromUtf8(VmListModel::kAllFolders),
            tr("全部虚拟机 (%1)").arg(allNames.size()), tr("显示所有虚拟机"));

        // B6：常用虚拟分组置顶区，跨文件夹。空时也显示并给引导，保证可发现。
        int favCount = 0;
        for (const QString &name : allNames)
            if (m_org.favorites.contains(name))
                ++favCount;
        add(QString::fromUtf8(VmListModel::kFavorites),
            tr("★ 常用 (%1)").arg(favCount),
            favCount > 0 ? tr("标记为常用的虚拟机（跨文件夹）")
                         : tr("还没有常用虚拟机：右键列表项选择「加入常用」"));

        int uncategorized = 0;
        for (const QString &name : allNames)
            if (m_org.assignments.value(name).isEmpty())
                ++uncategorized;
        add(QString::fromUtf8(VmListModel::kUncategorized),
            tr("未分类 (%1)").arg(uncategorized), tr("尚未归入任何文件夹的虚拟机"));

        if (!m_org.folders.isEmpty()) {
            // 系统视图与用户文件夹分组，用一个小节标题把两类条目分开。
            auto *section = new QListWidgetItem(tr("我的文件夹"), m_folderList);
            section->setFlags(Qt::NoItemFlags);
            section->setSizeHint(QSize(0, 28));
            section->setTextAlignment(Qt::AlignLeft | Qt::AlignBottom);
            QFont sectionFont = section->font();
            sectionFont.setPointSizeF(sectionFont.pointSizeF() - 1);
            section->setFont(sectionFont);
            QColor sectionColor = palette().color(QPalette::Text);
            sectionColor.setAlpha(uitokens::textAlpha(uitokens::TextEmphasis::Secondary));
            section->setForeground(sectionColor);
        }

        for (const vmorg::Folder &folder : m_org.folders) {
            add(folder.name,
                QStringLiteral("%1 (%2)").arg(folder.name).arg(countIn(folder.name)),
                folder.name);
        }

        // 恢复此前选中的文件夹；找不到（已被删除）则回到“全部”。
        const QString want = prev.isEmpty() ? QString::fromUtf8(VmListModel::kAllFolders) : prev;
        int row = 0;
        for (int i = 0; i < m_folderList->count(); ++i) {
            if (m_folderList->item(i)->data(Qt::UserRole).toString() == want) {
                row = i;
                break;
            }
        }
        m_folderList->setCurrentRow(row);
    }

    // 下拉是同一份导航数据的窄屏形态。
    if (m_folderCombo) {
        const QSignalBlocker comboBlocker(m_folderCombo);
        m_folderCombo->clear();
        for (int i = 0; i < m_folderList->count(); ++i) {
            const QListWidgetItem *item = m_folderList->item(i);
            const QString key = item->data(Qt::UserRole).toString();
            if (key.isEmpty())
                continue; // 分组标题不是可选目标
            m_folderCombo->addItem(item->text(), key);
        }
        const QString currentKey = m_folderList->currentItem()
            ? m_folderList->currentItem()->data(Qt::UserRole).toString()
            : QString();
        int comboIndex = 0;
        for (int i = 0; i < m_folderCombo->count(); ++i) {
            if (m_folderCombo->itemData(i).toString() == currentKey) {
                comboIndex = i;
                break;
            }
        }
        m_folderCombo->setCurrentIndex(m_folderCombo->count() > 0 ? comboIndex : -1);
    }
}

void VmListPage::onFolderSelected()
{
    if (!m_folderList->currentItem())
        return;
    const QString key = m_folderList->currentItem()->data(Qt::UserRole).toString();
    const QString folder = (key == QLatin1String(VmListModel::kAllFolders))
        ? QString() : key;
    m_model->setCurrentFolder(folder);
    updateEmptyState();
    updateActions();
    updateDetailPanel();
}

void VmListPage::saveOrganization()
{
    m_orgStore.save(m_org);
}

void VmListPage::onOrderChanged()
{
    m_org = m_model->organization();
    saveOrganization();
}

void VmListPage::assignNamesToFolder(const QStringList &names, const QString &folder)
{
    if (names.isEmpty())
        return;
    for (const QString &name : names) {
        if (folder.isEmpty() || folder == QLatin1String(VmListModel::kUncategorized))
            m_org.assignments.remove(name);
        else
            m_org.assignments.insert(name, folder);
    }
    m_model->setOrganization(m_org);
    saveOrganization();
    rebuildFolderList();
    // 归类后让这些虚拟机保持选中，便于连续操作（如再移到另一个文件夹）。
    restoreSelection(names);
    m_selectionBeforeReset = names;
    updateEmptyState();
    updateActions();
    updateDetailPanel();
}

void VmListPage::setFavorites(const QStringList &names, bool favorite)
{
    if (names.isEmpty())
        return;
    for (const QString &name : names) {
        if (favorite) {
            if (!m_org.favorites.contains(name))
                m_org.favorites.append(name);
        } else {
            m_org.favorites.removeAll(name);
        }
    }
    m_model->setOrganization(m_org);
    saveOrganization();
    rebuildFolderList();
    // 在"常用"视图下移出常用时，该行会消失；回到"全部"更符合预期。
    if (!favorite && m_model->currentFolder() == QLatin1String(VmListModel::kFavorites)) {
        m_folderList->setCurrentRow(0);
        onFolderSelected();
        return;
    }
    restoreSelection(names);
    m_selectionBeforeReset = names;
    updateEmptyState();
    updateActions();
    updateDetailPanel();
}

void VmListPage::createFolder()
{
    const QString name = QInputDialog::getText(this, tr("新建文件夹"), tr("文件夹名称："));
    if (name.isEmpty())
        return;
    const QString problem = vmorg::validateFolderName(name, m_org.folders);
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("新建文件夹"), problem);
        return;
    }
    m_org.folders.append(vmorg::Folder{name.trimmed(), QString()});
    m_model->setOrganization(m_org);
    saveOrganization();
    rebuildFolderList();
    // 选中新文件夹。
    for (int i = 0; i < m_folderList->count(); ++i) {
        if (m_folderList->item(i)->data(Qt::UserRole).toString() == name.trimmed()) {
            m_folderList->setCurrentRow(i);
            break;
        }
    }
}

void VmListPage::renameFolder()
{
    auto *item = m_folderList->currentItem();
    if (!item)
        return;
    const QString oldName = item->data(Qt::UserRole).toString();
    if (oldName == QLatin1String(VmListModel::kAllFolders)
        || oldName == QLatin1String(VmListModel::kUncategorized))
        return;
    const QString name = QInputDialog::getText(this, tr("重命名文件夹"), tr("新名称："),
                                               QLineEdit::Normal, oldName);
    if (name.isEmpty() || name == oldName)
        return;
    QVector<vmorg::Folder> others;
    for (const vmorg::Folder &f : m_org.folders)
        if (f.name != oldName) others << f;
    const QString problem = vmorg::validateFolderName(name, others);
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("重命名文件夹"), problem);
        return;
    }
    const QString trimmed = name.trimmed();
    for (vmorg::Folder &f : m_org.folders)
        if (f.name == oldName) f.name = trimmed;
    for (auto it = m_org.assignments.begin(); it != m_org.assignments.end(); ++it)
        if (it.value() == oldName) it.value() = trimmed;
    if (m_model->currentFolder() == oldName)
        m_model->setCurrentFolder(trimmed);
    m_model->setOrganization(m_org);
    saveOrganization();
    rebuildFolderList();
}

void VmListPage::deleteFolder()
{
    auto *item = m_folderList->currentItem();
    if (!item)
        return;
    const QString name = item->data(Qt::UserRole).toString();
    if (name == QLatin1String(VmListModel::kAllFolders)
        || name == QLatin1String(VmListModel::kUncategorized))
        return;
    if (QMessageBox::question(this, tr("删除文件夹"),
                              tr("确定删除文件夹「%1」？其中的虚拟机将移到“未分类”。").arg(name))
        != QMessageBox::Yes)
        return;
    QVector<vmorg::Folder> kept;
    for (const vmorg::Folder &f : m_org.folders)
        if (f.name != name) kept << f;
    m_org.folders = kept;
    for (const QString &vm : m_org.assignments.keys())
        if (m_org.assignments.value(vm) == name)
            m_org.assignments.remove(vm);
    m_model->setCurrentFolder(QString());
    m_model->setOrganization(m_org);
    saveOrganization();
    rebuildFolderList();
}

void VmListPage::onFolderContextMenu(const QPoint &pos)
{
    auto *item = m_folderList->itemAt(pos);
    if (!item)
        return;
    const QString key = item->data(Qt::UserRole).toString();
    QMenu menu(this);
    auto *create = menu.addAction(tr("新建文件夹…"));
    connect(create, &QAction::triggered, this, &VmListPage::createFolder);
    const bool isSystem = key == QLatin1String(VmListModel::kAllFolders)
        || key == QLatin1String(VmListModel::kUncategorized)
        || key == QLatin1String(VmListModel::kFavorites);
    if (!isSystem) {
        auto *rename = menu.addAction(tr("重命名…"));
        auto *remove = menu.addAction(tr("删除文件夹"));
        connect(rename, &QAction::triggered, this, &VmListPage::renameFolder);
        connect(remove, &QAction::triggered, this, &VmListPage::deleteFolder);
    }
    menu.exec(m_folderList->viewport()->mapToGlobal(pos));
}

void VmListPage::onViewContextMenu(const QPoint &pos)
{
    const QModelIndex index = m_view->indexAt(pos);
    if (index.isValid() && !m_view->selectionModel()->isRowSelected(index.row(), QModelIndex()))
        m_view->selectRow(index.row());

    const QStringList names = selectedNames();
    QMenu menu(this);

    // B6：常用切换。全部已常用 → 显示"移出常用"，否则"加入常用"。
    if (!names.isEmpty()) {
        bool allFav = true;
        for (const QString &name : names)
            if (!m_org.favorites.contains(name))
                allFav = false;
        auto *fav = menu.addAction(allFav ? tr("移出常用") : tr("加入常用"));
        connect(fav, &QAction::triggered, this, [this, names, allFav] {
            setFavorites(names, !allFav);
        });
        menu.addSeparator();
    }

    auto *move = menu.addMenu(tr("移动到文件夹"));
    move->setEnabled(!names.isEmpty());

    auto *uncategorized = move->addAction(tr("未分类"));
    uncategorized->setCheckable(true);
    uncategorized->setChecked(false);
    connect(uncategorized, &QAction::triggered, this, [this, names] {
        assignNamesToFolder(names, QString());
    });

    if (!m_org.folders.isEmpty())
        move->addSeparator();
    for (const vmorg::Folder &folder : m_org.folders) {
        auto *action = move->addAction(folder.name);
        action->setCheckable(true);
        action->setChecked(names.size() == 1
                           && m_org.assignments.value(names.first()) == folder.name);
        connect(action, &QAction::triggered, this, [this, names, folder] {
            assignNamesToFolder(names, folder.name);
        });
    }
    move->addSeparator();
    auto *create = move->addAction(tr("新建文件夹…"));
    connect(create, &QAction::triggered, this, &VmListPage::createFolder);

    menu.addSeparator();
    auto *open = menu.addAction(tr("打开显示"));
    open->setEnabled(names.size() == 1);
    connect(open, &QAction::triggered, this, &VmListPage::openDisplayForSelection);

    menu.exec(m_view->viewport()->mapToGlobal(pos));
}

void VmListPage::onRowPrimaryAction(const QModelIndex &index)
{
    if (!index.isValid())
        return;
    // 行内按钮点击不改变选择语义：先把目标行设为唯一选中，再走现有业务槽。
    m_view->selectionModel()->select(index, QItemSelectionModel::ClearAndSelect
                                     | QItemSelectionModel::Rows);
    const auto *info = m_model->domainAt(index.row());
    if (!info)
        return;
    const bool canStart = (info->state == vmstate::PowerState::Shutoff
                           || info->state == vmstate::PowerState::Unknown);
    if (canStart) {
        if (m_startAction->isEnabled())
            m_startAction->trigger();
    } else {
        // 运行/暂停/休眠等：打开显示（openDisplay 内部会校验 canOpenDisplay）。
        openDisplay(info->name);
    }
}

void VmListPage::onRowMoreRequested(const QModelIndex &index, const QPoint &globalPos)
{
    if (!index.isValid())
        return;
    m_view->selectionModel()->select(index, QItemSelectionModel::ClearAndSelect
                                     | QItemSelectionModel::Rows);

    QMenu menu(this);
    const auto add = [this](QMenu *m, QAction *a) { if (a) m->addAction(a); };

    // 1 显示：高频安全项。
    add(&menu, m_viewAction);
    add(&menu, m_configureAction);
    menu.addSeparator();

    // 2 电源·常规。
    add(&menu, m_startAction);
    add(&menu, m_shutdownAction);
    add(&menu, m_rebootAction);
    add(&menu, m_pauseAction);
    add(&menu, m_resumeAction);
    menu.addSeparator();

    // 3 电源·强制：危险色文字 + 组标题，二次确认由原有 action 内部保留。
    // 用独立的临时 action 上色（富文本），trigger 转发给共享 action，避免
    // 改动共享 action 文案影响顶部工具栏。
    const auto helper = DGuiApplicationHelper::instance();
    const bool dark = helper && helper->themeType() == DGuiApplicationHelper::DarkType;
    const QString dangerHex = uitokens::roleColor(
        dark ? uitokens::Theme::Dark : uitokens::Theme::Light,
        uitokens::Role::Danger);
    const auto dangerText = [&dangerHex](const QString &text) {
        return QStringLiteral("<span style=\"color:%1;\">%2</span>").arg(dangerHex, text);
    };
    // 闪电图标：随危险色绘制，避免依赖字体是否含 ⚡ glyph（部分字体缺失会显示豆腐块）。
    const auto makeBoltIcon = [&dangerHex]() {
        const int s = 20;
        QPixmap pm(s, s);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(dangerHex));
        // 闪电多边形（左上 → 中折 → 右下），缩放到图标内。
        static const int bolt[] = {11,1, 4,11, 9,11, 7,19, 16,8, 11,8, 12,1};
        QPolygon poly;
        for (int i = 0; i < 14; i += 2)
            poly << QPoint(bolt[i], bolt[i + 1]);
        p.drawPolygon(poly);
        p.end();
        return QIcon(pm);
    };
    const QIcon boltIcon = makeBoltIcon();
    auto *forceTitle = menu.addAction(boltIcon, dangerText(tr("电源·强制（危险）")));
    forceTitle->setEnabled(false);
    QFont f = forceTitle->font();
    f.setBold(true);
    forceTitle->setFont(f);
    const auto addForce = [&](QAction *source, const QString &label) {
        if (!source)
            return;
        auto *proxy = menu.addAction(boltIcon, dangerText(label));
        proxy->setEnabled(source->isEnabled());
        connect(proxy, &QAction::triggered, this, [source] { source->trigger(); });
    };
    addForce(m_forceRebootAction, tr("强制重启"));
    addForce(m_forceOffAction, tr("强制关机"));
    menu.addSeparator();

    // 4 维护。
    add(&menu, m_saveAction);
    add(&menu, m_restoreAction);
    add(&menu, m_discardAction);
    add(&menu, m_renameAction);
    add(&menu, m_noteAction);
    add(&menu, m_mediaAction);
    add(&menu, m_sendKeyAction);
    add(&menu, m_logAction);

    menu.exec(globalPos);
}

bool VmListPage::eventFilter(QObject *watched, QEvent *event)
{
    // 重命名入口：平时完全隐去，鼠标进到「名字这一行」才淡入。
    // 用透明度而不是 hide()：按钮仍留在布局里（不会让名字左右跳动），
    // 也仍可 Tab 聚焦——键盘用户聚焦时同样显形。
    const bool onNameRow = (m_nameRow && (watched == m_nameRow || watched == m_renameButton));
    if (onNameRow && m_renameFade) {
        switch (event->type()) {
        case QEvent::Enter:
        case QEvent::FocusIn:
            m_renameFade->setOpacity(1.0);
            return false;
        case QEvent::Leave:
            // 焦点还在按钮上时不隐去，否则键盘用户看不见自己聚焦了什么。
            if (m_renameButton && m_renameButton->hasFocus())
                return false;
            m_renameFade->setOpacity(0.0);
            return false;
        case QEvent::FocusOut:
            if (m_nameRow && m_nameRow->underMouse())
                return false;
            m_renameFade->setOpacity(0.0);
            return false;
        default:
            break;
        }
    }

    const bool onFolderArea = watched == m_folderList
        || (m_folderList && watched == m_folderList->viewport());
    if (!onFolderArea)
        return QWidget::eventFilter(watched, event);

    const QString mime = QString::fromUtf8(VmListModel::kVmNameMime);
    switch (event->type()) {
    case QEvent::DragEnter: {
        auto *drag = static_cast<QDragEnterEvent *>(event);
        if (drag->mimeData()->hasFormat(mime)) {
            drag->acceptProposedAction();
            return true;
        }
        break;
    }
    case QEvent::DragMove: {
        auto *drag = static_cast<QDragMoveEvent *>(event);
        if (!drag->mimeData()->hasFormat(mime))
            break;
        // 只有落在文件夹项上才算有效落点：空白处和“全部虚拟机”都不接收，
        // 避免“拖到空白”或“拖到全部”把虚拟机误清成未分类。
        const QListWidgetItem *item = m_folderList->itemAt(drag->position().toPoint());
        const QString dropKey = item ? item->data(Qt::UserRole).toString() : QString();
        const bool droppable = !dropKey.isEmpty()
            && dropKey != QLatin1String(VmListModel::kAllFolders)
            && dropKey != QLatin1String(VmListModel::kFavorites);  // B6：拖到"常用"不归类
        if (droppable)
            drag->acceptProposedAction();
        else
            drag->ignore();
        return true;
    }
    case QEvent::Drop: {
        auto *drop = static_cast<QDropEvent *>(event);
        if (!drop->mimeData()->hasFormat(mime))
            break;
        auto *item = m_folderList->itemAt(drop->position().toPoint());
        const QString key = item ? item->data(Qt::UserRole).toString() : QString();
        if (key.isEmpty() || key == QLatin1String(VmListModel::kAllFolders)
            || key == QLatin1String(VmListModel::kFavorites)) {
            drop->ignore();
            return true;
        }
        // “未分类”是有意义的落点：清掉归属。
        const QString folder = key == QLatin1String(VmListModel::kUncategorized)
            ? QString() : key;
        QStringList names = QString::fromUtf8(drop->mimeData()->data(mime))
                                .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        names.removeDuplicates();
        drop->acceptProposedAction();
        if (!names.isEmpty()) {
            // 拖拽循环尚未结束，改模型要等这一轮事件处理完，避免视图持有失效索引。
            QTimer::singleShot(0, this, [this, names, folder] {
                assignNamesToFolder(names, folder);
            });
        }
        return true;
    }
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}
