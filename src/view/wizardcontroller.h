#ifndef KVM_ASSISTANT_VIEW_WIZARDCONTROLLER_H
#define KVM_ASSISTANT_VIEW_WIZARDCONTROLLER_H

// 2.0.0 P5：新建虚拟机向导控制器（QML 侧 context property "WizardCtl"）。
// 6 步向导：配置类型（典型/自定义）→ 安装介质 → 客户机操作系统 → 名称和位置 → 硬件 → 摘要。
// 承接旧 CreateWizard 语义：osidentity 自动识别 + UEFI/TPM 提示（capabilitytable）、
// wizardlogic 校验与上限、settingslogic 默认池回退、xmlbuilder 规格、vmorg 文件夹归属、
// errorl10n 错误文案；创建下发 LibvirtService::createDomain，成功后打开该 VM 标签。
// 依据：实施计划 P5、【方案】§6（createwizard.cpp 行）、【分配】§3.7、设计图场景 7。

#include "base/libvirttypes.h"
#include "base/osidentity.h"
#include "base/wizardlogic.h"
#include "base/isoaccess.h"
#include "base/xmlbuilder.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

class AppConfig;
class HelperClient;
class LibvirtService;
class ShellState;

class WizardController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int step READ step NOTIFY stepChanged)
    Q_PROPERTY(QString configType READ configType WRITE setConfigType NOTIFY formChanged)
    Q_PROPERTY(QString isoPath READ isoPath WRITE setIsoPath NOTIFY formChanged)
    Q_PROPERTY(bool isoLater READ isoLater WRITE setIsoLater NOTIFY formChanged)
    Q_PROPERTY(bool isoNeedsImport READ isoNeedsImport NOTIFY formChanged)
    Q_PROPERTY(bool isoNeedsPermission READ isoNeedsPermission NOTIFY formChanged)
    Q_PROPERTY(bool isoGranting READ isoGranting NOTIFY formChanged)
    Q_PROPERTY(bool isoGrantRequiresAdmin READ isoGrantRequiresAdmin NOTIFY formChanged)
    Q_PROPERTY(QString isoAccessError READ isoAccessError NOTIFY formChanged)
    Q_PROPERTY(QString isoPermissionText READ isoPermissionText NOTIFY formChanged)
    Q_PROPERTY(QString isoFileName READ isoFileName NOTIFY formChanged)
    Q_PROPERTY(QString isoSizeText READ isoSizeText NOTIFY formChanged)
    Q_PROPERTY(QString isoHint READ isoHint NOTIFY formChanged)
    Q_PROPERTY(QString detectedOsLabel READ detectedOsLabel NOTIFY formChanged)
    Q_PROPERTY(QString os READ os WRITE setOs NOTIFY formChanged)
    Q_PROPERTY(QVariantList osOptions READ osOptions CONSTANT)
    Q_PROPERTY(QString osLabel READ osLabel NOTIFY formChanged)
    Q_PROPERTY(QString firmwareLabel READ firmwareLabel NOTIFY formChanged)
    Q_PROPERTY(QString firmware READ firmware WRITE setFirmware NOTIFY formChanged)
    Q_PROPERTY(QVariantList firmwareOptions READ firmwareOptions NOTIFY formChanged)
    Q_PROPERTY(QString firmwareHint READ firmwareHint NOTIFY formChanged)
    Q_PROPERTY(QString osHint READ osHint NOTIFY formChanged)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY formChanged)
    Q_PROPERTY(QString nameError READ nameError NOTIFY formChanged)
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY formChanged)
    Q_PROPERTY(QStringList folders READ folders NOTIFY foldersChanged)
    Q_PROPERTY(QStringList folderLabels READ folderLabels NOTIFY foldersChanged)
    Q_PROPERTY(QVariantList pools READ pools NOTIFY poolsChanged)
    Q_PROPERTY(QString poolName READ poolName WRITE setPoolName NOTIFY formChanged)
    Q_PROPERTY(qint64 poolFreeGiB READ poolFreeGiB NOTIFY formChanged)
    Q_PROPERTY(QString poolHint READ poolHint NOTIFY formChanged)
    Q_PROPERTY(QString diskFormat READ diskFormat WRITE setDiskFormat NOTIFY formChanged)
    Q_PROPERTY(int vcpu READ vcpu WRITE setVcpu NOTIFY formChanged)
    Q_PROPERTY(int memoryMiB READ memoryMiB WRITE setMemoryMiB NOTIFY formChanged)
    Q_PROPERTY(QString memoryUnit READ memoryUnit WRITE setMemoryUnit NOTIFY formChanged)
    Q_PROPERTY(int diskGiB READ diskGiB WRITE setDiskGiB NOTIFY formChanged)
    Q_PROPERTY(QVariantList networks READ networks NOTIFY networksChanged)
    Q_PROPERTY(QString network READ network WRITE setNetwork NOTIFY formChanged)
    Q_PROPERTY(QString networkHint READ networkHint NOTIFY formChanged)
    Q_PROPERTY(QString videoModel READ videoModel WRITE setVideoModel NOTIFY formChanged)
    Q_PROPERTY(int vcpuMin READ vcpuMin NOTIFY formChanged)
    Q_PROPERTY(int vcpuMax READ vcpuMax NOTIFY formChanged)
    Q_PROPERTY(int memoryMinMiB READ memoryMinMiB NOTIFY formChanged)
    Q_PROPERTY(int memoryMaxMiB READ memoryMaxMiB NOTIFY formChanged)
    Q_PROPERTY(int diskMinGiB READ diskMinGiB NOTIFY formChanged)
    Q_PROPERTY(QString hostText READ hostText NOTIFY formChanged)
    Q_PROPERTY(bool startAfterCreate READ startAfterCreate WRITE setStartAfterCreate NOTIFY formChanged)
    Q_PROPERTY(QString summaryText READ summaryText NOTIFY formChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY errorChanged)
    Q_PROPERTY(bool creating READ creating NOTIFY creatingChanged)
    Q_PROPERTY(bool progressVisible READ progressVisible NOTIFY progressChanged)
    Q_PROPERTY(int progressPercent READ progressPercent NOTIFY progressChanged)
    Q_PROPERTY(QString progressText READ progressText NOTIFY progressChanged)

