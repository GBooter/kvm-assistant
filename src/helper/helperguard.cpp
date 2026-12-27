#include "helperguard.h"

#include "base/mirrorlogic.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

namespace helperguard {

namespace {

constexpr char LOG_PREFIX[] = "/var/log/libvirt/qemu/";
constexpr char SERVICE[] = "libvirtd";
constexpr char LIBVIRT_SOCK_PREFIX[] = "/run/libvirt/libvirt-sock";

bool isSafeToken(const QString &s, int maxLen)
{
    if (s.isEmpty() || s.size() > maxLen)
        return false;
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_.-]+$"));
    return re.match(s).hasMatch();
}

} // namespace

QString operationName(Operation op)
{
    switch (op) {
    case Operation::AddGroups:    return QStringLiteral("add-groups");
    case Operation::RemoveGroups: return QStringLiteral("remove-groups");
    case Operation::ServiceCtl:   return QStringLiteral("service-ctl");
    case Operation::ReadVmLog:    return QStringLiteral("read-vm-log");
    case Operation::BridgeCtl:    return QStringLiteral("bridge-ctl");
    case Operation::ListLibvirtClients: return QStringLiteral("list-libvirt-clients");
    case Operation::PurgeConfig:  return QStringLiteral("purge-libvirt-config");
    case Operation::AptInstall:   return QStringLiteral("apt-install");
    case Operation::AptRemove:    return QStringLiteral("apt-remove");
    case Operation::AptUpgrade:   return QStringLiteral("apt-upgrade");
    case Operation::SetAptMirror: return QStringLiteral("set-apt-mirror");
    case Operation::AptPrefetch:  return QStringLiteral("apt-prefetch");
    case Operation::GrantIsoAccess: return QStringLiteral("grant-iso-access");
    }
    return QString();
}

bool parseOperation(const QString &name, Operation &out)
{
    const Operation all[] = {Operation::AddGroups, Operation::RemoveGroups,
                             Operation::ServiceCtl, Operation::ReadVmLog,
                             Operation::BridgeCtl, Operation::ListLibvirtClients,
                             Operation::PurgeConfig, Operation::AptInstall,
                             Operation::AptRemove, Operation::AptUpgrade,
                             Operation::SetAptMirror, Operation::AptPrefetch,
                             Operation::GrantIsoAccess};
    for (Operation op : all) {
        if (operationName(op) == name) {
            out = op;
            return true;
        }
    }
    return false;
}

bool isAllowedOperation(Operation op)
{
    switch (op) {
    case Operation::AddGroups:
    case Operation::RemoveGroups:
    case Operation::ServiceCtl:
    case Operation::ReadVmLog:
    case Operation::ListLibvirtClients:
    case Operation::PurgeConfig:
    case Operation::AptInstall:
    case Operation::AptRemove:
    case Operation::AptUpgrade:
    case Operation::SetAptMirror:
    case Operation::AptPrefetch:
    case Operation::GrantIsoAccess:
        return true;
    // v4.2 桥接灰置：一期不实现，任何 bridge-ctl 调用一律拒绝。
    case Operation::BridgeCtl:
        return false;
    }
    return false;
}

bool validUserName(const QString &name)
{
    // Linux 用户名：字母/数字/_-，点，不以数字开头更严格；这里保证无 shell 元字符与路径分隔。
    if (!isSafeToken(name, 32))
        return false;
    static const QRegularExpression first(QStringLiteral("^[A-Za-z_]"));
    return first.match(name).hasMatch();
}

bool uidAtLeast1000(uid_t uid)
{
    return uid >= 1000;   // 普通用户门槛；root(0) 与系统账户被拒。
}

bool validGroupName(const QString &name)
{
    return name == QStringLiteral("libvirt") || name == QStringLiteral("kvm");
}

bool validDomainName(const QString &name)
{
    if (!isSafeToken(name, 128))
        return false;
    // 明确拒绝 . / .. 与任何相对/绝对跳转，即便正则已排除斜杠也双重防御。
    if (name == QLatin1String(".") || name == QLatin1String(".."))
        return false;
    if (name.contains(QLatin1String("/")) || name.contains(QLatin1String("\\")))
        return false;
    return true;
}

QString safeLogPath(const QString &domain)
{
    if (!validDomainName(domain))
        return QString();
    return QString::fromLatin1(LOG_PREFIX) + domain + QStringLiteral(".log");
}

