#ifndef HELPERGUARD_H
#define HELPERGUARD_H

// setup-helper 的安全判定层：全部为纯函数，可脱离提权进程单测。
// 设计约束（方案 §4.4）：
//   - 操作白名单；bridge-ctl 一期不实现（v4.2 桥接灰置）
//   - argv 直传 execve 不经 shell → 这里产出的是「程序路径 + 参数列表」，
//     由调用方用 QProcess::start(program, args) 执行，不经 shell 解析
//   - 拒绝路径参数；read-vm-log 只接受域名，路径在内部按白名单前缀拼接
//   - 用户名 getpwnam 校验 uid≥1000（避免操作 root 等系统账户）

#include <QString>
#include <QStringList>
#include <sys/types.h>

namespace helperguard {

enum class Operation { AddGroups, RemoveGroups, ServiceCtl, ReadVmLog, BridgeCtl,
                       ListLibvirtClients, PurgeConfig, AptInstall, AptRemove, AptUpgrade,
                       SetAptMirror, AptPrefetch, GrantIsoAccess };
enum class ServiceAction { Start, Stop, Enable, Disable };

QString operationName(Operation op);
bool parseOperation(const QString &name, Operation &out);
// 一期白名单：AddGroups / RemoveGroups / ServiceCtl / ReadVmLog；BridgeCtl 必须拒绝。
bool isAllowedOperation(Operation op);

bool validUserName(const QString &name);
bool uidAtLeast1000(uid_t uid);
bool validGroupName(const QString &name);       // 仅 libvirt / kvm
bool validDomainName(const QString &name);      // 拒绝路径分隔符、.、..、空串、超长
QString safeLogPath(const QString &domain);     // 校验通过后拼白名单路径；失败返回空串
bool validPidArg(const QString &text, qint64 &out);   // 只接受 1..4194304 的十进制 PID
bool validIsoPathForGrant(const QString &path); // 仅绝对、存在、普通 .iso 文件（规范化后校验）

// 只读枚举（F2）：统计 <procRoot>/<pid>/fd/* 中指向 libvirt 系统 socket 的打开项，
// 排除 excludePid（调用者自身）。普通用户仅能看到自己的进程；helper 以 root 运行可看全部。
int countLibvirtClients(const QString &procRoot, qint64 excludePid);

QString serviceActionName(ServiceAction action);
bool parseServiceAction(const QString &name, ServiceAction &out);
bool isAllowedServiceAction(ServiceAction action);
QString fixedServiceName();                     // 恒为 "libvirtd"

// 固定绝对路径（实证存在）+ 参数，经 QProcess 直传，不经 shell。
QString binaryFor(Operation op);
QStringList addGroupsArgv(const QString &user);
QStringList removeGroupsArgv(const QString &user, const QString &group);
QStringList serviceCtlArgv(ServiceAction action);
QStringList readVmLogArgv(const QString &domain);
// purge：固定删除 /etc/libvirt（无外部参数），用于卸载时清除 libvirt 配置。
QStringList purgeConfigArgv();

// ---- apt 兜底（PackageKit 不可用时）----
// 安全约束：只允许操作固定的 KVM 组件安装集，以及外部显示所需的 virt-viewer；
// helper 不能变成任意包安装器。
QStringList kvmPackageSet();
bool isKvmPackage(const QString &name);
QStringList viewerPackageSet();
bool isViewerPackage(const QString &name);
bool isAllowedAptPackage(const QString &name);
// 校验调用方传入的包名列表：为空表示整个安装集；任一不在白名单则整体拒绝。
bool validAptPackages(const QStringList &packages);
// install=true → apt-get install；false → apt-get remove（保留配置文件，与 PackageKit 行为一致）。
QStringList aptArgv(bool install, const QStringList &packages);
// M1-⑨：PackageKit 不可用时升级兜底，只做 --only-upgrade，不安装新包。
QStringList aptUpgradeArgv(const QStringList &packages);

// M1-⑭：只接受与 mirrorlogic 相同的四个镜像 baseUrl（https、无空格、无参数）。
bool validMirrorBase(const QString &base);

} // namespace helperguard

#endif // HELPERGUARD_H
