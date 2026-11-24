#ifndef SETUPSTATE_H
#define SETUPSTATE_H

// SetupOrchestrator 状态机（方案 §2.1.2）+ 状态持久化（§4.5.2）。
// 阶段转移、重启/重登判定、schema 兼容做成纯函数，可脱离 libvirt/PackageKit 单测。
// 真正的 S5（定义网络/池）与 S1（装包）、S3（加组）是外部副作用，由 Orchestrator 在
// 纯函数给出下一步后调用对应服务；本模块不执行任何系统写操作。

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>

namespace setup {

enum class Stage {
    S0_NotInstalled,
    S1_Installing,
    S2r_PendingReboot,
    S3_AddingGroups,
    S4_PendingRelogin,
    S5_ConfiguringLibvirt,
    S6_Done,
};

QString stageName(Stage stage);
Stage stageFromName(const QString &name, bool &ok);

// ---- 展示层纯函数（M1-⑦b）----
// 阶段标题、是否执行中（可显示进度）、是否等待重启/重登、安装确认文案。
// 放在这里而非 SetupOrchestrator，便于用轻量 test_orchestrator 覆盖。
QString stageTitle(Stage stage);
bool stageActive(Stage stage);
bool stageWaitsReboot(Stage stage);
bool stageWaitsRelogin(Stage stage);
QString installPromptText(const QStringList &packages);

struct StageDecision {
    Stage next = Stage::S0_NotInstalled;
    QString reason;
};

// 纯函数：装包完成后是否需要重启（PackageKit RestartRequired 信号 或 /var/run/reboot-required）。
bool needsReboot(bool restartSignal, bool rebootMarkerExists);
// 纯函数：加组后是否已生效（getgroups 实际包含 libvirt/kvm gid）。
bool groupsEffective(bool inEtcGroup, bool sessionHasGroup);
// 纯函数：给定当前阶段与探测结果，决定下一阶段。仅做判定，不执行副作用。
// rebootNeeded：调用方已综合「RestartRequired/RequireRestart 信号 或 /var/run/reboot-required」的最终判定。
// groupsAdded：/etc/group 是否已写入组成员（加组动作是否成功）；groupsOk：会话是否实际生效。
//   二者分开才能区分「加组失败（留 S3 重试）」与「已加组待重登（转 S4）」。
StageDecision decideNext(Stage current, bool packagesDone, bool rebootNeeded,
                         bool groupsAdded, bool groupsOk, bool libvirtOk);

// ---- 状态文件（AppDataLocation/setup-state.json）----
constexpr int SCHEMA_VERSION = 1;   // schemaVersion；不匹配丢弃重建（§4.5.2）

struct SetupState {
    int schemaVersion = SCHEMA_VERSION;
    Stage stage = Stage::S0_NotInstalled;
    bool pendingReboot = false;
    bool pendingRelogin = false;
    bool packagesDone = false;
    bool groupsAdded = false;
    bool networkReady = false;
    bool poolReady = false;
    QString lastError;
    QString updatedAt;
    QString appVersion;
};

QJsonObject toJson(const SetupState &state);
// 解析：schemaVersion 不匹配 / JSON 非法 → ok=false（调用方丢弃重建）。
SetupState fromJson(const QJsonObject &obj, bool &ok);
// 是否处于"未完成"（用于启动时显示"继续安装"横幅）。
bool isIncomplete(const SetupState &state);
QString stateFileName();   // 固定 "setup-state.json"

// 状态文件真实读写（§4.5.2）：QSaveFile 同目录临时文件 + rename 原子替换，崩溃/断电不留截断 JSON。
// load 失败（文件缺失/schema 不符/JSON 非法/字段类型错）返回默认 S0 状态并把 ok 置 false，调用方据此重建。
SetupState loadState(const QString &dirPath, bool &ok);
// save 返回是否成功；失败时 lastError 由调用方记录。
bool saveState(const QString &dirPath, const SetupState &state);

} // namespace setup

#endif // SETUPSTATE_H