public:
    explicit WizardController(LibvirtService *libvirt, AppConfig *config = nullptr,
                              ShellState *shell = nullptr, QObject *parent = nullptr);

    // 可选注入配置（autoOpenViewer 决定创建成功后是否自动打开 VM 标签；未注入时保持默认打开）。
    void setConfig(AppConfig *config) { m_config = config; }

    int step() const { return m_step; }
    QString configType() const { return m_configType; }
    QString isoPath() const { return m_isoPath; }
    bool isoLater() const { return m_isoLater; }
    bool isoNeedsImport() const { return m_isoNeedsImport; }
    bool isoNeedsPermission() const { return m_isoNeedsImport && !m_isoLater; }
    bool isoGranting() const { return m_isoGranting; }
    bool isoGrantRequiresAdmin() const { return m_isoAccess.requiresAdmin; }
    QString isoAccessError() const { return m_isoAccessError; }
    QString isoPermissionText() const;
    QString isoFileName() const;
    QString isoSizeText() const;
    QString isoHint() const;
    QString detectedOsLabel() const { return m_detectedOsLabel; }
    QString os() const { return m_osId; }
    QVariantList osOptions() const { return m_osOptions; }
    QString osLabel() const;
    QString firmwareLabel() const;
    QString firmware() const;
    QVariantList firmwareOptions() const;
    QString firmwareHint() const;
    QString osHint() const;

    QString name() const { return m_name; }
    QString nameError() const;
    QString folder() const { return m_folder; }
    QStringList folders() const { return m_folders; }
    QStringList folderLabels() const { return m_folderLabels; }
    QString folderDisplayName(const QString &id) const;
    QVariantList pools() const { return m_pools; }
    QString poolName() const { return m_poolName; }
    qint64 poolFreeGiB() const;
    QString poolHint() const;
    QString diskFormat() const { return m_diskFormat; }

    int vcpu() const { return m_vcpu; }
    int memoryMiB() const { return m_memoryMiB; }
    QString memoryUnit() const { return m_memoryUnit; }
    int diskGiB() const { return m_diskGiB; }
    QVariantList networks() const { return m_networks; }
    QString network() const { return m_network; }
    QString networkHint() const;
    QString videoModel() const { return m_videoModel; }
    int vcpuMin() const { return m_limits.vcpuMin; }
    int vcpuMax() const { return m_limits.vcpuMax; }
    int memoryMinMiB() const { return m_limits.memoryMinMiB; }
    int memoryMaxMiB() const { return m_limits.memoryMaxMiB; }
    int diskMinGiB() const { return int(m_limits.diskMinGiB); }
    QString hostText() const;
    bool startAfterCreate() const { return m_startAfterCreate; }
    QString summaryText() const;
    QString errorText() const { return m_errorText; }
    bool creating() const { return m_creating; }
    bool progressVisible() const { return m_progressVisible; }
    int progressPercent() const { return m_progressPercent; }
    QString progressText() const { return m_progressText; }

    // 测试/嵌入：覆盖宿主核数/内存（影响 limitsFor 与校验）。
    void setHostOverride(int cpus, qint64 memoryMiB);

    // ---- 属性 setter（Q_PROPERTY WRITE）----
    void setConfigType(const QString &type);
    void setIsoPath(const QString &path);
    void setIsoLater(bool later);
    void setOs(const QString &id);
    void setFirmware(const QString &value);
    void setName(const QString &name);
    void setFolder(const QString &folder);
    void setPoolName(const QString &name);
    void setDiskFormat(const QString &format);
    void setVcpu(int value);
    void setMemoryMiB(int value);
    void setMemoryUnit(const QString &unit);
    void setDiskGiB(int value);
    void setNetwork(const QString &name);
    void setVideoModel(const QString &model);
    void setStartAfterCreate(bool value);

    // ---- QML 可调用命令 ----
    Q_INVOKABLE void reset();
    Q_INVOKABLE void next();
    Q_INVOKABLE void back();
    Q_INVOKABLE void goStep(int index);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void create();
    Q_INVOKABLE QString validateStep(int index) const;
    Q_INVOKABLE QVariantMap inspectIsoDrop(const QVariantList &urls) const;
    Q_INVOKABLE QString setIsoPathFromUrl(const QString &urlOrPath);
    Q_INVOKABLE void grantIsoAccess();
    Q_INVOKABLE void clearIsoAccessError();

