#ifndef KVM_ASSISTANT_VIEW_ISOCONTROLLER_H
#define KVM_ASSISTANT_VIEW_ISOCONTROLLER_H

// 2.0.0 P4：ISO 镜像库工具标签控制器（QML 侧 context property "IsoCtl"）。
// 承接旧 IsoLibraryPage 语义：扫描目录 + 池内 .iso 卷合并、来源/分类筛选、搜索、排序、
// 收藏（QSettings iso/favorites）、最近使用（iso/recent）、导入到池（导入/下载→导入）、
// 插入到虚拟机/弹出光驱（MediaPickerPopup 复用）、SHA-256 校验、清理未用池内卷。
// 复用 base 逻辑：isolibrary（扫描/命名/大小/清理候选）、console::isocontrol（候选合并/过滤/介质门控）、
// downloadlogic（URL/文件名/校验）、isodownloader（下载编排）、poolpolicy/settingslogic。
// 依据：实施计划 P4、【方案】§6（isolibrarypage.cpp 行）、【分配】§3.9。

#include "base/downloadlogic.h"
#include "base/isolibrary.h"
#include "base/isoaccess.h"
#include "base/libvirttypes.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class AppConfig;
class HelperClient;
class IsoDownloader;
class LibvirtService;

class IsoController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList entries READ entries NOTIFY entriesChanged)
    Q_PROPERTY(QVariantList visibleEntries READ visibleEntries NOTIFY visibleEntriesChanged)
    Q_PROPERTY(QVariantList chips READ chips NOTIFY entriesChanged)
    Q_PROPERTY(QVariantList scanDirStatus READ scanDirStatus NOTIFY scanDirStatusChanged)
    Q_PROPERTY(int entryCount READ entryCount NOTIFY entriesChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY entriesChanged)
    Q_PROPERTY(QString sourceFilter READ sourceFilter WRITE setSourceFilter NOTIFY viewChanged)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY viewChanged)
    Q_PROPERTY(QString sortBy READ sortBy WRITE setSortBy NOTIFY viewChanged)
    Q_PROPERTY(QString selectedPath READ selectedPath WRITE setSelectedPath NOTIFY selectedChanged)
    Q_PROPERTY(QVariantMap selected READ selected NOTIFY selectedChanged)
    Q_PROPERTY(QVariantList targets READ targets NOTIFY targetsChanged)
    Q_PROPERTY(QVariantList pools READ pools NOTIFY poolsChanged)
    Q_PROPERTY(QStringList poolNames READ poolNames NOTIFY poolsChanged)
    Q_PROPERTY(QString defaultPool READ defaultPool NOTIFY poolsChanged)
    Q_PROPERTY(QStringList favorites READ favorites NOTIFY entriesChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QString sha256 READ sha256 NOTIFY sha256Changed)
    Q_PROPERTY(QString sha256State READ sha256State NOTIFY sha256Changed)
    Q_PROPERTY(bool importing READ importing NOTIFY progressChanged)
    Q_PROPERTY(int importPercent READ importPercent NOTIFY progressChanged)
    Q_PROPERTY(bool downloading READ downloading NOTIFY progressChanged)
    Q_PROPERTY(int downloadPercent READ downloadPercent NOTIFY progressChanged)
    Q_PROPERTY(QString downloadText READ downloadText NOTIFY progressChanged)

public:
    explicit IsoController(LibvirtService *libvirt, AppConfig *config = nullptr,
                           QObject *parent = nullptr);
    ~IsoController() override;

    QVariantList entries() const { return m_entriesCache; }
    QVariantList visibleEntries() const { return m_visibleCache; }
    QVariantList chips() const { return m_chipsCache; }
    // 生效扫描目录逐条状态：{ path, exists, isoCount }（首选项/镜像库条带/弹层共用）。
    QVariantList scanDirStatus() const { return m_scanDirStatus; }
    int entryCount() const { return m_views.size(); }
    bool loaded() const { return m_loaded; }
    QString sourceFilter() const { return m_sourceFilter; }
    QString query() const { return m_query; }
    QString sortBy() const { return m_sortBy; }
    QString selectedPath() const { return m_selectedPath; }
    void setSelectedPath(const QString &path) { select(path); }
    QVariantMap selected() const { return m_selectedCache; }
    QVariantList targets() const;
    QVariantList pools() const;
    QStringList poolNames() const;
    QString defaultPool() const;
    QStringList favorites() const { return m_favorites; }
    QString statusMessage() const { return m_statusMessage; }
    QString sha256() const { return m_sha256; }
    QString sha256State() const { return m_sha256State; }
    bool importing() const { return m_importing; }
    int importPercent() const { return m_importPercent; }
    bool downloading() const { return m_downloading; }
    int downloadPercent() const { return m_downloadPercent; }
    QString downloadText() const { return m_downloadText; }

    // 测试/嵌入：覆盖扫描根目录（启用后严格使用该列表，空列表=不扫描任何目录）。
    void setScanDirsOverride(const QStringList &dirs);
    void clearScanDirsOverride();
    bool hasScanDirsOverride() const { return m_scanOverrideActive; }
    QStringList scanDirs() const;

    // ---- QML 可调用命令 ----
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setSourceFilter(const QString &key);
    Q_INVOKABLE void setQuery(const QString &text);
    Q_INVOKABLE void setSortBy(const QString &key);
    Q_INVOKABLE void select(const QString &path);
    Q_INVOKABLE QString toggleFavorite(const QString &path);
    Q_INVOKABLE QString importIso(const QString &path, const QString &poolName);
    Q_INVOKABLE QString downloadFromUrl(const QString &url, const QString &sha256,
                                        const QString &fileName);
    Q_INVOKABLE void cancelDownload();
    Q_INVOKABLE void computeSha256();
    Q_INVOKABLE void refreshTargets();
    Q_INVOKABLE QVariantList mediaCandidates(const QString &query) const;
    Q_INVOKABLE QString insertIso(const QString &domain, const QString &isoPath);
    Q_INVOKABLE QString ejectIso(const QString &domain);
    Q_INVOKABLE QString mountedDomain(const QString &path) const;
    Q_INVOKABLE QVariantList cleanupCandidates(int days) const;
    Q_INVOKABLE QString deleteIsoVolume(const QString &poolName, const QString &volumeName);
    Q_INVOKABLE QVariantMap inspectIsoDrop(const QVariantList &urls) const;
    Q_INVOKABLE QVariantMap checkIsoAccess(const QString &path) const;
    Q_INVOKABLE void grantIsoAccess(const QString &path);