bool validPidArg(const QString &text, qint64 &out)
{
    if (text.isEmpty() || text.size() > 7)
        return false;
    static const QRegularExpression re(QStringLiteral("^[1-9][0-9]*$"));
    if (!re.match(text).hasMatch())
        return false;
    bool ok = false;
    const qint64 value = text.toLongLong(&ok);
    if (!ok || value < 1 || value > 4194304)
        return false;
    out = value;
    return true;
}

int countLibvirtClients(const QString &procRoot, qint64 excludePid)
{
    int count = 0;
    const QDir proc(procRoot);
    const QStringList pids = proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &pidText : pids) {
        bool ok = false;
        const qint64 pid = pidText.toLongLong(&ok);
        if (!ok || pid == excludePid)
            continue;
        const QDir fdDir(proc.filePath(pidText + QStringLiteral("/fd")));
        const QStringList fds = fdDir.entryList(QDir::Files | QDir::System | QDir::NoDotAndDotDot);
        for (const QString &fd : fds) {
            const QString target = QFileInfo(fdDir.filePath(fd)).symLinkTarget();
            if (target.startsWith(QLatin1String(LIBVIRT_SOCK_PREFIX)))
                ++count;
        }
    }
    return count;
}

QString serviceActionName(ServiceAction action)
{
    switch (action) {
    case ServiceAction::Start:   return QStringLiteral("start");
    case ServiceAction::Stop:    return QStringLiteral("stop");
    case ServiceAction::Enable:  return QStringLiteral("enable");
    case ServiceAction::Disable: return QStringLiteral("disable");
    }
    return QString();
}

bool parseServiceAction(const QString &name, ServiceAction &out)
{
    const ServiceAction all[] = {ServiceAction::Start, ServiceAction::Stop,
                                 ServiceAction::Enable, ServiceAction::Disable};
    for (ServiceAction a : all) {
        if (serviceActionName(a) == name) {
            out = a;
            return true;
        }
    }
    return false;
}

bool isAllowedServiceAction(ServiceAction action)
{
    // 只接受四个明确动作；默认拒绝未知枚举值（防御未来扩展时误放开）。
    switch (action) {
    case ServiceAction::Start:
    case ServiceAction::Stop:
    case ServiceAction::Enable:
    case ServiceAction::Disable:
        return true;
    }
    return false;
}

QString fixedServiceName()
{
    return QString::fromLatin1(SERVICE);
}

QString binaryFor(Operation op)
{
    switch (op) {
    case Operation::AddGroups:    return QStringLiteral("/usr/sbin/usermod");
    case Operation::RemoveGroups: return QStringLiteral("/usr/bin/gpasswd");
    case Operation::ServiceCtl:   return QStringLiteral("/usr/bin/systemctl");
    case Operation::ReadVmLog:    return QStringLiteral("/usr/bin/cat");
    case Operation::PurgeConfig:  return QStringLiteral("/usr/bin/rm");
    case Operation::ListLibvirtClients: return QString();   // 内置只读扫描，不执行外部程序
    case Operation::AptInstall:
    case Operation::AptRemove:
    case Operation::AptUpgrade:   return QStringLiteral("/usr/bin/apt-get");
    case Operation::SetAptMirror: return QStringLiteral("/usr/bin/apt-get");   // 仅执行 update
    case Operation::AptPrefetch:  return QStringLiteral("/usr/bin/apt-get");   // 仅 --print-uris；aria2c 运行时定位
    case Operation::BridgeCtl:    return QString();   // 一期不提供二进制
    }
    return QString();
}

QStringList addGroupsArgv(const QString &user)
{
    // usermod -aG libvirt,kvm <user>
    return {binaryFor(Operation::AddGroups), QStringLiteral("-aG"),
            QStringLiteral("libvirt,kvm"), user};
}

QStringList removeGroupsArgv(const QString &user, const QString &group)
{
    // gpasswd -d <user> <group>
    return {binaryFor(Operation::RemoveGroups), QStringLiteral("-d"), user, group};
}

QStringList serviceCtlArgv(ServiceAction action)
{
    // systemctl <action> libvirtd —— 服务名固定，action 枚举白名单
    return {binaryFor(Operation::ServiceCtl), serviceActionName(action), fixedServiceName()};
}

