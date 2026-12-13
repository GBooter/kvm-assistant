#ifndef VMDETAILPAGE_H
#define VMDETAILPAGE_H

// M3a-D1/D2：虚拟机详情页，六标签（计算·磁盘与存储·快照·网络·引导·显示）。
// 统一事务模型：修改 → 预览 → 应用；本批快照为即时操作，其余标签只读预览。

#include "base/capabilitytable.h"
#include "base/libvirttypes.h"
#include "base/snapshotlogic.h"
#include "ui/configtransaction.h"

#include <QJsonArray>
#include <QStringList>
#include <QVector>
#include <QWidget>

class LibvirtService;
class AppConfig;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QNetworkAccessManager;
class QNetworkReply;
class QProgressDialog;
class QSaveFile;
class QProgressDialog;
class QPushButton;
class QResizeEvent;
class QShowEvent;
class QSpinBox;
class QSplitter;
class QStackedWidget;
class QStandardItemModel;
class QTableWidget;
class QTreeView;

class VmDetailPage : public QWidget
{
    Q_OBJECT

public:
    explicit VmDetailPage(const QString &domainName, LibvirtService *service,
                          QWidget *parent = nullptr);

    QString domainName() const;

    // 1.3.3：内嵌宿主在切换/收起前查询与放弃未保存修改。
    bool hasUnsavedChanges() const { return m_transaction.isDirty(); }
    void discardChanges() { revertPending(); }

    // 仅用于读取默认存储池（M3a-⑨ 拖拽导入）。
    void setAppConfig(AppConfig *config) { m_appConfig = config; }

    // 1.3.5：「更换 ISO」快捷入口复用内嵌配置页，直接落到「磁盘与存储」分节。
    void showDiskSection();

public slots:
    void setDetail(const QString &name, const libvirtdata::DomainDetail &detail);
    void setSnapshots(const QString &name,
                      const QVector<libvirtdata::SnapshotInfo> &snapshots);
    void showResult(bool ok, const QString &message);
    void showReadError(const QString &target, const QString &message);
    void setPools(const QVector<libvirtdata::PoolDetail> &pools);
    void showCopyProgress(int percent, const QString &message);
    // M3a-⑨：私有权限 ISO 导入完成后自动挂载到光驱。
    void handleIsoImported(bool ok, const QString &sourcePath, const QString &volumePath);

signals:
    void refreshRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;

private slots:
    void createSnapshot();
    void revertSelectedSnapshot();
    void deleteSelectedSnapshot();
    void updateSnapshotActions();
    void resizeSelectedDisk();
    void updateDiskActions();
    void cloneDomain();
    void migrateDisks();
    void applyPending();
    void revertPending();
    void applyBootOrder();
    void toggleAutostart(bool enabled);
    void addNic();
    void removeNic();
    void updateNicActions();
    void applyVideo();
    void chooseSharedFolder();
    void clearSharedFolder();
    void chooseSmbFolder();
    void createSmbShare();
    void removeSmbShare();
    void refreshShareUi();
    void downloadWindowsTools();
    void startToolsDownload();
    void copyLinuxToolsCommand();
    void startNextToolsDownload();
    void finishToolsDownload();
    void buildAndMountToolsIso();
    void cancelToolsDownload();
    void refreshToolsUi();
    void checkToolsUpdate();
    void startNextToolsUpdateCheck();
    void addDisk();
    void removeDisk();
    void ejectMedia();
    void insertMedia();
    // 1.3.5：页内 ISO 选择（替代系统文件对话框主路径）。
    void refreshIsoCandidates();
    void insertSelectedIso();
    void browseIso();
    void exportDisks();
    void openDisplay();
    void probeSnapshot();
    void connectNat();
    void connectHostOnly();

private:
    QWidget *buildComputeTab();
    QWidget *buildDiskTab();
    QWidget *buildSnapshotTab();
    QWidget *buildNetworkTab();
    QWidget *buildBootTab();
    QWidget *buildDisplayTab();

    void rebuildSnapshotTree();
    void updateGating();
    void beginCopy(const QString &label);
    void updateTransactionUi();
    void refreshComputeInputs();
    QString selectedSnapshotName() const;
    const libvirtdata::SnapshotInfo *snapshotInfo(const QString &name) const;
    int directChildCount(const QString &name) const;
    const libvirtdata::DiskInfo *selectedDisk() const;
    const libvirtdata::NicInfo *selectedNic() const;
    void mountDroppedIso(const QString &path);
    QString dropImportPool() const;

    QString m_domainName;
    LibvirtService *m_service = nullptr;
    AppConfig *m_appConfig = nullptr;
    libvirtdata::DomainDetail m_detail;
    QVector<libvirtdata::SnapshotInfo> m_snapshots;
    QVector<libvirtdata::PoolDetail> m_pools;
    QVector<snapshotlogic::Node> m_tree;
    capability::SnapshotCapability m_capability;
    bool m_detailLoaded = false;

