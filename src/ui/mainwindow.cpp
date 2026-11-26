#include "mainwindow.h"

#include "settingsdialog.h"

#include <DApplication>
#include <DLabel>
#include <DTabBar>
#include <DTitlebar>

#include <QAction>
#include <QDesktopServices>
#include <QIcon>
#include <QMenu>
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

    // M0 用主题图标占位，M4 换 DCI 亮暗双态应用图标。
    titlebar()->setIcon(QIcon::fromTheme(QStringLiteral("computer")));
    // 居中的 DTabBar 会与标题栏默认居中标题重叠，故名称改放左侧、清空居中标题。
    titlebar()->setTitle(QString());
    titlebar()->addWidget(new DLabel(tr("KVM Assistant"), this), Qt::AlignLeft);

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
    // DTitlebar 会自动追加「主题/关于/退出」，这里只补设置与帮助，避免重复项。
    auto *menu = new QMenu(this);
    auto *settingsAction = menu->addAction(tr("设置…"));
    menu->addSeparator();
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

    settingsAction->setEnabled(m_config != nullptr);
    settingsButton->setVisible(m_config != nullptr);

    connect(settingsAction, &QAction::triggered, this, &MainWindow::openSettings);
    connect(settingsButton, &QToolButton::clicked, this, &MainWindow::openSettings);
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
