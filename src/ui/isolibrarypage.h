#ifndef ISOLIBRARYPAGE_H
#define ISOLIBRARYPAGE_H

// M3a-D6 ISO 库：本地目录扫描、池内 ISO、导入、挂载、清理入口。
// 所有写操作转交 LibvirtService。

#include "base/isolibrary.h"
#include "base/libvirttypes.h"

#include <QVector>
#include <QWidget>

class LibvirtService;
class AppConfig;
class QComboBox;
class QDragEnterEvent;
class QDropEvent;
class QLabel;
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
    void importSelected();
    void mountSelected();
    void cleanupUnused();
    void updateActions();

private:
    void rebuildEntries();
    void applyRecents();
    void recordRecent(const QString &path);
    const isolibrary::IsoEntry *selectedEntry() const;
    QStringList extraScanDirs() const;
    void startImport(const QString &path);

    LibvirtService *m_service = nullptr;
    VmListModel *m_vmModel = nullptr;
    AppConfig *m_appConfig = nullptr;
    QVector<libvirtdata::PoolDetail> m_pools;
    QVector<isolibrary::IsoEntry> m_entries;

    QLabel *m_status = nullptr;
    QTableWidget *m_table = nullptr;
    QComboBox *m_poolCombo = nullptr;
    QComboBox *m_vmCombo = nullptr;
    QPushButton *m_importButton = nullptr;
    QPushButton *m_mountButton = nullptr;
    QPushButton *m_cleanupButton = nullptr;
    QProgressDialog *m_progress = nullptr;
};

#endif // ISOLIBRARYPAGE_H
