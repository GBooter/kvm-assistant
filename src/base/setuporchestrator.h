#ifndef SETUPORCHESTRATOR_H
#define SETUPORCHESTRATOR_H

// M1-⑦b 一键安装编排：PackageKit 装包 → 重启判定 → helper 加组 → 重登 → default 网络/池 → 完成。
// 副作用由三个既有服务执行；本类只负责串阶段、持久化状态与对外发信号。
// 约束：绝不自动重启/注销；授权最多两次（装包一次、helper 一次，pkexec 自身缓存）。

#include "base/envdetector.h"
#include "base/repairplan.h"
#include "base/setupstate.h"

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

class HelperClient;
class LibvirtService;
class PackageKitService;

class SetupOrchestrator : public QObject
{
    Q_OBJECT

public:
    SetupOrchestrator(PackageKitService *packageKit, HelperClient *helper,
                      LibvirtService *libvirt, const QString &stateDir,
                      QObject *parent = nullptr);
    ~SetupOrchestrator() override;

    setup::SetupState state() const { return m_state; }
    bool busy() const;
    // 仅表示当前确有操作在执行（不含“处于 S1/S3/S5 阶段”这类持久状态），
    // 用于「继续安装」横幅判断，避免重启后停在 S5 时永远不显示。
    bool inProgress() const;
    QString lastError() const { return m_state.lastError; }

    // 用户点击“一键安装”。已在进行中时忽略。
    void beginInstall();
    // 用户点击“一键修复”：检测 → 计划 → 逐项执行（不自动重启/注销）。
    void beginRepair();
    // M1-⑩：单独修复包系统状态（已验证 RepairSystem 可用），不重跑全量检测。
    void beginRepairPackages();
    // ⑦d：预检（运行域/消费者/default 卷）与执行。
    void requestUninstallPrecheck();
    void beginUninstall(const repair::UninstallOptions &options);
    // 启动/重登后继续未完成流程；S0/S6 不动作。
    void resume();
    void cancel();

signals:
    void stageChanged(setup::Stage stage, const QString &text);
    void progressChanged(int percentage, const QString &packageName);
    void errorOccurred(const QString &message);
    void rebootRequired();
    void reloginRequired();
    void completed();
    // 安装/修复成功后的附加说明（如 default 网络因冲突改用备用网段），可选。
    void setupNotice(const QString &text);
    void stateChanged();

    // ---- 一键修复 ----
    void repairStarted(int totalSteps);
    void repairProgress(int index, int totalSteps, const QString &text);
    void repairFinished(bool ok, const QString &summary, const QStringList &notes);

    // ---- 一键卸载 ----
    void uninstallPrecheckReady(repair::UninstallPrecheck precheck);
    void uninstallStarted(int totalSteps);
    void uninstallProgress(int index, int totalSteps, const QString &text);
    void uninstallFinished(bool ok, const QString &summary, const QStringList &notes);

private:
    enum class Phase { Idle, Resolve, Prefetch, Install, Groups, ServiceStart, Configuring,
                       RepairPackages, UninstallHelper, UninstallPackages, AptPackages };
    enum class Pending { None, Install, Resume, Repair, RepairVerify };
    enum class PrecheckStep { None, Packages, Clients, Pools };

    void persist();
    void setStage(setup::Stage stage);
    void startDetect(Pending pending);
    void onDetectFinished();
    void onLibvirtOperationFinished(bool ok, const QString &message);

    void beginResolve();
    // M1-⑯：安装事务前 best-effort 预取 deb；true 表示已发起异步预取（完成后续开事务）。
    bool prefetchPackages(const QStringList &packages);
    void startInstallTransaction();
    void onPackage(const QString &packageId, uint info);
    void onPackageFinished(int exitValue, const QString &detail);
    void afterPackages(bool rebootNeeded);
    void doAddGroups();
    void onHelperFinished(int result, const QString &output, const QString &error);
    void doStartService();
    void doConfigureLibvirt();
    void continueS5();
    void resumeDecide(const QVector<env::CardResult> &cards);

    // ---- 一键修复（⑦c）----
    void prepareRepair(const QVector<env::CardResult> &cards);
    void startRepairStep();
    void finishRepair(bool ok, const QString &message);
    QString repairSummary() const;

    // ---- 一键卸载（⑦d）----
    void continuePrecheck();
    void finishPrecheck();
    void startUninstallStep();
    void finishUninstall(bool ok, const QString &message);
    // PackageKit 不可用时改走 helper apt；每轮只尝试一次。
    bool tryAptFallback(const QString &reason);
    QString uninstallSummary() const;
    // libvirt 三项只能取自服务线程缓存；主线程直接 virConnectOpen 会与 worker 的
    // libvirt 全局锁互锁（实测主线程卡在 futex_wait，窗口不绘制）。
    QVector<env::CardResult> libvirtCardsFromService();

    static env::State cardState(const QVector<env::CardResult> &cards, env::Card card);

    PackageKitService *m_packageKit = nullptr;
    HelperClient *m_helper = nullptr;
    LibvirtService *m_libvirt = nullptr;
    QString m_stateDir;
    QString m_user;

    setup::SetupState m_state;
    Phase m_phase = Phase::Idle;
    Pending m_pending = Pending::None;
    QStringList m_resolvedIds;
    QStringList m_prefetchedPackages;   // 同一会话已尝试预取的包批，避免重复下载
    int m_configStep = 0;   // 0=待补网络 1=待补池
    QString m_configNote;   // 网络/池配置成功后的附加说明（网段冲突等）
    int m_libvirtWaitTries = 0;  // S5 等待服务连接的重试次数（500ms/次，最多 40 次）

    // 修复模式：与安装共用 Phase，但完成回调按 m_repairing 分流。
    bool m_repairing = false;
    QVector<repair::RepairStep> m_repairPlan;
    int m_repairIndex = 0;
    QStringList m_repairNotes;
    // M1-⑩：RepairSystem 事务返回的 detail，仅用于失败时补充说明。
    QString m_repairPkgDetail;

    // 卸载预检与执行
    PrecheckStep m_precheckStep = PrecheckStep::None;
    repair::UninstallPrecheck m_precheck;
    QFutureWatcher<bool> *m_consumerWatch = nullptr;
    bool m_consumerCheckFailed = false;
    bool m_uninstalling = false;
    repair::UninstallOptions m_uninstallOptions;
    repair::UnloadDecision m_unloadDecision;
    QVector<repair::UninstallAction> m_uninstallSteps;
    int m_uninstallIndex = 0;
    QStringList m_uninstallNotes;
    bool m_aptTried = false;        // 本轮是否已尝试 apt 兜底
    bool m_aptInstalling = false;   // 兜底方向：true=安装 false=卸载

    QFutureWatcher<QVector<env::CardResult>> *m_detect = nullptr;
};

#endif // SETUPORCHESTRATOR_H
