#include "base/envmanagerlogic.h"

namespace envmgr {

QString cardTitle(env::Card card)
{
    switch (card) {
    case env::Card::CpuVirt:     return QStringLiteral("CPU 虚拟化");
    case env::Card::KvmModule:   return QStringLiteral("KVM 内核模块");
    case env::Card::DevKvm:      return QStringLiteral("/dev/kvm 设备");
    case env::Card::Packages:    return QStringLiteral("组件包");
    case env::Card::Libvirtd:    return QStringLiteral("libvirtd 服务");
    case env::Card::Groups:      return QStringLiteral("用户组权限");
    case env::Card::DefaultNet:  return QStringLiteral("default 网络");
    case env::Card::DefaultPool: return QStringLiteral("default 存储池");
    case env::Card::Win11Ready:  return QStringLiteral("Win11 就绪度");
    }
    return QString();
}

QString stateText(env::State state)
{
    switch (state) {
    case env::State::Green:  return QStringLiteral("正常");
    case env::State::Yellow: return QStringLiteral("注意");
    case env::State::Red:    return QStringLiteral("需处理");
    }
    return QString();
}

QString stateColor(env::State state)
{
    // 与 deepin 状态色接近，且不依赖主题调色板，离屏单测下也稳定。
    switch (state) {
    case env::State::Green:  return QStringLiteral("#2ca53f");
    case env::State::Yellow: return QStringLiteral("#e6a23c");
    case env::State::Red:    return QStringLiteral("#c43e3e");
    }
    return QString();
}

QString passDetail(env::Card card)
{
    switch (card) {
    case env::Card::CpuVirt:     return QStringLiteral("硬件虚拟化已启用");
    case env::Card::KvmModule:   return QStringLiteral("kvm 模块已加载");
    case env::Card::DevKvm:      return QStringLiteral("/dev/kvm 可读写");
    case env::Card::Packages:    return QStringLiteral("所需组件均已安装");
    case env::Card::Libvirtd:    return QStringLiteral("服务正在运行");
    case env::Card::Groups:      return QStringLiteral("当前用户已在 libvirt 组");
    case env::Card::DefaultNet:  return QStringLiteral("NAT 网络已激活");
    case env::Card::DefaultPool: return QStringLiteral("存储池已激活");
    case env::Card::Win11Ready:  return QStringLiteral("OVMF 与 vTPM 已就绪");
    }
    return QString();
}

QString guidanceText(env::Guidance guidance)
{
    switch (guidance) {
    case env::Guidance::None:
        return QString();
    case env::Guidance::BiosEnable:
        return QStringLiteral("需在 BIOS/UEFI 中开启 CPU 虚拟化（VT-x / AMD-V），本应用无法代改。");
    case env::Guidance::TcgOnly:
        return QStringLiteral("当前无硬件虚拟化，虚拟机只能以 TCG 软件模拟运行，性能明显下降。");
    case env::Guidance::ReloadModule:
        return QStringLiteral("KVM 内核模块未加载：可尝试重载 kvm 模块，或重启后再检测。");
    case env::Guidance::PassthroughOrNested:
        // F1：节点缺失 ≠ 加组权限问题，不得给出加组引导。
        return QStringLiteral("虚拟化能力存在但 /dev/kvm 不存在：请确认虚拟化设备已透传，"
                              "或宿主机已开启嵌套虚拟化；这不是用户组权限问题。");
    case env::Guidance::AddGroups:
        return QStringLiteral("当前用户不在 libvirt/kvm 组：加入后需注销重新登录才能生效。");
    case env::Guidance::Relogin:
        return QStringLiteral("权限已写入，但当前会话尚未生效：请注销并重新登录。");
    case env::Guidance::InstallPackages:
        return QStringLiteral("缺少 KVM 组件包：可用一键安装补齐。");
    case env::Guidance::RepairPackages:
        return QStringLiteral("软件包处于半配置状态：需修复包系统后再继续。");
    case env::Guidance::StartService:
        return QStringLiteral("libvirtd 不可连接：可尝试启动服务；仍失败请查看服务日志。");
    case env::Guidance::DefineNet:
        return QStringLiteral("default 网络缺失或未激活：可自动定义、启动并设为自启。");
    case env::Guidance::DefinePool:
        return QStringLiteral("default 存储池缺失或未激活：可自动定义、启动并设为自启。");
    case env::Guidance::InstallOvmfSwtpm:
        return QStringLiteral("缺少 ovmf / swtpm：补齐后可创建 Win11 虚拟机。");
    }
    return QString();
}

QString actionLabel(env::Guidance guidance)
{
    switch (guidance) {
    case env::Guidance::InstallPackages:   return QStringLiteral("一键安装");
    case env::Guidance::RepairPackages:    return QStringLiteral("修复软件包");
    case env::Guidance::AddGroups:         return QStringLiteral("加入用户组");
    case env::Guidance::Relogin:           return QStringLiteral("重新登录");
    case env::Guidance::StartService:      return QStringLiteral("启动服务");
    case env::Guidance::DefineNet:
    case env::Guidance::DefinePool:        return QStringLiteral("自动补齐");
    case env::Guidance::InstallOvmfSwtpm:  return QStringLiteral("安装 Win11 组件");
    case env::Guidance::None:
    case env::Guidance::BiosEnable:
    case env::Guidance::TcgOnly:
    case env::Guidance::ReloadModule:
    case env::Guidance::PassthroughOrNested:
        break;
    }
    return QString();
}

QVector<CardView> buildViews(const QVector<env::CardResult> &cards, bool actionsEnabled)
{
    QVector<CardView> views;
    views.reserve(cards.size());
    for (const env::CardResult &result : cards) {
        CardView view;
        view.card = result.card;
        view.state = result.state;
        view.title = cardTitle(result.card);
        view.stateText = stateText(result.state);
        view.detail = result.detail;
        view.guidance = guidanceText(result.guidance);
        view.actionLabel = actionLabel(result.guidance);
        view.actionEnabled = actionsEnabled && !view.actionLabel.isEmpty()
                             && result.state != env::State::Green;
        views << view;
    }
    return views;
}

QString summaryText(const QVector<env::CardResult> &cards)
{
    if (cards.isEmpty())
        return QStringLiteral("尚未检测");
    int green = 0;
    int yellow = 0;
    int red = 0;
    for (const env::CardResult &card : cards) {
        switch (card.state) {
        case env::State::Green:  ++green;  break;
        case env::State::Yellow: ++yellow; break;
        case env::State::Red:    ++red;    break;
        }
    }
    if (yellow == 0 && red == 0)
        return QStringLiteral("九项检测全部正常");
    return QStringLiteral("九项检测：正常 %1 · 注意 %2 · 需处理 %3")
        .arg(green).arg(yellow).arg(red);
}

QString hostText(const env::HostInfo &info)
{
    QStringList parts;
    if (info.threads > 0)
        parts << QStringLiteral("CPU %1 线程").arg(info.threads);
    if (info.memTotalKiB > 0)
        parts << QStringLiteral("内存 %1 GiB")
                     .arg(QString::number(double(info.memTotalKiB) / (1024.0 * 1024.0), 'f', 1));
    if (parts.isEmpty())
        return QStringLiteral("宿主资源未知");
    return parts.join(QStringLiteral(" · "));
}

QString poolText(const env::PoolSpace &pool)
{
    return QStringLiteral("%1：可用 %2 GiB")
        .arg(pool.name.isEmpty() ? QStringLiteral("(未命名)") : pool.name,
             QString::number(double(pool.availableBytes) / (1024.0 * 1024.0 * 1024.0), 'f', 1));
}

} // namespace envmgr
