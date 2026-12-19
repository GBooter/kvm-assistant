#ifndef KVM_ASSISTANT_VIEW_CONFIGCONTROLLER_H
#define KVM_ASSISTANT_VIEW_CONFIGCONTROLLER_H

// 2.0.0 P3：虚拟机设置控制器（QML 侧 context property "ConfigCtl"）。
// 承接旧 VmDetailPage 的六分节能力：计算/磁盘与存储/网络/引导/显示 + 快照门控；
// 统一事务模型（ConfigTransaction）：待应用值 -> 预览 -> applyChanges() 一次下发。
// 复用 base 逻辑：vmconfiglogic / capabilitytable / snapshotlogic / sharelogic / domaincopy。
// 依据：实施计划 P3、【方案】§7.3 第 6~7 项、【分配】§3.4/§3.5。

#include "base/libvirttypes.h"
#include "base/vmstate.h"
#include "view/configtransaction.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class AppConfig;
class LibvirtService;
class QNetworkAccessManager;
class QNetworkReply;
class QSaveFile;

class ConfigController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString domain READ domain NOTIFY domainChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY detailChanged)
    Q_PROPERTY(QString stateKey READ stateKey NOTIFY detailChanged)
    Q_PROPERTY(QString stateText READ stateText NOTIFY detailChanged)
    Q_PROPERTY(bool isShutoff READ isShutoff NOTIFY detailChanged)
    Q_PROPERTY(bool coldBlocked READ coldBlocked NOTIFY detailChanged)
    Q_PROPERTY(QVariantMap detail READ detail NOTIFY detailChanged)
    Q_PROPERTY(QVariantList disks READ disks NOTIFY detailChanged)
    Q_PROPERTY(QVariantList nics READ nics NOTIFY detailChanged)
    Q_PROPERTY(QVariantList pools READ pools NOTIFY poolsChanged)
    Q_PROPERTY(QVariantList snapshots READ snapshots NOTIFY snapshotsChanged)
    Q_PROPERTY(QVariantList bootDevices READ bootDevices NOTIFY detailChanged)
    Q_PROPERTY(QStringList videoModels READ videoModels CONSTANT)
    Q_PROPERTY(QStringList nicModels READ nicModels CONSTANT)
    Q_PROPERTY(int hostCores READ hostCores CONSTANT)
    Q_PROPERTY(int hostMemoryMiB READ hostMemoryMiB CONSTANT)

    // ---- 统一事务（待应用值） ----
    Q_PROPERTY(bool dirty READ dirty NOTIFY transactionChanged)
    Q_PROPERTY(QString previewText READ previewText NOTIFY transactionChanged)
    Q_PROPERTY(int pendingVcpu READ pendingVcpu NOTIFY transactionChanged)
    Q_PROPERTY(int pendingMemory READ pendingMemory NOTIFY transactionChanged)
    Q_PROPERTY(QString pendingVideo READ pendingVideo NOTIFY transactionChanged)
    Q_PROPERTY(QString pendingNote READ pendingNote NOTIFY transactionChanged)
    Q_PROPERTY(bool pendingAutostart READ pendingAutostart NOTIFY transactionChanged)
    Q_PROPERTY(QStringList pendingBootOrder READ pendingBootOrder NOTIFY transactionChanged)

    // ---- 快照能力门控（与 SnapshotController / 旧页一致口径） ----
    Q_PROPERTY(bool snapshotAllowed READ snapshotAllowed NOTIFY detailChanged)
    Q_PROPERTY(QString snapshotGateReason READ snapshotGateReason NOTIFY detailChanged)
    Q_PROPERTY(int snapshotCount READ snapshotCount NOTIFY snapshotsChanged)

    // ---- 文件互通（sharelogic 持久化） ----
    Q_PROPERTY(QString spiceFolder READ spiceFolder NOTIFY shareChanged)
    Q_PROPERTY(QString smbFolder READ smbFolder NOTIFY shareChanged)
    Q_PROPERTY(QString smbUrl READ smbUrl NOTIFY shareChanged)
    Q_PROPERTY(int cloneRequiredGiB READ cloneRequiredGiB NOTIFY detailChanged)

    // ---- 操作反馈 ----
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    // ---- 客机工具 Windows 工具盘下载/检查更新（spice-space.org 官方安装包 → 生成 ISO） ----
    Q_PROPERTY(bool guestToolsBusy READ guestToolsBusy NOTIFY guestToolsChanged)
    Q_PROPERTY(int guestToolsPercent READ guestToolsPercent NOTIFY guestToolsChanged)
    Q_PROPERTY(QString guestToolsStatus READ guestToolsStatus NOTIFY guestToolsChanged)
    Q_PROPERTY(QString guestToolsUpdateText READ guestToolsUpdateText NOTIFY guestToolsChanged)

