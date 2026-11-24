#include "mainwindow.h"

#include <DLabel>
#include <DTabBar>
#include <DTitlebar>

#include <QIcon>
#include <QStackedWidget>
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

MainWindow::MainWindow(QWidget *envPage, QWidget *vmPage, QWidget *storagePage, QWidget *parent)
    : DMainWindow(parent)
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
}