signals:
    void entriesChanged();
    void visibleEntriesChanged();
    void scanDirStatusChanged();
    void viewChanged();
    void selectedChanged();
    void targetsChanged();
    void poolsChanged();
    void statusMessageChanged();
    void sha256Changed();
    void progressChanged();
    void actionDispatched(const QString &action, const QVariantList &args);
    void actionRejected(const QString &message);
    void isoAccessFinished(const QString &path, bool ok, const QString &message);

private slots:
    void onPoolsReady(QVector<libvirtdata::PoolDetail> pools);
    void onSnapshotReady(const libvirtdata::Snapshot &snapshot);
    void onDomainDetailReady(const QString &name, libvirtdata::DomainDetail detail);
    void onImportProgress(int percent, const QString &message);
    void onIsoImported(bool ok, const QString &sourcePath, const QString &volumePath);
    void onDownloadProgress(downloadlogic::DownloadProgress progress);
    void onDownloadFinished(bool ok, const QString &filePath, const QString &error);
    void onOperationFinished(bool ok, const QString &message);
    void onReadFailed(const QString &target, const QString &message);

private:
    struct EntryView {
        isolibrary::IsoEntry entry;
        bool favorite = false;
        bool recent = false;
        QString category;
        QStringList mountedDomains;
    };
    struct DetailCache {
        bool hasCdrom = false;
        vmstate::PowerState state = vmstate::PowerState::Unknown;
        QString mountedIso;
    };

    void refreshInternal();
    void rebuildViews();
    void rebuildVisible();
    void updateSelected();
    void rebuildRecents();
    void recordRecent(const QString &path);
    void setStatus(const QString &message);
    QString reject(const QString &message);
    QString categoryOf(const QString &fileName) const;
    bool findView(const QString &path, EntryView *out = nullptr) const;
    QStringList scanWarnings() const { return m_warnings; }
    QVariantMap viewToMap(const EntryView &view) const;
    void ensureDownloader();

    LibvirtService *m_libvirt = nullptr;
    AppConfig *m_config = nullptr;
    IsoDownloader *m_downloader = nullptr;

    QVector<libvirtdata::PoolDetail> m_pools;
    QVector<libvirtdata::DomainInfo> m_domains;
    QHash<QString, DetailCache> m_detailCache;
    QHash<QString, QString> m_mounted;   // 域 -> 当前挂载 ISO 路径

    QVector<isolibrary::IsoEntry> m_scanned;
    QVector<isolibrary::IsoEntry> m_allEntries;
    QVector<EntryView> m_views;
    QStringList m_warnings;
    QStringList m_scanOverride;
    bool m_scanOverrideActive = false;

    QVariantList m_entriesCache;
    QVariantList m_visibleCache;
    QVariantList m_chipsCache;
    QVariantList m_scanDirStatus;
    QVariantMap m_selectedCache;

    QStringList m_favorites;
    QStringList m_recentValues;
    QSet<QString> m_recentPaths;

    QString m_sourceFilter = QStringLiteral("all");
    QString m_query;
    QString m_sortBy = QStringLiteral("recent");
    QString m_selectedPath;
    QString m_statusMessage;
    QString m_sha256;
    QString m_sha256State = QStringLiteral("idle");

    bool m_poolsLoaded = false;
    bool m_loaded = false;
    bool m_importing = false;
    int m_importPercent = 0;
    bool m_downloading = false;
    int m_downloadPercent = 0;
    QString m_downloadText;
    bool m_downloadCancelled = false;
    bool m_downloadImporting = false;
    QString m_pendingImportPath;
    QString m_pendingDeleteVolume;
    HelperClient *m_isoAccessHelper = nullptr;
    QString m_isoGrantPath;
    bool m_isoGranting = false;
};

#endif // KVM_ASSISTANT_VIEW_ISOCONTROLLER_H
