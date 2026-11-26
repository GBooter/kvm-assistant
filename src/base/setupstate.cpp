#include "setupstate.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSaveFile>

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

QString stageTitle(Stage stage)
{
    switch (stage) {
    case Stage::S0_NotInstalled:      return QStringLiteral("尚未开始");
    case Stage::S1_Installing:        return QStringLiteral("正在安装 KVM 组件…");
    case Stage::S2r_PendingReboot:    return QStringLiteral("需要重启后继续");
    case Stage::S3_AddingGroups:      return QStringLiteral("正在加入用户组…");
    case Stage::S4_PendingRelogin:    return QStringLiteral("需要重新登录后继续");
    case Stage::S5_ConfiguringLibvirt:return QStringLiteral("正在配置默认网络与存储池…");
    case Stage::S6_Done:              return QStringLiteral("环境已就绪");
    }
    return QString();
}

bool stageActive(Stage stage)
{
    return stage == Stage::S1_Installing
           || stage == Stage::S3_AddingGroups
           || stage == Stage::S5_ConfiguringLibvirt;
}

bool stageWaitsReboot(Stage stage)
{
    return stage == Stage::S2r_PendingReboot;
}

bool stageWaitsRelogin(Stage stage)
{
    return stage == Stage::S4_PendingRelogin;
}

QString installPromptText(const QStringList &packages)
{
    QStringList lines;
    for (const QString &name : packages)
        lines << QStringLiteral("• %1").arg(name);
    return QStringLiteral("将安装以下组件：\n%1\n\n"
                          "安装过程最多请求 2 次授权；若提示需要重启，请重启后重新打开本应用继续。")
        .arg(lines.join(QLatin1Char('\n')));
}

bool groupsEffective(bool inEtcGroup, bool sessionHasGroup)
{
    return inEtcGroup && sessionHasGroup;
}

StageDecision decideNext(Stage current, bool packagesDone, bool rebootNeeded,
                         bool groupsAdded, bool groupsOk, bool libvirtOk)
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
        } else if (rebootNeeded) {
            // rebootNeeded 已是调用方综合信号与 /var/run/reboot-required 的最终判定。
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
        // 区分加组失败与已加组待重登：/etc/group 未写入 → 留 S3 重试，不能误导用户去注销重登。
        if (!groupsAdded) {
            d.next = Stage::S3_AddingGroups;
            d.reason = QStringLiteral("add-groups failed, stay and retry");
        } else if (!groupsOk) {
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
    // 关键布尔字段须确实是 bool；类型错误（如被写成字符串 "true"）时 toBool 得到 false，
    // 会静默把进度打回未安装/未加组。此处严格校验，任一不符即丢弃重建，避免误判。
    bool typeOk = true;
    auto readBool = [&obj, &typeOk](const char *key, bool &out) {
        const QJsonValue v = obj.value(QString::fromLatin1(key));
        if (!v.isBool()) { typeOk = false; return; }
        out = v.toBool();
    };
    readBool("pendingReboot", s.pendingReboot);
    readBool("pendingRelogin", s.pendingRelogin);
    readBool("packagesDone", s.packagesDone);
    readBool("groupsAdded", s.groupsAdded);
    readBool("networkReady", s.networkReady);
    readBool("poolReady", s.poolReady);
    if (!typeOk)
        return s;
    s.lastError = obj.value(QStringLiteral("lastError")).toString();
    s.updatedAt = obj.value(QStringLiteral("updatedAt")).toString();
    s.appVersion = obj.value(QStringLiteral("appVersion")).toString();
    ok = true;
    return s;
}

bool isIncomplete(const SetupState &state)
{
    // S0 是「从未开始」，不是未完成的安装；只有开始过且未到 S6 才需要续装提示。
    return state.stage != Stage::S0_NotInstalled && state.stage != Stage::S6_Done;
}

QString stateFileName()
{
    return QStringLiteral("setup-state.json");
}

SetupState loadState(const QString &dirPath, bool &ok)
{
    SetupState state;   // 默认 S0
    ok = false;
    const QString path = QDir(dirPath).filePath(stateFileName());
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return state;   // 文件缺失：首次启动，正常
    const QByteArray raw = file.readAll();
    file.close();
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject())
        return state;   // JSON 截断/非法：丢弃重建
    return fromJson(doc.object(), ok);
}

bool saveState(const QString &dirPath, const SetupState &state)
{
    // QSaveFile：写同目录临时文件 → commit() 时原子 rename(2)，崩溃/断电不会留下半截 JSON。
    // 目标目录须已存在（AppDataLocation 由调用方确保）。
    QDir dir(dirPath);
    if (!dir.exists())
        return false;
    const QString path = dir.filePath(stateFileName());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    const QJsonDocument doc(toJson(state));
    if (file.write(doc.toJson(QJsonDocument::Indented)) < 0) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

} // namespace setup
