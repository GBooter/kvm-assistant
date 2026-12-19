#ifndef KVM_ASSISTANT_VIEW_ENVCONTROLLER_H
#define KVM_ASSISTANT_VIEW_ENVCONTROLLER_H

// 2.0.0 P5：环境管家工具标签控制器（QML 侧 context property "EnvCtl"）。
// 承接旧 EnvManagerPage 语义：九项检测卡片（EnvDetector + envmanagerlogic 文案/三态/修复建议）、
// 状态汇总、重新检测、一键安装/一键修复/修复软件包（SetupOrchestrator）、取消/重启后继续、
// 进度/日志、卸载预检与执行、包事务/授权状态透传（PackageKitService + HelperClient）。
// 联动：envReady/envMissingCount 同步 ShellState（工具栏 chip、库底部标签、主页警示条）。
// 依据：实施计划 P5、【方案】§6（envmanagerpage.cpp 行）、【分配】§3.8、设计图场景 8。

#include "base/envdetector.h"
#include "base/envmanagerlogic.h"
#include "base/helperclient.h"
#include "base/libvirttypes.h"
#include "base/packagekitservice.h"
#include "base/repairplan.h"
#include "base/setupstate.h"

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

class LibvirtService;
class SetupOrchestrator;
class ShellState;

class EnvController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList cards READ cards NOTIFY cardsChanged)
    Q_PROPERTY(int cardCount READ cardCount NOTIFY cardsChanged)
    Q_PROPERTY(int greenCount READ greenCount NOTIFY cardsChanged)
    Q_PROPERTY(int yellowCount READ yellowCount NOTIFY cardsChanged)
    Q_PROPERTY(int redCount READ redCount NOTIFY cardsChanged)
    Q_PROPERTY(int missingCount READ missingCount NOTIFY cardsChanged)
    Q_PROPERTY(bool envReady READ envReady NOTIFY cardsChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY cardsChanged)
    Q_PROPERTY(QString summaryText READ summaryText NOTIFY cardsChanged)
    Q_PROPERTY(QString badgeText READ badgeText NOTIFY cardsChanged)
    Q_PROPERTY(QString hostText READ hostText NOTIFY cardsChanged)
    Q_PROPERTY(int hostThreads READ hostThreads NOTIFY cardsChanged)
    Q_PROPERTY(double hostMemoryGiB READ hostMemoryGiB NOTIFY cardsChanged)
    Q_PROPERTY(QStringList missingTitles READ missingTitles NOTIFY cardsChanged)
    Q_PROPERTY(QString installListText READ installListText CONSTANT)
    Q_PROPERTY(bool detecting READ detecting NOTIFY busyChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool canInstall READ canInstall NOTIFY busyChanged)
    Q_PROPERTY(bool canRepair READ canRepair NOTIFY busyChanged)
    Q_PROPERTY(bool canCancel READ canCancel NOTIFY busyChanged)
    Q_PROPERTY(bool progressVisible READ progressVisible NOTIFY progressChanged)
    Q_PROPERTY(int progressPercent READ progressPercent NOTIFY progressChanged)
    Q_PROPERTY(QString progressText READ progressText NOTIFY progressChanged)
    Q_PROPERTY(QString stageKey READ stageKey NOTIFY stageChanged)
    Q_PROPERTY(QString stageText READ stageText NOTIFY stageChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusChanged)
    Q_PROPERTY(QString noticeText READ noticeText NOTIFY statusChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY statusChanged)
    Q_PROPERTY(QString bannerKind READ bannerKind NOTIFY bannerChanged)
    Q_PROPERTY(QString bannerText READ bannerText NOTIFY bannerChanged)
    Q_PROPERTY(bool bannerVisible READ bannerVisible NOTIFY bannerChanged)
    Q_PROPERTY(QStringList logs READ logs NOTIFY logsChanged)
    Q_PROPERTY(QString logText READ logText NOTIFY logsChanged)
    Q_PROPERTY(bool precheckVisible READ precheckVisible NOTIFY precheckChanged)
    Q_PROPERTY(bool precheckBlocked READ precheckBlocked NOTIFY precheckChanged)
    Q_PROPERTY(QString precheckBlockReason READ precheckBlockReason NOTIFY precheckChanged)
    Q_PROPERTY(QString precheckExplain READ precheckExplain NOTIFY precheckChanged)
    Q_PROPERTY(QString precheckSummary READ precheckSummary NOTIFY precheckChanged)
    Q_PROPERTY(bool precheckCanDeleteData READ precheckCanDeleteData NOTIFY precheckChanged)
    Q_PROPERTY(bool precheckCanPurgeConfig READ precheckCanPurgeConfig NOTIFY precheckChanged)
    Q_PROPERTY(QString packageStatus READ packageStatus NOTIFY packageChanged)
    Q_PROPERTY(QString helperStatus READ helperStatus NOTIFY packageChanged)

