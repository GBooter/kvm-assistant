#include "setupstate.h"

#include <QJsonValue>

namespace setup {

QString stageName(Stage stage)
{
    switch (stage) {
    case Stage::S0_NotInstalled:    return QStringLiteral("S0");
    case Stage::S1_Installing:      return QStringLiteral("S1");
    case Stage::S2r_PendingReboot:  return QStringLiteral("S2r");
    case Stage::S3_AddingGroups:    return QStringLiteral("S3");
    case Stage::S4_PendingRelogin:  return QStringLiteral("S4");
    case Stage::S5_ConfiguringLibvirt: return QStringLiteral("S5");
    case Stage::S6_Done:            return QStringLiteral("S6");
    }
    return QString();
}

Stage stageFromName(const QString &name, bool &ok)
{
    ok = true;
    const Stage all[] = {Stage::S0_NotInstalled, Stage::S1_Installing,
                         Stage::S2r_PendingReboot, Stage::S3_AddingGroups,
                         Stage::S4_PendingRelogin, Stage::S5_ConfiguringLibvirt,
                         Stage::S6_Done};
    for (Stage s : all) {
        if (stageName(s) == name)
            return s;
    }
    ok = false;
    return Stage::S0_NotInstalled;
}

bool needsReboot(bool restartSignal, bool rebootMarkerExists)
{
    // 方案 §2.1.2：RestartRequired 信号 或 /var/run/reboot-required 任一命中即待重启。
    return restartSignal || rebootMarkerExists;
}

bool groupsEffective(bool inEtcGroup, bool sessionHasGroup)
{
    return inEtcGroup && sessionHasGroup;
}

StageDecision decideNext(Stage current, bool packagesDone, bool rebootNeeded,
                         bool groupsOk, bool libvirtOk)
{
    StageDecision d;
    switch (current) {
    case Stage::S0_NotInstalled:
        d.next = Stage::S1_Installing;
        d.reason = QStringLiteral("begin installing packages");
        break;
    case Stage::S1_Installing:
        if (!packagesDone) {
            d.next = Stage::S1_Installing;
            d.reason = QStringLiteral("install not finished, stay and retry");
        } else if (needsReboot(rebootNeeded, false)) {
            d.next = Stage::S2r_PendingReboot;
            d.reason = QStringLiteral("reboot required, wait for user (never auto-reboot)");
        } else {
            d.next = Stage::S3_AddingGroups;
            d.reason = QStringLiteral("packages done, add groups");
        }
        break;
    case Stage::S2r_PendingReboot:
        // 重启后由应用重新启动并检测；此处只负责继续到加组（实际 reboot 判定由调用方在重开时刷新）。
        d.next = Stage::S3_AddingGroups;
        d.reason = QStringLiteral("after reboot, proceed to groups");
        break;
    case Stage::S3_AddingGroups:
        if (!groupsOk) {
            d.next = Stage::S4_PendingRelogin;
            d.reason = QStringLiteral("groups configured but not effective, wait for relogin");
        } else {
            d.next = Stage::S5_ConfiguringLibvirt;
            d.reason = QStringLiteral("groups effective, configure libvirt");
        }
        break;
    case Stage::S4_PendingRelogin:
        if (!groupsOk) {
            d.next = Stage::S4_PendingRelogin;
            d.reason = QStringLiteral("still not effective, keep guiding relogin");
        } else {
            d.next = Stage::S5_ConfiguringLibvirt;
            d.reason = QStringLiteral("groups effective after relogin");
        }
        break;
    case Stage::S5_ConfiguringLibvirt:
        if (!libvirtOk) {
            d.next = Stage::S5_ConfiguringLibvirt;
            d.reason = QStringLiteral("net/pool not ready, stay and retry");
        } else {
            d.next = Stage::S6_Done;
            d.reason = QStringLiteral("all ready");
        }
        break;
    case Stage::S6_Done:
        d.next = Stage::S6_Done;
        d.reason = QStringLiteral("already done");
        break;
    }
    return d;
}

QJsonObject toJson(const SetupState &state)
{
    QJsonObject o;
    o.insert(QStringLiteral("schemaVersion"), state.schemaVersion);
    o.insert(QStringLiteral("stage"), stageName(state.stage));
    o.insert(QStringLiteral("pendingReboot"), state.pendingReboot);
    o.insert(QStringLiteral("pendingRelogin"), state.pendingRelogin);
    o.insert(QStringLiteral("packagesDone"), state.packagesDone);
    o.insert(QStringLiteral("groupsAdded"), state.groupsAdded);
    o.insert(QStringLiteral("networkReady"), state.networkReady);
    o.insert(QStringLiteral("poolReady"), state.poolReady);
    o.insert(QStringLiteral("lastError"), state.lastError);
    o.insert(QStringLiteral("updatedAt"), state.updatedAt);
    o.insert(QStringLiteral("appVersion"), state.appVersion);
    return o;
}

SetupState fromJson(const QJsonObject &obj, bool &ok)
{
    SetupState s;
    ok = false;
    const int schema = obj.value(QStringLiteral("schemaVersion")).toInt(-1);
    if (schema != SCHEMA_VERSION)
        return s;   // 版本不匹配 → 丢弃重建（§4.5.2）
    bool stageOk = false;
    s.stage = stageFromName(obj.value(QStringLiteral("stage")).toString(), stageOk);
    if (!stageOk)
        return s;
    s.schemaVersion = schema;
    s.pendingReboot = obj.value(QStringLiteral("pendingReboot")).toBool(false);
    s.pendingRelogin = obj.value(QStringLiteral("pendingRelogin")).toBool(false);
    s.packagesDone = obj.value(QStringLiteral("packagesDone")).toBool(false);
    s.groupsAdded = obj.value(QStringLiteral("groupsAdded")).toBool(false);
    s.networkReady = obj.value(QStringLiteral("networkReady")).toBool(false);
    s.poolReady = obj.value(QStringLiteral("poolReady")).toBool(false);
    s.lastError = obj.value(QStringLiteral("lastError")).toString();
    s.updatedAt = obj.value(QStringLiteral("updatedAt")).toString();
    s.appVersion = obj.value(QStringLiteral("appVersion")).toString();
    ok = true;
    return s;
}

bool isIncomplete(const SetupState &state)
{
    return state.stage != Stage::S6_Done;
}

QString stateFileName()
{
    return QStringLiteral("setup-state.json");
}

} // namespace setup
