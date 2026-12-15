#ifndef REPAIRPLAN_H
#define REPAIRPLAN_H

// M1-⑤ 一键修复（§2.1.3）+ M1-⑥ 卸载共存消费者检测（§2.1.5 步骤 5 / F2）。
// 纯逻辑：红卡→修复动作映射、卸载时是否可禁用服务/移除组，全部可单测。
// 不执行装包/改组/停服务；副作用由 Orchestrator 依本模块给出的计划调用服务层完成。

#include <QMetaType>
#include <QString>
#include <QStringList>

#include "base/envdetector.h"

namespace repair {

// 修复动作（复用 S3/S5 子步骤 + 包系统修复）
enum class Action {
    InstallPackages,   // 缺包 → PackageKit InstallPackages
    RepairPackages,    // dpkg 半配置 → PackageKit RepairSystem（F4，实测未过则降级文案）
    AddGroups,         // 组未加 → helper add-groups
    Relogin,           // 组已加未生效 → 引导重启系统
    StartService,      // libvirtd 未连接 → helper service-ctl start
    DefineNetwork,     // default 网缺失/未激活 → libvirt 自动补齐
    DefinePool,        // default 池缺失/未激活 → libvirt 自动补齐
    BiosGuidance,      // 无 vmx/svm → BIOS 指引（不可软件修复）
    PassthroughGuidance, // /dev/kvm 节点缺失 → 透传/嵌套指引（F1，不误导为加组）
    ManualOnly,        // 无法自动修复 → 文案指引
};

QString actionName(Action action);
// 界面可读的动作名（中文）；用于修复计划确认页与结果页。
QString actionTitle(Action action);

struct RepairStep {
    env::Card card = env::Card::CpuVirt;
    Action action = Action::ManualOnly;
    bool automatable = false;   // 是否可自动修复（false 仅给文案）
};

// 纯函数：一张红卡 → 一个修复步骤。
RepairStep planForCard(const env::CardResult &card);
// 纯函数：一组检测结果 → 修复计划（仅红/黄卡，绿卡跳过），顺序稳定。
QVector<RepairStep> buildPlan(const QVector<env::CardResult> &cards);
// 纯函数：自动项去重并按依赖排序（装包 → 服务 → 加组 → 网络 → 池），
// 不可自动项保持原顺序排在最后；避免「缺包先起服务」与重复安装。
QVector<RepairStep> orderPlan(const QVector<RepairStep> &plan);

// 纯函数：dpkg 半配置专用入口的 UI 文案（F4 实测未过时降级，不宣称一键修复）。
QString repairSystemText(bool verified);

// ---- F2 卸载消费者检测 ----
struct ConsumerCheck {
    bool virtManagerInstalled = false;   // 是否安装 virt-manager 等 libvirt 客户端
    int activeNonSelfConnections = 0;    // 除本应用外的活跃 libvirt 连接数
};

struct UnloadDecision {
    bool removePackages = false;   // 是否可移除 KVM 安装集（有消费者时保留）
    bool disableService = false;   // 是否可 disable libvirtd
    bool removeGroups = false;     // 是否可移除 libvirt/kvm 组成员
    QString explain;
};

// 纯函数（F2）：仅当无其他消费者时才移除组件/禁用服务/移除组；有消费者则保留并说明。
UnloadDecision decideUnload(const ConsumerCheck &check);

// ---- ⑦d 一键卸载 ----
struct UninstallOptions {
    bool purgeConfig = false;   // 删除 /etc/libvirt（helper 固定路径）
    bool deleteData = false;    // 彻底删除：仅 default 池内卷，不删池目录
};

// 预检结果（供确认页展示；运行中域不自动关机）
struct UninstallPrecheck {
    bool libvirtAvailable = true;
    QStringList runningDomains;
    int volumeCount = 0;          // default 池内卷数
    qint64 volumeGiB = 0;         // default 池内卷总容量
    QString defaultPoolPath;
    ConsumerCheck consumers;
    UnloadDecision decision;
};

enum class UninstallAction {
    DeleteVolumes,      // 仅 default 池内卷
    StopService,        // systemctl stop libvirtd
    DisableService,     // systemctl disable libvirtd
    RemoveGroupLibvirt, // gpasswd -d <user> libvirt
    RemoveGroupKvm,     // gpasswd -d <user> kvm
    RemovePackages,     // PackageKit RemovePackages(安装集)
    PurgeConfig,        // rm -rf /etc/libvirt
};

QString uninstallActionTitle(UninstallAction action);
// 纯函数：按 F2 决策与选项给出执行序列（删卷最先，尽量在 libvirt 仍可用时完成）。
QVector<UninstallAction> uninstallSteps(const UnloadDecision &decision,
                                        const UninstallOptions &options);

} // namespace repair

Q_DECLARE_METATYPE(repair::UninstallPrecheck)

#endif // REPAIRPLAN_H
