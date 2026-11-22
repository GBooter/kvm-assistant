#include "repairplan.h"

namespace repair {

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

QString repairSystemText(bool verified)
{
    // F4：未实测通过不得宣称一键修复，降级为手动指引。
    if (verified)
        return QStringLiteral("一键修复包系统状态");
    return QStringLiteral("自动修复未获验证。请打开终端执行 sudo dpkg --configure -a 后重试。");
}

UnloadDecision decideUnload(const ConsumerCheck &check)
{
    UnloadDecision d;
    const bool hasConsumer = check.virtManagerInstalled || check.activeNonSelfConnections > 0;
    if (hasConsumer) {
        d.disableService = false;
        d.removeGroups = false;
        d.explain = QStringLiteral("检测到 virt-manager 等其他消费者或活跃连接，已保留 libvirtd 服务与组权限。");
    } else {
        d.disableService = true;
        d.removeGroups = true;
        d.explain = QStringLiteral("未检测到其他消费者，可停用 libvirtd 并移除 libvirt/kvm 组成员。");
    }
    return d;
}

} // namespace repair
