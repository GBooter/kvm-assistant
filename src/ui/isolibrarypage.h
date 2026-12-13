#ifndef ISOLIBRARYPAGE_H
#define ISOLIBRARYPAGE_H

// M3a-D6 ISO 库：本地目录扫描、池内 ISO、导入、挂载、清理入口。
// 所有写操作转交 LibvirtService。

#include "base/downloadlogic.h"
#include "base/isolibrary.h"
#include "base/libvirttypes.h"

#include <QPointer>
#include <QVector>
#include <QWidget>

class LibvirtService;
class AppConfig;
class IsoDownloader;
class QComboBox;
class QDragEnterEvent;
class QDropEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressDialog;
class QPushButton;
class QTableWidget;
class VmListModel;

class IsoLibraryPage : public QWidget
{
    Q_OBJECT

public:
    explicit IsoLibraryPage(LibvirtService *service, VmListModel *vmModel,
                            QWidget *parent = nullptr);

    // 为空时退回旧 QSettings 行为。
    void setAppConfig(AppConfig *config);

public slots:
    void setPools(const QVector<libvirtdata::PoolDetail> &pools);
    void showResult(bool ok, const QString &message);
    void showImportProgress(int percent, const QString &message);

signals:
    void refreshRequested();

protected:
    // M3a-⑨：拖入单个 ISO 直接导入所选存储池。
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private slots:
    void rescan();
    void addScanDir();
    void downloadFromUrl();
    void cancelDownload();
    void onDownloadProgress(const downloadlogic::DownloadProgress &progress);
    void onDownloadFinished(bool ok, const QString &filePath, const QString &error);
    void handleIsoImported(bool ok, const QString &sourcePath, const QString &volumePath);
    void importSelected();
    void mountSelected();
    void cleanupUnused();
    void updateActions();
    void applyEntryView();     // B5：按搜索/来源/收藏/排序重建表格
    void toggleFavorite();     // B5：收藏/取消收藏选中 ISO

private:
    void rebuildEntries();
    void rebuildSourceList();                  // 1.3.4 聚合 m_entries 生成左侧来源/池列表
    QString currentSourceKey() const;          // 1.3.4 当前左侧选中的过滤键
    void applyRecents();
    void recordRecent(const QString &path);
    QStringList favoriteIsos() const;
    void setFavoriteIsos(const QStringList &paths);
    const isolibrary::IsoEntry *selectedEntry() const;
    QStringList extraScanDirs() const;
    void startImport(const QString &path);
    void startImportToPool(const QString &pool, const QString &path);
    QString defaultPoolName() const;
    void setDownloadActive(bool active);
    void closeProgress();

    LibvirtService *m_service = nullptr;
    VmListModel *m_vmModel = nullptr;
    AppConfig *m_appConfig = nullptr;
    QVector<libvirtdata::PoolDetail> m_pools;
    QVector<isolibrary::IsoEntry> m_entries;

    QLabel *m_status = nullptr;
    QLineEdit *m_search = nullptr;             // B5 ISO 搜索
    QListWidget *m_sourceList = nullptr;       // 1.3.4 左侧来源/池主列表（全部/收藏/最近/池内·池/扫描目录）
    QComboBox *m_sortCombo = nullptr;          // B5 排序（最近使用/名称/大小）
    QPushButton *m_favoriteButton = nullptr;   // B5 收藏切换
    QTableWidget *m_table = nullptr;
    QComboBox *m_poolCombo = nullptr;
    QComboBox *m_vmCombo = nullptr;
    QPushButton *m_downloadButton = nullptr;
    QPushButton *m_importButton = nullptr;
    QPushButton *m_mountButton = nullptr;
    QPushButton *m_cleanupButton = nullptr;
    QPointer<QProgressDialog> m_progress;
    IsoDownloader *m_downloader = nullptr;
    QProgressDialog *m_downloadDialog = nullptr;
    QString m_pendingImportPath;
    bool m_downloadActive = false;
    bool m_downloadCancelled = false;
};

#endif // ISOLIBRARYPAGE_H