    QLabel *m_stateLabel = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_gateBanner = nullptr;
    QLabel *m_snapshotHint = nullptr;
    QPushButton *m_cloneButton = nullptr;
    QProgressDialog *m_progress = nullptr;

    // 计算
    QLabel *m_firmwareValue = nullptr;
    QLabel *m_noteValue = nullptr;
    QSpinBox *m_vcpuSpin = nullptr;
    QSpinBox *m_memorySpin = nullptr;
    QLabel *m_computeHint = nullptr;

    // 网络
    QTableWidget *m_nicTable = nullptr;
    QPushButton *m_addNicButton = nullptr;
    QPushButton *m_removeNicButton = nullptr;
    QLabel *m_natStatus = nullptr;
    QLabel *m_hostOnlyStatus = nullptr;
    QLabel *m_ipLabel = nullptr;
    QPushButton *m_natButton = nullptr;
    QPushButton *m_hostOnlyButton = nullptr;
    QPushButton *m_bridgeButton = nullptr;

    // 磁盘
    QWidget *m_diskPage = nullptr;
    QTableWidget *m_diskTable = nullptr;
    QPushButton *m_resizeDiskButton = nullptr;
    QPushButton *m_migrateButton = nullptr;
    QPushButton *m_addDiskButton = nullptr;
    QPushButton *m_removeDiskButton = nullptr;
    QPushButton *m_ejectButton = nullptr;
    QPushButton *m_insertButton = nullptr;
    QPushButton *m_exportButton = nullptr;
    QLabel *m_discardHint = nullptr;
    // 1.3.5：磁盘页内联 ISO 选择面板（默认隐藏，点「插入 ISO…」展开）。
    QWidget *m_isoPanel = nullptr;
    QListWidget *m_isoList = nullptr;
    QLineEdit *m_isoSearch = nullptr;

    // 显示
    QComboBox *m_videoCombo = nullptr;
    QLabel *m_spiceInfo = nullptr;
    QPushButton *m_applyVideoButton = nullptr;
    QPushButton *m_openDisplayButton = nullptr;

    // 文件互通
    QLineEdit *m_sharedFolderEdit = nullptr;
    QLineEdit *m_smbFolderEdit = nullptr;
    QCheckBox *m_smbReadOnly = nullptr;
    QPushButton *m_smbCreateButton = nullptr;
    QPushButton *m_smbRemoveButton = nullptr;
    QLabel *m_smbUrlLabel = nullptr;
    QPushButton *m_windowsToolsButton = nullptr;
    QPushButton *m_linuxToolsButton = nullptr;
    QPushButton *m_checkToolsButton = nullptr;
    QLabel *m_toolsStatusLabel = nullptr;

    // 客机工具下载状态
    QNetworkAccessManager *m_toolsNetwork = nullptr;
    QNetworkReply *m_toolsReply = nullptr;
    QSaveFile *m_toolsSave = nullptr;
    QProgressDialog *m_toolsProgress = nullptr;
    QStringList m_toolsUrls;
    QStringList m_toolsNames;
    QJsonArray m_toolsFileMeta;
    QString m_toolsDir;
    int m_toolsIndex = 0;
    bool m_toolsCancelled = false;

    // 工具更新检查状态
    QNetworkReply *m_checkReply = nullptr;
    int m_checkIndex = 0;
    int m_checkChanged = 0;
    int m_checkFailed = 0;

    // 快照探测（L1）
    QPushButton *m_probeButton = nullptr;
    bool m_probeAllowed = false;
    bool m_probeDenied = false;
    bool m_probePending = false;
    QString m_probeReason;

    // 快照
    QStandardItemModel *m_snapshotModel = nullptr;
    QTreeView *m_snapshotView = nullptr;
    QPushButton *m_createSnapshot = nullptr;
    QPushButton *m_revertSnapshot = nullptr;
    QPushButton *m_deleteSnapshot = nullptr;

    // 引导
    QListWidget *m_bootList = nullptr;
    QCheckBox *m_autostartCheck = nullptr;
    QPushButton *m_applyBootButton = nullptr;

    // P2：左侧分类导航（替代原横向 QTabBar），右侧仍是 QStackedWidget。
    QListWidget *m_sectionList = nullptr;
    void refreshSectionTheme();
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void alignSplitterSlots();
    // 可折叠的说明段落：默认收起，需要时点开。
    QWidget *makeNoteBlock(const QString &text, QWidget *parent);
    QStackedWidget *m_sectionPages = nullptr;
    QSplitter *m_bodySplitter = nullptr;   // 左导航 + 右内容卡

    ConfigTransaction m_transaction;
    QLabel *m_previewLabel = nullptr;
    QPushButton *m_applyButton = nullptr;
    QPushButton *m_revertButton = nullptr;
    bool m_pendingApply = false;

    // M3a-⑨：拖拽导入待挂载的源 ISO。
    QString m_pendingDropIso;
};

#endif // VMDETAILPAGE_H