public:
    explicit ConfigController(LibvirtService *libvirt, QObject *parent = nullptr);

    QString domain() const { return m_domain; }
    bool loaded() const { return m_loaded; }
    QString stateKey() const;
    QString stateText() const;
    bool isShutoff() const;
    bool coldBlocked() const;
    QVariantMap detail() const;
    QVariantList disks() const;
    QVariantList nics() const;
    QVariantList pools() const;
    QVariantList snapshots() const;
    QVariantList bootDevices() const;
    QStringList videoModels() const;
    QStringList nicModels() const;
    int hostCores() const;
    int hostMemoryMiB() const;

    bool dirty() const;
    QString previewText() const;
    int pendingVcpu() const;
    int pendingMemory() const;
    QString pendingVideo() const;
    QString pendingNote() const;
    bool pendingAutostart() const;
    QStringList pendingBootOrder() const;

    bool snapshotAllowed() const;
    QString snapshotGateReason() const;
    int snapshotCount() const;

    QString spiceFolder() const;
    QString smbFolder() const;
    QString smbUrl() const;
    int cloneRequiredGiB() const;
    QString statusMessage() const { return m_statusMessage; }
    bool guestToolsBusy() const { return m_toolsBusy; }
    int guestToolsPercent() const { return m_toolsPercent; }
    QString guestToolsStatus() const { return m_toolsStatus; }
    QString guestToolsUpdateText() const { return m_toolsUpdateText; }

    // 可选注入配置（downloadDir 决定客机工具盘缓存目录；未注入时使用默认缓存目录）。
    void setConfig(AppConfig *config);

    // ---- 供 AppController / 测试注入调度 ----
    Q_INVOKABLE void openConfig(const QString &domain);
    Q_INVOKABLE void closeConfig();
    Q_INVOKABLE void reload();

    // 统一事务：修改待应用值 / 放弃 / 应用（一次下发 run 的所有差异）。
    Q_INVOKABLE void setPendingVcpu(int value);
    Q_INVOKABLE void setPendingMemory(int value);
    Q_INVOKABLE void setPendingVideo(const QString &model);
    Q_INVOKABLE void setPendingNote(const QString &note);
    Q_INVOKABLE void setPendingAutostart(bool enabled);
    Q_INVOKABLE void setPendingBootOrder(const QStringList &devices);
    Q_INVOKABLE void moveBootDevice(int index, int delta);
    Q_INVOKABLE QString applyChanges();
    Q_INVOKABLE void discardChanges();

    // 即时操作（磁盘/光驱/网卡/连接/克隆/导出/自启等）。
    Q_INVOKABLE QString addDisk(const QString &poolName, int sizeGiB);
    Q_INVOKABLE QString removeDisk(const QString &target, bool deleteVolume);
    Q_INVOKABLE QString resizeDisk(const QString &target, qint64 newCapacityGiB);
    Q_INVOKABLE QString migrateDisks(const QString &targetPool, bool deleteOld);
    Q_INVOKABLE QString insertMedia(const QString &isoPath);
    Q_INVOKABLE QString ejectMedia();
    // 客机工具：检测本机缓存的 Windows 工具盘（默认 AppDataLocation/guest-tools/spice-guest-tools.iso）并挂载。
    Q_INVOKABLE QString guestToolsIsoPath() const;
    Q_INVOKABLE QString guestToolsCacheText() const;
    Q_INVOKABLE QString mountGuestTools();
    // 下载官方安装包并生成工具盘 ISO；返回空串表示已开始，否则为错误提示。
    Q_INVOKABLE QString downloadGuestTools();
    // HEAD 对比上游 Last-Modified/ETag/大小；返回空串表示已开始检查。
    Q_INVOKABLE QString checkGuestToolsUpdate();
    Q_INVOKABLE void cancelGuestTools();
    Q_INVOKABLE QString addNic(const QString &model, const QString &mac,
                               const QString &network);
    Q_INVOKABLE QString removeNic(const QString &mac);
    Q_INVOKABLE void connectNat();
    Q_INVOKABLE void connectHostOnly();
    Q_INVOKABLE void probeSnapshot();
    Q_INVOKABLE QString cloneDomain(const QString &newName, const QString &targetPool,
                                    bool linked);
    Q_INVOKABLE void exportDisks(const QString &destDir);
    Q_INVOKABLE void sendCad();
    Q_INVOKABLE void setSpiceFolder(const QString &path);
    Q_INVOKABLE void setSmbFolder(const QString &path);
    Q_INVOKABLE QString validateFolder(const QString &path) const;

    // 覆盖快照探测结果（测试/运行时探测反馈用）。
    void setProbeOverride(bool done, bool allowed, const QString &reason = QString());

