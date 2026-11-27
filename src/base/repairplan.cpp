#include "repairplan.h"

#include <QSet>

#include <algorithm>

namespace repair {

namespace {

// 依赖序：缺包先装 → 包系统修复 → 起服务 → 加组 → 补网络 → 补池。
int actionRank(Action action)
{
    switch (action) {
    case Action::InstallPackages:     return 0;
    case Action::RepairPackages:      return 1;
    case Action::StartService:        return 2;
    case Action::AddGroups:           return 3;
    case Action::DefineNetwork:       return 4;
    case Action::DefinePool:          return 5;
    case Action::Relogin:
    case Action::BiosGuidance:
    case Action::PassthroughGuidance:
    case Action::ManualOnly:
        return 6;
    }
    return 6;
}

} // namespace

QString actionName(Action action)
{
    switch (action) {
    case Action::InstallPackages:     return QStringLiteral("install-packages");
    case Action::RepairPackages:      return QStringLiteral("repair-packages");
    case Action::AddGroups:           return QStringLiteral("add-groups");
    case Action::Relogin:             return QStringLiteral("relogin");
    case Action::StartService:        return QStringLiteral("start-service");
    case Action::DefineNetwork:       return QStringLiteral("define-network");
    case Action::DefinePool:          return QStringLiteral("define-pool");
    case Action::BiosGuidance:        return QStringLiteral("bios-guidance");
    case Action::PassthroughGuidance: return QStringLiteral("passthrough-guidance");
    case Action::ManualOnly:          return QStringLiteral("manual-only");
    }
    return QString();
}

QString actionTitle(Action action)
{
    switch (action) {
    case Action::InstallPackages:     return QStringLiteral("安装缺失的 KVM 组件");
    case Action::RepairPackages:      return QStringLiteral("修复包系统状态");
    case Action::AddGroups:           return QStringLiteral("加入 libvirt/kvm 用户组");
    case Action::Relogin:             return QStringLiteral("注销并重新登录以生效权限");
    case Action::StartService:        return QStringLiteral("启动 libvirtd 服务");
    case Action::DefineNetwork:       return QStringLiteral("补齐 default 虚拟网络");
    case Action::DefinePool:          return QStringLiteral("补齐 default 存储池");
    case Action::BiosGuidance:        return QStringLiteral("在 BIOS/UEFI 开启 CPU 虚拟化");
    case Action::PassthroughGuidance: return QStringLiteral("配置内核透传/嵌套或更换宿主");
    case Action::ManualOnly:          return QStringLiteral("按卡片提示手动处理");
    }
    return QString();
}

RepairStep planForCard(const env::CardResult &card)
{
    RepairStep step;
    step.card = card.card;
    // 绿卡无需修复（调用方一般不传入，但这里防御性返回 ManualOnly/automatable=false）。
    if (card.state == env::State::Green) {
        step.action = Action::ManualOnly;
        step.automatable = false;
        return step;
    }

    // 以 Guidance 为主键映射，避免依赖 detail 文案。
    switch (card.guidance) {
    case env::Guidance::InstallPackages:
        step.action = Action::InstallPackages; step.automatable = true; break;
    case env::Guidance::RepairPackages:
        step.action = Action::RepairPackages; step.automatable = true; break;
    case env::Guidance::AddGroups:
        // F1 两态区分：/dev/kvm 节点缺失时 guidance 是 PassthroughOrNested，不会落到这里；
        // 这里的 AddGroups 是「组件/通用组」场景，复用 S3 加组。
        step.action = Action::AddGroups; step.automatable = true; break;
    case env::Guidance::Relogin:
        step.action = Action::Relogin; step.automatable = false; break;
    case env::Guidance::StartService:
        step.action = Action::StartService; step.automatable = true; break;
    case env::Guidance::DefineNet:
        step.action = Action::DefineNetwork; step.automatable = true; break;
    case env::Guidance::DefinePool:
        step.action = Action::DefinePool; step.automatable = true; break;
    case env::Guidance::BiosEnable:
    case env::Guidance::TcgOnly:
        step.action = Action::BiosGuidance; step.automatable = false; break;
    case env::Guidance::PassthroughOrNested:
        step.action = Action::PassthroughGuidance; step.automatable = false; break;
    case env::Guidance::InstallOvmfSwtpm:
        step.action = Action::InstallPackages; step.automatable = true; break;
    case env::Guidance::ReloadModule:
        step.action = Action::ManualOnly; step.automatable = false; break;
    case env::Guidance::None:
    default:
        step.action = Action::ManualOnly; step.automatable = false; break;
    }
    return step;
}

QVector<RepairStep> buildPlan(const QVector<env::CardResult> &cards)
{
    QVector<RepairStep> plan;
    for (const env::CardResult &card : cards) {
        if (card.state == env::State::Green)
            continue;   // 绿卡跳过
        plan << planForCard(card);
    }
    return plan;
}

QVector<RepairStep> orderPlan(const QVector<RepairStep> &plan)
{
    QVector<RepairStep> automatic;
    QVector<RepairStep> manual;
    QSet<int> seen;
    for (const RepairStep &step : plan) {
        if (!step.automatable) {
            manual << step;
            continue;
        }
        if (seen.contains(int(step.action)))
            continue;   // 同一动作只执行一次（如组件包 + Win11 组件都需装包）
        seen.insert(int(step.action));
        automatic << step;
    }
    std::stable_sort(automatic.begin(), automatic.end(),
                     [](const RepairStep &a, const RepairStep &b) {
                         return actionRank(a.action) < actionRank(b.action);
                     });
    automatic += manual;
    return automatic;
}

QString repairSystemText(bool verified)
{
    // M1-⑩：V1 实测 RepairSystem 可将 dpkg 半配置修复为已安装，通过后展示完成文案。
    if (verified)
        return QStringLiteral("已自动修复包系统状态。");
    return QStringLiteral("自动修复未获验证。请打开终端执行 sudo dpkg --configure -a 后重试。");
}

UnloadDecision decideUnload(const ConsumerCheck &check)
{
    UnloadDecision d;
    const bool hasConsumer = check.virtManagerInstalled || check.activeNonSelfConnections > 0;
    if (hasConsumer) {
        d.removePackages = false;
        d.disableService = false;
        d.removeGroups = false;
        d.explain = QStringLiteral("检测到 virt-manager 等其他消费者或活跃连接，"
                                   "已保留 libvirt/qemu 组件、libvirtd 服务与组权限。");
    } else {
        d.removePackages = true;
        d.disableService = true;
        d.removeGroups = true;
        d.explain = QStringLiteral("未检测到其他消费者，可移除组件、停用 libvirtd 并移除 libvirt/kvm 组成员。");
    }
    return d;
}

QString uninstallActionTitle(UninstallAction action)
{
    switch (action) {
    case UninstallAction::DeleteVolumes:     return QStringLiteral("删除 default 池内卷");
    case UninstallAction::StopService:       return QStringLiteral("停止 libvirtd 服务");
    case UninstallAction::DisableService:    return QStringLiteral("禁用 libvirtd 开机自启");
    case UninstallAction::RemoveGroupLibvirt: return QStringLiteral("移除 libvirt 用户组");
    case UninstallAction::RemoveGroupKvm:    return QStringLiteral("移除 kvm 用户组");
    case UninstallAction::RemovePackages:    return QStringLiteral("卸载 KVM 组件");
    case UninstallAction::PurgeConfig:       return QStringLiteral("清除 libvirt 配置（/etc/libvirt）");
    }
    return QString();
}

QVector<UninstallAction> uninstallSteps(const UnloadDecision &decision,
                                        const UninstallOptions &options)
{
    QVector<UninstallAction> steps;
    // 删卷必须最先：此时 libvirt 仍可用；且只针对 default 池。
    // 有消费者时连数据也不动（否则可能删掉 virt-manager 管理等 VM 的磁盘）。
    if (options.deleteData && decision.removePackages)
        steps << UninstallAction::DeleteVolumes;

    // 有消费者时不停止服务、不移组、不卸包，避免连带废掉 virt-manager。
    if (decision.removePackages) {
        steps << UninstallAction::StopService;
        if (decision.disableService)
            steps << UninstallAction::DisableService;
        if (decision.removeGroups) {
            steps << UninstallAction::RemoveGroupLibvirt;
            steps << UninstallAction::RemoveGroupKvm;
        }
        steps << UninstallAction::RemovePackages;
        if (options.purgeConfig)
            steps << UninstallAction::PurgeConfig;
    }
    return steps;
}

} // namespace repair
