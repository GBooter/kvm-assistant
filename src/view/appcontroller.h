#ifndef KVM_ASSISTANT_VIEW_APPCONTROLLER_H
#define KVM_ASSISTANT_VIEW_APPCONTROLLER_H

// 2.0.0 P1：应用协调控制器。持有 ShellState，连接 QML 命令到 base 逻辑。
// 电源动作（Q1 九项）在此闭环到 LibvirtService 现有方法；其余导航/工具请求
// 先做状态更新与日志，P2/P3 逐步接入具体页面 Controller。

#include <QObject>
#include <QString>

#include "shellstate.h"

class AppConfig;
class LibvirtService;

class AppController : public QObject
{
    Q_OBJECT
public:
    explicit AppController(ShellState *shell, AppConfig *config,
                           LibvirtService *libvirt, QObject *parent = nullptr);

private slots:
    void onPowerAction(const QString &actionId, const QString &domain);

private:
    ShellState *m_shell = nullptr;
    AppConfig *m_config = nullptr;
    LibvirtService *m_libvirt = nullptr;
};

#endif // KVM_ASSISTANT_VIEW_APPCONTROLLER_H