public:
    explicit EnvController(LibvirtService *libvirt, SetupOrchestrator *orchestrator,
                           PackageKitService *packageKit, HelperClient *helper,
                           ShellState *shell, QObject *parent = nullptr);
    ~EnvController() override;

    QVariantList cards() const { return m_cardViews; }
    int cardCount() const { return m_cards.size(); }
    int greenCount() const { return m_greenCount; }
    int yellowCount() const { return m_yellowCount; }
    int redCount() const { return m_redCount; }
    int missingCount() const { return m_missingCount; }
    bool envReady() const { return m_envReady; }
    bool loaded() const { return m_loaded; }
    QString summaryText() const;
    QString badgeText() const;
    QString hostText() const;
    int hostThreads() const { return m_host.threads; }
    double hostMemoryGiB() const { return double(m_host.memTotalKiB) / (1024.0 * 1024.0); }
    QStringList missingTitles() const;
    QString installListText() const;

    bool detecting() const { return m_detecting; }
    bool busy() const;
    bool canInstall() const;
    bool canRepair() const;
    bool canCancel() const;
    bool progressVisible() const { return m_progressVisible; }
    int progressPercent() const { return m_progressPercent; }
    QString progressText() const { return m_progressText; }
    QString stageKey() const { return m_stageKey; }
    QString stageText() const { return m_stageText; }
    QString statusMessage() const { return m_statusMessage; }
    QString noticeText() const { return m_noticeText; }
    QString errorText() const { return m_errorText; }
    QString bannerKind() const { return m_bannerKind; }
    QString bannerText() const { return m_bannerText; }
    bool bannerVisible() const { return !m_bannerKind.isEmpty(); }
    QStringList logs() const { return m_logs; }
    QString logText() const { return m_logs.join(QLatin1Char('\n')); }

    bool precheckVisible() const { return m_precheckVisible; }
    bool precheckBlocked() const { return m_precheckBlocked; }
    QString precheckBlockReason() const { return m_precheckBlockReason; }
    QString precheckExplain() const { return m_precheckExplain; }
    QString precheckSummary() const { return m_precheckSummary; }
    bool precheckCanDeleteData() const { return m_precheckCanDeleteData; }
    bool precheckCanPurgeConfig() const { return m_precheckCanPurgeConfig; }
    QString packageStatus() const { return m_packageStatus; }
    QString helperStatus() const { return m_helperStatus; }

    // 测试/嵌入注入：本地检测结果覆盖（refresh() 直接应用，不跑后台探测）。
    void setLocalOverride(const QVector<env::CardResult> &cards,
                          const env::HostInfo &host = env::HostInfo());
    void clearLocalOverride();
    // 测试注入 libvirt 三卡（等价于由 snapshotReady/connectionChanged 推导）。
    void applyLibvirtCards(const QVector<env::CardResult> &cards);

    // ---- QML 可调用命令 ----
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void install();
    Q_INVOKABLE void repair();
    Q_INVOKABLE void repairPackages();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void resume();
    Q_INVOKABLE void runCardAction(int index);
    Q_INVOKABLE void requestUninstall();
    Q_INVOKABLE void dismissUninstall();
    Q_INVOKABLE void dismissBanner();
    Q_INVOKABLE QString confirmUninstall(bool deleteData, bool purgeConfig);

signals:
    void cardsChanged();
    void busyChanged();
    void progressChanged();
    void stageChanged();
    void statusChanged();
    void bannerChanged();
    void logsChanged();
    void precheckChanged();
    void packageChanged();
    void actionDispatched(const QString &action, const QVariantList &args);
    void actionRejected(const QString &message);