signals:
    void stepChanged();
    void formChanged();
    void foldersChanged();
    void poolsChanged();
    void networksChanged();
    void errorChanged();
    void creatingChanged();
    void progressChanged();
    void actionDispatched(const QString &action, const QVariantList &args);
    void actionRejected(const QString &message);
    void created(const QString &domain);

private slots:
    void onSnapshotReady(const libvirtdata::Snapshot &snapshot);
    void onDomainCreated(bool ok, const QString &message, const QString &domainName);
    void onImportProgress(int percent, const QString &message);

private:
    void setError(const QString &message);
    void refreshHostInfo();
    void refreshHostDefaults();
    void applyOsDefaults();
    static bool ovmfAvailable();
    static bool firmwareAllowed(xmlbuilder::OsFamily family, xmlbuilder::Firmware firmware);
    void refreshLimits();
    void reloadFolders();
    void reloadPools();
    void reloadNetworks();
    bool networkKnown(const QString &name) const;
    QString networkDisplayText() const;
    void applyDetectedOs(const osidentity::OsOption &detected);
    void refreshIsoAccess();
    void onIsoGrantFinished(int result, const QString &output, const QString &error);
    xmlbuilder::DomainSpec buildSpec() const;
    QString findOsIdFor(const osidentity::OsOption &option) const;
    const osidentity::OsOption *curatedOption(const QString &id) const;

    static QString familyKey(xmlbuilder::OsFamily family);
    static xmlbuilder::OsFamily familyFromKey(const QString &key);
    static QString videoKey(xmlbuilder::VideoModel video);
    static QString videoLabel(const QString &model);
    static bool isKnownVideo(const QString &model);

    LibvirtService *m_libvirt = nullptr;
    AppConfig *m_config = nullptr;
    ShellState *m_shell = nullptr;

    QVector<osidentity::OsOption> m_catalog;
    QVariantList m_osOptions;
    int m_hostCpus = 4;
    qint64 m_hostMemMiB = 4096;
    bool m_hostOverridden = false;
    wizardlogic::Limits m_limits;
    libvirtdata::Snapshot m_snapshot;
    QStringList m_existingNames;

    int m_step = 0;
    QString m_configType = QStringLiteral("typical");
    QString m_isoPath;
    bool m_isoLater = false;
    bool m_isoNeedsImport = false;
    bool m_isoGranting = false;
    QString m_isoAccessError;
    isoaccess::AccessInfo m_isoAccess;
    HelperClient *m_isoHelper = nullptr;
    QString m_detectedOsLabel;

    QString m_osId = QStringLiteral("linux-other");
    xmlbuilder::OsFamily m_osFamily = xmlbuilder::OsFamily::Linux;
    xmlbuilder::Firmware m_firmware = xmlbuilder::Firmware::Bios;
    QString m_name;
    QString m_folder;
    QStringList m_folders;
    QStringList m_folderLabels; // 与 m_folders 对齐的路径显示名（支持嵌套/同名）
    QVariantList m_pools;
    QString m_poolName;
    QVariantList m_networks;
    QString m_network;
    QString m_diskFormat = QStringLiteral("qcow2");
    int m_vcpu = 2;
    int m_memoryMiB = 2048;
    QString m_memoryUnit = QStringLiteral("MiB");
    int m_diskGiB = 30;
    QString m_videoModel = QStringLiteral("qxl");
    bool m_startAfterCreate = true;

    QString m_errorText;
    bool m_creating = false;
    bool m_progressVisible = false;
    int m_progressPercent = 0;
    QString m_progressText;
};

#endif // KVM_ASSISTANT_VIEW_WIZARDCONTROLLER_H
