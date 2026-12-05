#include "errorl10n.h"

#include "base/capabilitytable.h"

namespace errorl10n {

namespace {

bool containsAny(const QString &text, const QStringList &needles)
{
    for (const QString &needle : needles) {
        if (text.contains(needle))
            return true;
    }
    return false;
}

} // namespace

bool isBusyPackageError(const QString &raw)
{
    const QString text = raw.toLower();
    return containsAny(text, {QStringLiteral("could not get lock"),
                              QStringLiteral("unable to acquire the dpkg frontend lock"),
                              QStringLiteral("another process"),
                              QStringLiteral("transaction is already in progress"),
                              QStringLiteral("backend is locked")});
}

Result translate(const QString &raw)
{
    Result result;
    result.detail = raw;
    result.message = raw.trimmed().isEmpty() ? QStringLiteral("操作失败") : raw.trimmed();

    const QString text = raw.toLower();
    if (text.isEmpty())
        return result;

    // 已知快照/扩容限制优先。
    if (text.contains(QStringLiteral("pflash"))) {
        result.message = capability::snapshotErrorText(raw);
        result.mapped = !result.message.isEmpty();
        return result;
    }
    if (text.contains(QStringLiteral("resize")) && text.contains(QStringLiteral("snapshot"))) {
        result.message = capability::resizeErrorText(raw);
        result.mapped = !result.message.isEmpty();
        return result;
    }

    const auto mapTo = [&result](const QString &message) {
        result.message = message;
        result.mapped = true;
        return result;
    };

    if (isBusyPackageError(raw))
        return mapTo(QStringLiteral("系统正在安装或更新软件，请稍后重试（不会抢占软件包锁）。"));
    if (text.contains(QStringLiteral("无法访问存储文件"))
        || text.contains(QStringLiteral("cannot access storage file"))
        || text.contains(QStringLiteral("could not open disk image"))
        || text.contains(QStringLiteral("unable to open disk path"))) {
        return mapTo(QStringLiteral("虚拟机磁盘文件不存在或无法访问：文件可能已被移动、删除，"
                                    "或当前用户无读取权限；请检查磁盘配置后重试。"));
    }
    if (containsAny(text, {QStringLiteral("permission denied"),
                           QStringLiteral("authentication"),
                           QStringLiteral("not authorized"),
                           QStringLiteral("access denied"),
                           QStringLiteral("polkit")})) {
        return mapTo(QStringLiteral("权限不足：请确认已加入 libvirt/kvm 组，并完成管理员授权。"));
    }
    if (containsAny(text, {QStringLiteral("connection refused"),
                           QStringLiteral("failed to connect"),
                           QStringLiteral("cannot connect"),
                           QStringLiteral("connection closed"),
                           QStringLiteral("no such file or directory")})
        && containsAny(text, {QStringLiteral("connect"), QStringLiteral("socket"),
                              QStringLiteral("libvirt")})) {
        return mapTo(QStringLiteral("无法连接 libvirt 服务：请确认 libvirtd 正在运行。"));
    }
    if (containsAny(text, {QStringLiteral("no space left"),
                           QStringLiteral("insufficient space"),
                           QStringLiteral("not enough space"),
                           QStringLiteral("no space")})) {
        return mapTo(QStringLiteral("磁盘空间不足：请释放空间或更换存储位置后重试。"));
    }
    if (containsAny(text, {QStringLiteral("already exists"),
                           QStringLiteral("already in use"),
                           QStringLiteral("duplicate"),
                           QStringLiteral("name already")})) {
        return mapTo(QStringLiteral("名称已存在或资源被占用：请更换名称后重试。"));
    }
    if (text.contains(QStringLiteral("pool")) && text.contains(QStringLiteral("not found")))
        return mapTo(QStringLiteral("存储池不存在：请刷新后重试。"));
    if (text.contains(QStringLiteral("volume")) && text.contains(QStringLiteral("not found")))
        return mapTo(QStringLiteral("存储卷不存在：可能已被删除，请刷新。"));
    if (text.contains(QStringLiteral("domain")) && text.contains(QStringLiteral("not found")))
        return mapTo(QStringLiteral("虚拟机不存在或已被删除。"));
    if (containsAny(text, {QStringLiteral("is not running"),
                           QStringLiteral("domain is not active")})) {
        return mapTo(QStringLiteral("虚拟机未运行：该操作需要虚拟机处于运行状态。"));
    }
    if (containsAny(text, {QStringLiteral("xml error"),
                           QStringLiteral("failed to parse xml"),
                           QStringLiteral("invalid xml")})) {
        return mapTo(QStringLiteral("虚拟机配置无效：XML 校验失败，请检查配置。"));
    }
    if (containsAny(text, {QStringLiteral("default network"),
                           QStringLiteral("network is not active")})) {
        return mapTo(QStringLiteral("默认网络未启动：请在环境检查中一键启动后再试。"));
    }
    if (text.contains(QStringLiteral("canceled")) || text.contains(QStringLiteral("cancelled"))
        || text.contains(QStringLiteral("已取消"))) {
        return mapTo(QStringLiteral("操作已取消。"));
    }

    return result;
}

} // namespace errorl10n
