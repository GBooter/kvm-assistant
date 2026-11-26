#ifndef ENVMANAGERPAGE_H
#define ENVMANAGERPAGE_H

// M1-⑦a 环境管家只读仪表盘：九卡实时状态 + 宿主资源 + 手动刷新。
// M1-⑦b：本地六项在 QtConcurrent 线程池检测；libvirt 三项在主线程由
// LibvirtService 快照构造（libvirt 默认事件实现在非主线程会卡死，见 M2-B2）。
// 安装/修复/卸载入口在 ⑦a 只展示为禁用态，实际编排随 ⑦b~⑦d 接入。

#include "base/envdetector.h"
#include "base/libvirttypes.h"

#include <QFutureWatcher>
#include <QVector>
#include <QWidget>

class QLabel;
class QProgressBar;
class QPushButton;
class QFrame;
class AppConfig;
class LibvirtService;
class SetupOrchestrator;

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

    // 立即发起一次检测；已有检测在跑时忽略。
    void refresh();

protected:
    void showEvent(QShowEvent *event) override;

private:
    struct DetectResult {
        QVector<env::CardResult> cards;
        env::HostInfo host;
    };

    struct CardUi {
        QFrame *frame = nullptr;
        QLabel *title = nullptr;
        QLabel *state = nullptr;
        QLabel *detail = nullptr;
        QLabel *guidance = nullptr;
    };

    void applyResult(const DetectResult &result);
    void updateLibvirtCards();
    void applyMerged();
    void setBusy(bool busy);
    void updateStageText(const QString &text, bool error = false);
    void updateResumeBanner();

    QVector<CardUi> m_cards;
    QFrame *m_banner = nullptr;
    QLabel *m_bannerText = nullptr;
    QPushButton *m_resumeButton = nullptr;
    AppConfig *m_appConfig = nullptr;
    // 已请求续装（等待/执行中）：期间即使阶段信号到达也不再显示横幅。
    bool m_resumePending = false;
    QLabel *m_summary = nullptr;
    QLabel *m_host = nullptr;
    QLabel *m_updated = nullptr;
    QLabel *m_stage = nullptr;
    QProgressBar *m_progress = nullptr;
    QPushButton *m_refresh = nullptr;
    QPushButton *m_install = nullptr;
    QPushButton *m_repair = nullptr;
    QPushButton *m_uninstall = nullptr;
    QPushButton *m_cancel = nullptr;
    SetupOrchestrator *m_orchestrator = nullptr;
    LibvirtService *m_libvirt = nullptr;
    QFutureWatcher<DetectResult> *m_watcher = nullptr;
    qint64 m_lastDetectMs = 0;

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
