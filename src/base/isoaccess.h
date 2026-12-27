#ifndef ISOACCESS_H
#define ISOACCESS_H

// ISO 文件对 QEMU 运行用户的只读访问检测与最小权限 ACL 授权。
// 约定：不改变 QEMU 运行用户；仅给 ISO 文件加 qemu 用户只读（r），
// 给缺少 other-execute 的祖先目录加 qemu 用户可穿过（x），不开放目录列表、不授予写权限。

#include <QString>
#include <QStringList>

namespace isoaccess {

struct AccessInfo {
    QString path;                 // 规范化后的 ISO 绝对路径
    bool exists = false;
    bool isIso = false;
    bool accessible = false;      // QEMU 用户当前可直接读取
    QString qemuUser;             // 实际 QEMU 运行用户（如 libvirt-qemu）
    QStringList dirsNeedingGrant; // 缺少 x 权限的祖先目录（含根目录链）
    QStringList filesNeedingGrant;// 缺少 r 权限的 ISO 文件（通常只有自身）
    bool requiresAdmin = false;   // 待授权路径中存在非当前用户所有的路径
};

// 当前系统 libvirt QEMU 运行用户：优先 /etc/libvirt/qemu.conf 的 user，其次 libvirt-qemu/qemu。
QString qemuUser();

// 检测文件及路径链对 QEMU 用户的访问权限（支持基础权限位与 POSIX ACL）。
AccessInfo inspect(const QString &path);

// 面向用户的中文说明；空串表示可读。
QString errorText(const AccessInfo &info);

// 用于确认提示中展示“将要授权的路径”列表。
QStringList permissionSummary(const AccessInfo &info);

// 授权：仅当待授权路径都归当前用户所有时可直接执行（无需管理员密码）。
bool grantUnprivileged(const AccessInfo &info, QString *error);

// 构造 setfacl 参数（helper 与单测共用；每个路径一次调用）。
QStringList dirAclArgv(const QString &qemuUser, const QString &dirPath);
QStringList fileAclArgv(const QString &qemuUser, const QString &filePath);
QString setfaclBinary();

// 实际探测 setfacl 是否能在目标文件系统生效；probePath 为空时探测系统临时目录。
bool aclToolAvailable(const QString &probePath = QString());

} // namespace isoaccess

#endif // ISOACCESS_H