public slots:
    void onDomainDetailReady(const QString &name, const libvirtdata::DomainDetail &detail);
    void onSnapshotsReady(const QString &name,
                          const QVector<libvirtdata::SnapshotInfo> &snapshots);
    void onPoolsReady(const QVector<libvirtdata::PoolDetail> &pools);
    void onOperationFinished(bool ok, const QString &message);
    void onReadFailed(const QString &target, const QString &message);

signals:
    void domainChanged();
    void detailChanged();
    void poolsChanged();
    void snapshotsChanged();
    void shareChanged();
    void transactionChanged();
    void statusMessageChanged();
    void guestToolsChanged();
    void actionDispatched(const QString &action, const QVariantMap &args);
    void applyRejected(const QString &message);
    void configOpened(const QString &domain);

private:
    void resetTransactionFromDetail();
    void emitTransactionChanged();
    void setStatus(const QString &message);
    void dispatch(const QString &action, const QVariantMap &args);
    const libvirtdata::SnapshotInfo *snapshotInfo(const QString &name) const;

    // 客机工具盘下载/检查更新内部流程。
    QString guestToolsCacheDir() const;
    QString guestToolsIsoFile() const;
    QString guestToolsMetaFile() const;
    QJsonObject readGuestToolsMeta() const;
    bool writeGuestToolsMeta(const QJsonObject &meta) const;
    void setGuestToolsState(bool busy, int percent, const QString &status,
                            const QString &updateText = QString());
    void startNextGuestToolsDownload();
    void finishGuestToolsDownload();
    QString buildGuestToolsIso();
    void startNextGuestToolsCheck();

    LibvirtService *m_libvirt = nullptr;
    AppConfig *m_config = nullptr;
    QString m_domain;
    bool m_loaded = false;
    libvirtdata::DomainDetail m_detail;
    QVector<libvirtdata::SnapshotInfo> m_snapshots;
    QVector<libvirtdata::PoolDetail> m_pools;
    ConfigTransaction m_transaction;
    QString m_statusMessage;
    bool m_probeDone = false;
    bool m_probeAllowed = false;
    QString m_probeReason;

    // 客机工具盘下载/检查更新状态（异步 QNetworkAccessManager）。
    QNetworkAccessManager *m_toolsNetwork = nullptr;
    QNetworkReply *m_toolsReply = nullptr;
    QSaveFile *m_toolsSave = nullptr;
    bool m_toolsBusy = false;
    bool m_toolsCancelled = false;
    int m_toolsPercent = 0;
    int m_toolsIndex = 0;
    int m_checkIndex = 0;
    int m_checkChanged = 0;
    int m_checkFailed = 0;
    QJsonArray m_toolsFileMeta;
    QString m_toolsStatus;
    QString m_toolsUpdateText;
};

#endif // KVM_ASSISTANT_VIEW_CONFIGCONTROLLER_H
