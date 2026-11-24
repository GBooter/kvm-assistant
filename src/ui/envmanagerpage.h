#ifndef ENVMANAGERPAGE_H
#define ENVMANAGERPAGE_H

// M1-⑦a 环境管家只读仪表盘：九卡实时状态 + 宿主资源 + 手动刷新。
// 检测在 QtConcurrent 线程池执行（dpkg-query 与 libvirt 探测都不占主线程）；
// 安装/修复/卸载入口在 ⑦a 只展示为禁用态，实际编排随 ⑦b~⑦d 接入。

#include "base/envdetector.h"

#include <QFutureWatcher>
#include <QVector>
#include <QWidget>

class QLabel;
class QPushButton;
class QFrame;

class EnvManagerPage : public QWidget
{
    Q_OBJECT

public:
    explicit EnvManagerPage(QWidget *parent = nullptr);
    ~EnvManagerPage() override;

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
    void setBusy(bool busy);

    QVector<CardUi> m_cards;
    QLabel *m_summary = nullptr;
    QLabel *m_host = nullptr;
    QLabel *m_updated = nullptr;
    QPushButton *m_refresh = nullptr;
    QPushButton *m_install = nullptr;
    QPushButton *m_repair = nullptr;
    QPushButton *m_uninstall = nullptr;
    QFutureWatcher<DetectResult> *m_watcher = nullptr;
    qint64 m_lastDetectMs = 0;
};

#endif // ENVMANAGERPAGE_H
