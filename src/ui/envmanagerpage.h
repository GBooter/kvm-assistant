#ifndef ENVMANAGERPAGE_H
#define ENVMANAGERPAGE_H

// M1-⑦a 环境管家只读仪表盘：九卡实时状态 + 宿主资源 + 手动刷新。
// M1-⑦b：本地六项在 QtConcurrent 线程池检测；libvirt 三项在主线程由
// LibvirtService 快照构造（libvirt 默认事件实现在非主线程会卡死，见 M2-B2）。
// 安装/修复/卸载入口在 ⑦a 只展示为禁用态，实际编排随 ⑦b~⑦d 接入。

#include "base/envdetector.h"
#include "base/libvirttypes.h"
#include "base/versioninfo.h"

#include <QFutureWatcher>
#include <QMap>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QLabel;
class QProgressBar;
class QPushButton;
class QFrame;
class ElideLabel;
class AppConfig;
class LibvirtService;
class SetupOrchestrator;
class PackageKitService;
class HelperClient;

class EnvManagerPage : public QWidget
{
    Q_OBJECT

public:
    explicit EnvManagerPage(LibvirtService *libvirt = nullptr, QWidget *parent = nullptr);
    ~EnvManagerPage() override;

    // 注入编排器后启用一键安装入口；为空时保持只读（⑦a 行为）。
    void setOrchestrator(SetupOrchestrator *orchestrator);

    // 为空时保持旧行为（启动自动续装）。
    void setAppConfig(AppConfig *config) { m_appConfig = config; }

    // M1-⑨：注入包管理器与 helper 后可「检查升级 / 升级 KVM 组件」；为空时仅显示版本。
    void setPackageKit(PackageKitService *packageKit);
    void setHelper(HelperClient *helper);

    // 立即发起一次检测；已有检测在跑时忽略。
    void refresh();

protected:
    void showEvent(QShowEvent *event) override;

private:
    struct DetectResult {
        QVector<env::CardResult> cards;
        env::HostInfo host;
        QMap<QString, QString> installed;
    };

    struct CardUi {
        QFrame *frame = nullptr;
        QLabel *icon = nullptr;     // 26px 圆底状态图标（✓ / !）
        QLabel *title = nullptr;
        QLabel *state = nullptr;    // 右上角状态徽章（正常 / 待处理 / 异常）
        ElideLabel *detail = nullptr;   // 一句结论（单行省略）
        ElideLabel *guidance = nullptr; // 仅异常项出现的处理指引（单行省略）
    };

    void applyResult(const DetectResult &result);
    void updateLibvirtCards();
    void applyMerged();
    void setBusy(bool busy);
    void updateStageText(const QString &text, bool error = false);
    void updateResumeBanner();
    // 行动横幅：续装 / 重登两种模式互斥，重登时给三步指引 + 自证入口。
    enum class BannerMode { None, Resume, Relogin };
    void applyBanner(BannerMode mode, const QString &text = QString());
    // 危险操作色随 DTK 主题切换（亮/暗各取已实测达标的令牌）。
    void applyDangerStyle();
    // 页面级语义色（结论条 / 分组标签 / 九块整块染色）随主题重建。
    void applyPageStyle();

    // ---- M1-⑨ 版本检测与升级 ----
    enum class UpgradePhase { Idle, Checking, Upgrading };
    void checkUpgrades();
    void runAptCheck();
    void showUpgradeDialog();
    void startUpgrade();
    // M1-⑯：升级事务前 best-effort 预取；预取结束后由此发起 UpdatePackages（或 apt 兜底）。
    void beginUpgradeTransaction();
    bool fallbackAptUpgrade(const QString &reason);
    void finishCheckWithMessage(const QString &text);
    void finishUpgrade(bool ok, const QString &detail);
    // M1-⑬：授权取消/拒绝不是失败，走中性「已取消」收尾（不弹错误框）。
    void finishUpgradeCancelled();
    void resetUpgradeUi();
    // M1-⑭：镜像源探测/切换对话框。
    void showMirrorDialog();

    QVector<CardUi> m_cards;
    QFrame *m_banner = nullptr;
    QLabel *m_bannerText = nullptr;
    QPushButton *m_resumeButton = nullptr;
    QPushButton *m_recheckReloginButton = nullptr;   // 我已重启，重新检测
    QPushButton *m_showSessionGroupsButton = nullptr; // 查看当前会话组
    BannerMode m_bannerMode = BannerMode::None;      // 当前横幅模式，避免两种提示互相覆盖
    AppConfig *m_appConfig = nullptr;
    // 已请求续装（等待/执行中）：期间即使阶段信号到达也不再显示横幅。
    bool m_resumePending = false;
    QLabel *m_summary = nullptr;
    QLabel *m_tally = nullptr;        // 结论条里的「正常 N · 注意 N · 需处理 N」
    QLabel *m_verdictIcon = nullptr;
    QVector<QLabel *> m_groupCount;   // 每组「通过数 / 3」计数
    ElideLabel *m_host = nullptr;
    ElideLabel *m_versions = nullptr;
    QLabel *m_updated = nullptr;
    QLabel *m_stage = nullptr;
    QProgressBar *m_progress = nullptr;
    QPushButton *m_refresh = nullptr;
    QPushButton *m_install = nullptr;
    QPushButton *m_repair = nullptr;
    QPushButton *m_repairPackages = nullptr;
    QPushButton *m_uninstall = nullptr;
    QPushButton *m_upgradeCheck = nullptr;
    QPushButton *m_mirror = nullptr;
    QPushButton *m_cancel = nullptr;
    SetupOrchestrator *m_orchestrator = nullptr;
    LibvirtService *m_libvirt = nullptr;
    PackageKitService *m_packageKit = nullptr;
    HelperClient *m_helper = nullptr;
    QFutureWatcher<DetectResult> *m_watcher = nullptr;
    QFutureWatcher<QVector<versioninfo::UpdateItem>> *m_aptWatcher = nullptr;
    qint64 m_lastDetectMs = 0;

    // 版本/升级状态：信号回调按 phase 门控，避免与编排器共用 PackageKit 时串扰。
    UpgradePhase m_upgradePhase = UpgradePhase::Idle;
    bool m_checkViaApt = false;
    bool m_aptRunning = false;
    bool m_upgradeViaHelper = false;
    bool m_upgradePrefetching = false;   // 已发起 apt-prefetch，等待 helper 完成后开事务
    QStringList m_prefetchedUpgradePackages;   // 已尝试预取的包批，避免重复
    QMap<QString, QString> m_installed;
    QStringList m_updateIds;
    QMap<QString, quint64> m_updateSizes;
    QVector<versioninfo::UpdateItem> m_updates;

    // 本地检测结果（后台线程产出）与 libvirt 三卡（主线程由服务快照构造）分开缓存。
    QVector<env::CardResult> m_localCards;
    env::HostInfo m_hostLocal;
    bool m_haveLocal = false;

    QVector<env::CardResult> m_libvirtCards;
    libvirtdata::Snapshot m_snapshot;
    bool m_haveSnapshot = false;
    bool m_connected = false;
    QString m_connMessage;
};

#endif // ENVMANAGERPAGE_H
