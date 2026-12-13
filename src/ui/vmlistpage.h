#ifndef VMLISTPAGE_H
#define VMLISTPAGE_H

// M2-B4/C1~C5：虚拟机列表页。展示只读数据；写操作全部转交 LibvirtService。

#include "base/libvirttypes.h"
#include "base/vmorganization.h"

#include <QList>
#include <QModelIndex>
#include <QPoint>
#include <QWidget>

class AppConfig;
class LibvirtService;
class HelperClient;
class VmListModel;
class VmDetailPage;    // 1.3.3 配置页内嵌
class QAction;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QProgressDialog;
class QGraphicsOpacityEffect;
class QPushButton;
class QSplitter;
class AppConfig;
namespace viewer { class ViewerSessionManager; }
class QStackedWidget;
class QTableView;
class QToolButton;
class QResizeEvent;

class VmListPage : public QWidget
{
    Q_OBJECT

public:
    explicit VmListPage(VmListModel *model, LibvirtService *service,
                        HelperClient *helper = nullptr, QWidget *parent = nullptr);

    // 为空时保持默认行为（强制断电仍二次确认）。
    void setAppConfig(AppConfig *config) { m_appConfig = config; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;

public:
    // 注入后才启用单窗口标签页模式；不注入时保持独立窗口行为。
    void setViewerIntegration(AppConfig *config, viewer::ViewerSessionManager *manager);

public slots:
    void setConnectionState(bool connected, const QString &message);
    void showOperationResult(bool ok, const QString &message);
    // M3a-⑪：导入恢复需要目标存储池列表与进度。
    void setPools(const QVector<libvirtdata::PoolDetail> &pools);
    void showImportProgress(int percent, const QString &message);

signals:
    void refreshRequested();
    void createRequested();
    void configureRequested(const QString &name);

private slots:
    void updateActions();
    // B3 行内操作：委托命中区发来的信号，接现有业务槽。
    void onRowPrimaryAction(const QModelIndex &index);
    void onRowConfigRequested(const QModelIndex &index);
    void onRowMoreRequested(const QModelIndex &index, const QPoint &globalPos);
    void importBackup();
    void onFolderSelected();
    void onOrderChanged();
    void createFolder();
    void renameFolder();
    void deleteFolder();
    void onFolderContextMenu(const QPoint &pos);
    void onViewContextMenu(const QPoint &pos);
    void openDisplayForSelection();

private:
    void rebuildFolderList();
    void assignNamesToFolder(const QStringList &names, const QString &folder);
    // B6：常用切换（跨文件夹收藏），持久化并刷新"常用"分组。
    void setFavorites(const QStringList &names, bool favorite);
    // 详情栏：未选中显示总览、单选显示详情、多选显示批量摘要。
    void applyResponsiveLayout();

    // 主题相关样式统一在这里现算现上（不在构造时把 palette() 的颜色固化成字符串）。
    // 构造末尾、以及每次 PaletteChange 各调一次——QSS 里的 palette() 只在 polish 时求值，
    // 亮暗切换后不会自己重算，这正是暗色下文件夹栏留白底的根因。
    void applyThemeChrome();
    // 状态标签上色：按「语义种类 + 当前主题」现算（0 中性 / 1 成功 / 2 危险）。
    void applyStatusStyle();

    // 1.3.2：统一入口——确保详情栏可见并进入名称内联编辑。

    // 1.3.3：配置页内嵌——按需新建 VmDetailPage 放入详情栈，切换时提示后放弃未保存修改。
    // 配置窗口（独立 DDialog，同一台只保留一个；见 VmConfigDialog::reuseOrCreate）
    void showConfigWindow(const QString &name);
    void saveOrganization();
    QStringList selectedNames() const;
    QString singleSelectedName();
    const libvirtdata::DomainInfo *selectedInfo() const;
    void openDisplay(const QString &name);
    void openPendingViewers();
    void updateEmptyState();
    void restoreSelection(const QStringList &names);

    VmListModel *m_model = nullptr;
    LibvirtService *m_service = nullptr;
    HelperClient *m_helper = nullptr;
    AppConfig *m_appConfig = nullptr;
    QString m_pendingLogName;
    QLabel *m_status = nullptr;
    int m_statusKind = 0;   // 0 中性 / 1 成功 / 2 危险（决定状态标签的配色）
    QStackedWidget *m_stack = nullptr;
    QLabel *m_emptyLabel = nullptr;
    QTableView *m_view = nullptr;
    QWidget *m_folderPane = nullptr;
    QListWidget *m_folderList = nullptr;
    QComboBox *m_folderCombo = nullptr;
    QWidget *m_detailPane = nullptr;
    QStackedWidget *m_detailStack = nullptr;
    QToolButton *m_detailToggle = nullptr;
    QLabel *m_detailTitle = nullptr;
    QLabel *m_detailName = nullptr;
    QLineEdit *m_nameEdit = nullptr;       // 1.3.2 重命名内联
    QStackedWidget *m_nameStack = nullptr;
    VmDetailPage *m_configPage = nullptr;  // 1.3.3 内嵌配置页（按需新建）
    QWidget *m_configHost = nullptr;       // 详情栈第 5 页的容器
    QSplitter *m_splitter = nullptr;       // 配置页进入/退出时调整详情栏占比
    QList<int> m_splitSizesBeforeConfig;   // 进入配置前的分栏比例（退出恢复）
    QLabel *m_detailState = nullptr;
    QLabel *m_detailCpu = nullptr;
    QLabel *m_detailMemory = nullptr;
    QLabel *m_detailIp = nullptr;
    QLabel *m_detailAutostart = nullptr;   // B4a 信息增强：开机自启
    QLabel *m_detailNote = nullptr;
    QLabel *m_detailUuid = nullptr;
    QLabel *m_detailUuidLabel = nullptr;   // UUID 行的字段标签，无 UUID 时与值一起隐藏
    // B4a pin：固定后详情栏不被响应式收起、切换虚拟机保持可见。
    QToolButton *m_detailPin = nullptr;
    bool m_detailPinned = false;
    // B4b：备注内联编辑 + 日志详情内子页（替代顶层弹窗）。
    QLineEdit *m_noteEdit = nullptr;
    QPlainTextEdit *m_logView = nullptr;
    QString m_logName;
    QLabel *m_overviewCount = nullptr;
    QLabel *m_overviewBreakdown = nullptr;
    QLabel *m_overviewHint = nullptr;
    QLabel *m_multiSummary = nullptr;
    QLabel *m_multiHint = nullptr;
    QToolButton *m_renameButton = nullptr;
    QWidget *m_nameRow = nullptr;                    // 名字 + 重命名入口所在行（悬停显隐用）
    QGraphicsOpacityEffect *m_renameFade = nullptr;  // 重命名入口的淡入淡出
    QPushButton *m_openButton = nullptr;             // 详情栏主按钮（品牌实心）
    QList<QLabel *> m_formLabels;   // QFormLayout 的字段标签，主题切换时统一重上色
    AppConfig *m_viewerConfig = nullptr;
    viewer::ViewerSessionManager *m_viewerSessions = nullptr;
    bool m_detailPreferred = true;
    // 记录上一档位，只有跨过阈值才重新排布，避免用户手动打开后被下一次微调尺寸关掉。
    bool m_folderFolded = false;
    // setStyleSheet 会触发 StyleChange，changeEvent → updateDetailPanel 必须防重入。
    bool m_updatingDetail = false;
    bool m_roomy = false;
    vmorg::Store m_orgStore;
    vmorg::Data m_org;

    QAction *m_startAction = nullptr;
    QAction *m_createAction = nullptr;
    QAction *m_importAction = nullptr;
    QAction *m_shutdownAction = nullptr;
    QAction *m_deleteAction = nullptr;
    QAction *m_forceOffAction = nullptr;
    QAction *m_forceRebootAction = nullptr;
    QAction *m_pauseAction = nullptr;
    QAction *m_resumeAction = nullptr;
    QAction *m_rebootAction = nullptr;
    QAction *m_saveAction = nullptr;
    QAction *m_restoreAction = nullptr;
    QAction *m_discardAction = nullptr;
    QAction *m_renameAction = nullptr;
    QAction *m_noteAction = nullptr;
    QAction *m_mediaAction = nullptr;
    QAction *m_sendKeyAction = nullptr;
    QAction *m_configureAction = nullptr;
    QAction *m_logAction = nullptr;
    QAction *m_viewAction = nullptr;
    QToolButton *m_moreButton = nullptr;
    QProgressDialog *m_importProgress = nullptr;

    QVector<libvirtdata::PoolDetail> m_pools;
    QStringList m_selectionBeforeReset;
    // 启动成功后再打开显示，避免启动失败时 virt-viewer 一直等待。
    QStringList m_pendingAutoOpen;

    bool m_connected = false;
};

#endif // VMLISTPAGE_H
