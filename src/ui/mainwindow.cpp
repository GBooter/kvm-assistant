#include "mainwindow.h"

#include "settingsdialog.h"
#include "viewertabbar.h"

#include "base/appconfig.h"
#include "base/viewersession.h"

#include <DApplication>
#include <DLabel>
#include <DTabBar>
#include <DTitlebar>

#include <QAction>
#include <QDesktopServices>
#include <QIcon>
#include <QMenu>
#include <QMessageBox>
#include <QShortcut>
#include <QStackedWidget>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

DWIDGET_USE_NAMESPACE

static QWidget *createPlaceholderPage(const QString &message)
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    auto *label = new DLabel(message);
    label->setAlignment(Qt::AlignCenter);
    label->setWordWrap(true);
    layout->addWidget(label);
    return page;
}

MainWindow::MainWindow(QWidget *envPage, QWidget *vmPage, QWidget *storagePage,
                       AppConfig *config, QWidget *parent)
    : DMainWindow(parent)
    , m_config(config)
{
    // 初始尺寸由 DMainWindow 按屏幕给出（show 前的 resize 会被覆盖），这里只约束下限。
    setMinimumSize(960, 640);

    // 应用图标取 hicolor/DCI 同名图标（亮暗双态），缺失时回退主题 computer。
    QIcon appIcon = QIcon::fromTheme(QStringLiteral(APP_ID));
    if (appIcon.isNull())
        appIcon = QIcon::fromTheme(QStringLiteral("computer"));
    // 标题栏自带 setIcon 已是唯一品牌标识；不再额外自绘 QLabel 图标（左上双图标问题）。
    titlebar()->setIcon(appIcon);
    // 居中的 DTabBar 会与标题栏默认居中标题重叠，故清空居中标题、名称交给标题栏图标自带文案。
    titlebar()->setTitle(QString());

    auto *tabs = new DTabBar(this);
    tabs->setVisibleAddButton(false);
    tabs->addTab(tr("Environment"));
    tabs->addTab(tr("Virtual Machines"));
    tabs->addTab(tr("ISO and Storage"));

    // 三页是随机访问的标签页，用 QStackedWidget；DStackWidget 的 setCurrentIndex
    // 是 protected 且 pop 默认删除 widget，只适合 M2 向导的推进/回退导航。
    auto *pages = new QStackedWidget(this);
    pages->addWidget(envPage ? envPage : createPlaceholderPage(
        tr("Environment checks will be available in a later release.")));
    pages->addWidget(vmPage ? vmPage : createPlaceholderPage(
        tr("Virtual machine management will be available in a later release.")));
    pages->addWidget(storagePage ? storagePage : createPlaceholderPage(
        tr("ISO and storage management will be available in a later release.")));
    setCentralWidget(pages);

    titlebar()->setCustomWidget(tabs, true);
    connect(tabs, &DTabBar::currentChanged, pages, &QStackedWidget::setCurrentIndex);

    // ---- 右侧：设置 + 菜单 ----
    // DTitlebar 会自动追加「主题/关于/退出」。设置只保留标题栏齿轮这一个入口，
    // 菜单里不再重复（否则出现两个「设置」）；菜单只补帮助。
    auto *menu = new QMenu(this);
    auto *helpAction = menu->addAction(tr("帮助"));
    titlebar()->setMenu(menu);

    auto *settingsButton = new QToolButton(this);
    QIcon settingsIcon = QIcon::fromTheme(QStringLiteral("setting"));
    if (settingsIcon.isNull())
        settingsIcon = QIcon::fromTheme(QStringLiteral("preferences-system"));
    settingsButton->setIcon(settingsIcon);
    settingsButton->setText(tr("设置"));
    settingsButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    settingsButton->setAutoRaise(true);
    settingsButton->setToolTip(tr("设置"));
    titlebar()->addWidget(settingsButton, Qt::AlignRight);

    auto *settingsShortcut = new QShortcut(QKeySequence::Preferences, this);
    connect(settingsShortcut, &QShortcut::activated, this, &MainWindow::openSettings);

    settingsButton->setVisible(m_config != nullptr);

    // 点击后清掉焦点：DTK 风格会把焦点框画成常驻绿框，关掉对话框后仍留在标题栏上（G6 验收发现）。
    // 键盘可达性不受影响——Tab 聚焦时仍显示焦点框。
    connect(settingsButton, &QToolButton::clicked, this, [this, settingsButton] {
        openSettings();
        settingsButton->clearFocus();
    });
    connect(helpAction, &QAction::triggered, this, [] {
        auto *dapp = qobject_cast<DApplication *>(qApp);
        const QString home = dapp ? dapp->applicationHomePage() : QString();
        if (!home.isEmpty())
            QDesktopServices::openUrl(QUrl(home));
    });
}

void MainWindow::openSettings()
{
    if (!m_config)
        return;
    SettingsDialog dialog(m_config, this);
    dialog.exec();
}

void MainWindow::setViewerIntegration(AppConfig *config, viewer::ViewerSessionManager *manager)
{
    if (config)
        m_config = config;
    m_viewerSessions = manager;
    if (!manager)
        return;

    m_viewerTabs = new ViewerTabBar(this);
    m_viewerTabs->setObjectName(QStringLiteral("viewerTabBar"));
    m_viewerTabs->hide();

    // 把已有 centralWidget（三页 QStackedWidget）搬到标签栏下方。
    // takeCentralWidget 避免 setCentralWidget 自动 delete 旧 central widget。
    auto *wrapper = new QWidget(this);
    auto *layout = new QVBoxLayout(wrapper);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_viewerTabs);
    layout->addWidget(takeCentralWidget());
    setCentralWidget(wrapper);

    connect(manager, &viewer::ViewerSessionManager::sessionsChanged,
            this, [this] {
                if (m_viewerTabs && m_viewerSessions)
                    m_viewerTabs->setSessions(m_viewerSessions->sessions());
                refreshViewerTabs();
            });
    connect(manager, &viewer::ViewerSessionManager::activationFailed,
            this, [this](const QString &name, const QString &message) {
                QMessageBox::warning(this, tr("切换显示"),
                                     tr("无法切换到「%1」：%2").arg(name, message));
            });
    connect(m_viewerTabs, &ViewerTabBar::activateRequested,
            this, [this](const QString &name) {
                QString error;
                if (m_viewerSessions && !m_viewerSessions->activate(name, &error)) {
                    QMessageBox::warning(this, tr("切换显示"), error);
                }
            });
    connect(m_viewerTabs, &ViewerTabBar::closeRequested,
            this, [this](const QString &name) {
                if (m_viewerSessions)
                    m_viewerSessions->close(name);
            });

    if (m_config) {
        connect(m_config, &AppConfig::changed, this, [this](const QString &key) {
            if (key == QStringLiteral("tabbedViewerMode"))
                refreshViewerTabs();
        });
    }
    refreshViewerTabs();
}

void MainWindow::refreshViewerTabs()
{
    if (!m_viewerTabs)
        return;
    const bool enabled = m_config && m_config->tabbedViewerMode();
    const bool hasSessions = m_viewerSessions && m_viewerSessions->count() > 0;
    m_viewerTabs->setVisible(enabled && hasSessions);
}