private slots:
    // LibvirtService
    void onLibvirtSnapshot(const libvirtdata::Snapshot &snapshot);
    void onLibvirtConnection(bool connected, const QString &message);
    // SetupOrchestrator（安装/修复/卸载/续装）
    void onStageChanged(setup::Stage stage, const QString &text);
    void onProgressChanged(int percentage, const QString &packageName);
    void onErrorOccurred(const QString &message);
    void onRebootRequired();
    void onReloginRequired();
    void onCompleted();
    void onSetupNotice(const QString &text);
    void onStateChanged();
    void onRepairStarted(int totalSteps);
    void onRepairProgress(int index, int totalSteps, const QString &text);
    void onRepairFinished(bool ok, const QString &summary, const QStringList &notes);
    void onUninstallPrecheckReady(repair::UninstallPrecheck precheck);
    void onUninstallStarted(int totalSteps);
    void onUninstallProgress(int index, int totalSteps, const QString &text);
    void onUninstallFinished(bool ok, const QString &summary, const QStringList &notes);
    // PackageKitService（5 信号）
    void onPkProgress(const PackageKitService::Progress &progress);
    void onPkPackage(const QString &packageId, uint info);
    void onPkDetails(const QString &packageId, uint size);
    void onPkFinished(PackageKitService::Exit exit, const QString &detail);
    void onPkError(uint errorCode, const QString &message);
    // HelperClient
    void onHelperFinished(HelperClient::Result result, const QString &output,
                          const QString &error);
    void onDetectFinished();

private:
    struct DetectOut {
        QVector<env::CardResult> cards;
        env::HostInfo host;
    };
    enum class Op { Idle, Install, Repair, RepairPackages, Uninstall };

    void rebuildMerged();
    void applyLocalResult(const QVector<env::CardResult> &local, const env::HostInfo &host);
    void updateShell();
    void refreshLibvirtCards();
    void setBanner(const QString &kind, const QString &text);
    void clearBanner();
    void appendLog(const QString &line);
    void setStatus(const QString &message, const QString &error = QString(),
                   const QString &notice = QString());
    QString reject(const QString &message);
    bool startOperation(const QString &action, const QVariantList &args);

    static QVector<env::CardResult> deriveLibvirtCards(bool connected, bool hasSnapshot,
                                                       const libvirtdata::Snapshot &snapshot,
                                                       const QString &connectionMessage);
    static QString cardKey(env::Card card);
    static QString stateKey(env::State state);
    static QString guidanceKey(env::Guidance guidance);

    LibvirtService *m_libvirt = nullptr;
    SetupOrchestrator *m_orchestrator = nullptr;
    PackageKitService *m_packageKit = nullptr;
    HelperClient *m_helper = nullptr;
    ShellState *m_shell = nullptr;

    QFutureWatcher<DetectOut> *m_watcher = nullptr;
    bool m_detecting = false;
    bool m_loaded = false;
    bool m_ready = true;
    bool m_hasLocalOverride = false;
    QVector<env::CardResult> m_overrideCards;
    env::HostInfo m_overrideHost;
    QVector<env::CardResult> m_localCards;
    QVector<env::CardResult> m_libvirtCards;
    env::HostInfo m_host;
    bool m_connected = false;
    bool m_hasSnapshot = false;
    libvirtdata::Snapshot m_snapshot;
    QString m_connectionMessage;

    // 合并后的九卡展示缓存与计数
    QVector<env::CardResult> m_cards;
    QVariantList m_cardViews;
    int m_greenCount = 0;
    int m_yellowCount = 0;
    int m_redCount = 0;
    int m_missingCount = 0;
    bool m_envReady = true;

    Op m_op = Op::Idle;
    setup::Stage m_stage = setup::Stage::S0_NotInstalled;
    QString m_stageKey;
    QString m_stageText;
    int m_progressPercent = 0;
    bool m_progressVisible = false;
    QString m_progressText;
    QString m_statusMessage;
    QString m_noticeText;
    QString m_errorText;

    QString m_bannerKind;
    QString m_bannerText;
    QStringList m_logs;

    repair::UninstallPrecheck m_precheck;
    bool m_precheckVisible = false;
    bool m_precheckBlocked = false;
    QString m_precheckBlockReason;
    QString m_precheckExplain;
    QString m_precheckSummary;
    bool m_precheckCanDeleteData = false;
    bool m_precheckCanPurgeConfig = false;

    QString m_packageStatus;
    QString m_helperStatus;
};

#endif // KVM_ASSISTANT_VIEW_ENVCONTROLLER_H
