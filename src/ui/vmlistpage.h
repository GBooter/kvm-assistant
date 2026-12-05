#ifndef VMLISTPAGE_H
#define VMLISTPAGE_H

// M2-B4/C1~C5：虚拟机列表页。展示只读数据；写操作全部转交 LibvirtService。

#include "base/libvirttypes.h"

#include <QWidget>

class AppConfig;
class LibvirtService;
class HelperClient;
class VmListModel;
class QAction;
class QLabel;
class QProgressDialog;
class QStackedWidget;
class QTableView;
class QToolButton;

class VmListPage : public QWidget
{
    Q_OBJECT

public:
    explicit VmListPage(VmListModel *model, LibvirtService *service,
                        HelperClient *helper = nullptr, QWidget *parent = nullptr);

    // 为空时保持默认行为（强制断电仍二次确认）。
    void setAppConfig(AppConfig *config) { m_appConfig = config; }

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
    void importBackup();

private:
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
    QStackedWidget *m_stack = nullptr;
    QTableView *m_view = nullptr;

    QAction *m_startAction = nullptr;
    QAction *m_createAction = nullptr;
    QAction *m_importAction = nullptr;
    QAction *m_shutdownAction = nullptr;
    QAction *m_deleteAction = nullptr;
    QAction *m_forceOffAction = nullptr;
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
