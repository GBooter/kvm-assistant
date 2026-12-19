#include "appcontroller.h"

#include <QDebug>

#include "base/appconfig.h"
#include "base/libvirtservice.h"

AppController::AppController(ShellState *shell, AppConfig *config,
                             LibvirtService *libvirt, QObject *parent)
    : QObject(parent)
    , m_shell(shell)
    , m_config(config)
    , m_libvirt(libvirt)
{
    connect(m_shell, &ShellState::powerActionInvoked,
            this, &AppController::onPowerAction);
}

void AppController::onPowerAction(const QString &actionId, const QString &domain)
{
    if (domain.isEmpty() || !m_libvirt) {
        qWarning() << "[AppController] power action without selection:" << actionId;
        return;
    }

    // 九项电源动作闭环到 LibvirtService 现有方法（Q1 四端共用门控由 PowerModel 负责）。
    if (actionId == QStringLiteral("start")) {
        m_libvirt->startDomain(domain);
        // autoOpenViewer：开机后自动打开该虚拟机的显示（2.0.0 为工作区 VM 标签内嵌控制台）。
        if (m_config && m_config->autoOpenViewer() && m_shell)
            m_shell->openVmTab(domain);
    } else if (actionId == QStringLiteral("shutdown"))
        m_libvirt->shutdownDomain(domain);
    else if (actionId == QStringLiteral("reboot"))
        m_libvirt->rebootDomain(domain);
    else if (actionId == QStringLiteral("pause"))
        m_libvirt->pauseDomain(domain);
    else if (actionId == QStringLiteral("resume"))
        m_libvirt->resumeDomain(domain);
    else if (actionId == QStringLiteral("forceoff"))
        m_libvirt->forceOffDomain(domain);
    else if (actionId == QStringLiteral("forcereboot"))
        m_libvirt->forceRebootDomain(domain);
    else if (actionId == QStringLiteral("savestate"))
        m_libvirt->saveState(domain);
    else if (actionId == QStringLiteral("restorestate"))
        m_libvirt->restoreState(domain);
    else if (actionId == QStringLiteral("abortstate"))
        m_libvirt->discardSavedState(domain);
    else if (actionId == QStringLiteral("ctrlAltdel"))
        m_libvirt->sendKey(domain, QStringLiteral("ctrl+alt+Delete"));
    else
        qWarning() << "[AppController] unknown power action:" << actionId;
}