QStringList readVmLogArgv(const QString &domain)
{
    // cat <white-listed-path> —— 路径内部拼接，外部只传域名
    return {binaryFor(Operation::ReadVmLog), safeLogPath(domain)};
}

QStringList purgeConfigArgv()
{
    // rm -rf -- /etc/libvirt —— 路径固定，无任何外部参数。
    return {binaryFor(Operation::PurgeConfig), QStringLiteral("-rf"), QStringLiteral("--"),
            QStringLiteral("/etc/libvirt")};
}

bool validMirrorBase(const QString &base)
{
    // 与 mirrorlogic::isAllowedMirrorBase 共用同一白名单，避免两处漂移；
    // mirrorlogic 只依赖 Qt6::Core，不引入 Network/Widgets。
    return mirrorlogic::isAllowedMirrorBase(base);
}

QStringList kvmPackageSet()
{
    // 与 src/base/envdetector.cpp 的 installSet() 必须一致（tests/test_helper 有断言）。
    return {QStringLiteral("qemu-system-x86"), QStringLiteral("qemu-utils"),
            QStringLiteral("libvirt-daemon-system"), QStringLiteral("libvirt-clients"),
            QStringLiteral("ovmf"), QStringLiteral("swtpm")};
}

bool isKvmPackage(const QString &name)
{
    return kvmPackageSet().contains(name);
}

QStringList viewerPackageSet()
{
    // 外部显示后端自动安装专用；不进入 KVM 核心安装集，避免一键安装范围变化。
    return {QStringLiteral("virt-viewer")};
}

bool isViewerPackage(const QString &name)
{
    return viewerPackageSet().contains(name);
}

bool isAllowedAptPackage(const QString &name)
{
    return isKvmPackage(name) || isViewerPackage(name);
}

bool validAptPackages(const QStringList &packages)
{
    for (const QString &pkg : packages) {
        if (!isAllowedAptPackage(pkg))
            return false;
    }
    return true;
}

QStringList aptArgv(bool install, const QStringList &packages)
{
    // apt-get -y -o DPkg::Lock::Timeout=120 install|remove -- <安装集>
    QStringList argv{binaryFor(install ? Operation::AptInstall : Operation::AptRemove),
                     QStringLiteral("-y"), QStringLiteral("-o"),
                     QStringLiteral("DPkg::Lock::Timeout=120"),
                     install ? QStringLiteral("install") : QStringLiteral("remove"),
                     QStringLiteral("--")};
    const QStringList targets = packages.isEmpty() ? kvmPackageSet() : packages;
    for (const QString &pkg : targets) {
        if (isAllowedAptPackage(pkg))   // 双重防御：非白名单包名一律不进入 argv
            argv << pkg;
    }
    return argv;
}

QStringList aptUpgradeArgv(const QStringList &packages)
{
    // apt-get -y -o DPkg::Lock::Timeout=120 install --only-upgrade -- <安装集>
    // 只升级已安装的组件，不安装新包、不做全系统升级。
    QStringList argv{binaryFor(Operation::AptUpgrade),
                     QStringLiteral("-y"), QStringLiteral("-o"),
                     QStringLiteral("DPkg::Lock::Timeout=120"),
                     QStringLiteral("install"), QStringLiteral("--only-upgrade"),
                     QStringLiteral("--")};
    const QStringList targets = packages.isEmpty() ? kvmPackageSet() : packages;
    for (const QString &pkg : targets) {
        if (isKvmPackage(pkg))   // 双重防御：非白名单包名一律不进入 argv
            argv << pkg;
    }
    return argv;
}


bool validIsoPathForGrant(const QString &path)
{
    if (path.isEmpty() || path.size() > 4096 || !path.startsWith(QLatin1Char('/')))
        return false;
    if (path.contains(QLatin1Char('\n')) || path.contains(QLatin1Char('\r'))
        || path.contains(QLatin1Char('\0')))
        return false;
    const QFileInfo input(path);
    if (!input.exists() || !input.isFile())
        return false;
    const QString canonical = input.canonicalFilePath();
    if (canonical.isEmpty())
        return false;
    const QFileInfo c(canonical);
    return c.isFile() && c.suffix().compare(QStringLiteral("iso"), Qt::CaseInsensitive) == 0;
}

} // namespace helperguard
