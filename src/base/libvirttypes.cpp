#include "libvirttypes.h"

namespace libvirtdata {

vmstate::PowerState stateFromLibvirt(int state)
{
    switch (state) {
    case 1:   // VIR_DOMAIN_RUNNING
    case 2:   // VIR_DOMAIN_BLOCKED
        return vmstate::PowerState::Running;
    case 3:   // VIR_DOMAIN_PAUSED
        return vmstate::PowerState::Paused;
    case 4:   // VIR_DOMAIN_SHUTDOWN
    case 5:   // VIR_DOMAIN_SHUTOFF
        return vmstate::PowerState::Shutoff;
    case 6:   // VIR_DOMAIN_CRASHED
        return vmstate::PowerState::Crashed;
    case 7:   // VIR_DOMAIN_PMSUSPENDED
        return vmstate::PowerState::Pmsuspended;
    case 0:   // VIR_DOMAIN_NOSTATE
    default:
        return vmstate::PowerState::Unknown;
    }
}

ConnectionProblem classifyOpenError(const QString &message)
{
    const QString lower = message.toLower();
    if (lower.isEmpty())
        return ConnectionProblem::Unknown;

    if (lower.contains(QStringLiteral("no connection driver"))
        || lower.contains(QStringLiteral("unsupported"))
        || lower.contains(QStringLiteral("invalid uri"))) {
        return ConnectionProblem::UriUnsupported;
    }
    if (lower.contains(QStringLiteral("permission denied"))
        || lower.contains(QStringLiteral("authentication"))
        || lower.contains(QStringLiteral("not authorized"))
        || lower.contains(QStringLiteral("access denied"))
        || lower.contains(QStringLiteral("polkit"))) {
        return ConnectionProblem::PermissionDenied;
    }
    if (lower.contains(QStringLiteral("failed to connect socket"))
        || lower.contains(QStringLiteral("connection refused"))
        || lower.contains(QStringLiteral("no such file or directory"))
        || lower.contains(QStringLiteral("is the daemon running"))
        || lower.contains(QStringLiteral("failed to connect to the hypervisor"))
        || lower.contains(QStringLiteral("cannot recv data"))) {
        return ConnectionProblem::ServiceUnavailable;
    }
    return ConnectionProblem::Unknown;
}

QString connectionMessage(ConnectionProblem problem, const QString &detail)
{
    switch (problem) {
    case ConnectionProblem::None:
        return QString();
    case ConnectionProblem::UriUnsupported:
        return QStringLiteral("libvirt 连接地址不受支持，请检查 qemu:///system");
    case ConnectionProblem::ServiceUnavailable:
        return QStringLiteral("libvirtd 未运行或不可连接，请启动服务后重试");
    case ConnectionProblem::PermissionDenied:
        return QStringLiteral("当前用户无权限连接 libvirt，请确认已加入 libvirt/kvm 组");
    case ConnectionProblem::Unknown:
    default:
        return detail.isEmpty() ? QStringLiteral("连接 libvirt 失败") : detail;
    }
}

} // namespace libvirtdata
