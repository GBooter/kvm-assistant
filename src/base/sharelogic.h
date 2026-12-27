#ifndef SHARELOGIC_H
#define SHARELOGIC_H

// 文件互通纯逻辑：SMB usershare 名称/地址/参数生成，便于单测，不执行系统写操作。

#include <QString>
#include <QStringList>

namespace sharelogic {

// 由域名生成稳定的 SMB 共享名：kvm-<净化后的域名>，最长 32 字符。
QString shareName(const QString &domainName);

// 共享目录校验：绝对路径、已存在、是目录、当前用户可读写。返回空串表示可用。
QString validateFolder(const QString &path, bool readOnly);

// 客户机访问地址（宿主机 NAT/隔离网桥地址，如 10.0.122.1）；找不到返回空串。
QString hostShareAddress();

QString smbUrl(const QString &host, const QString &share);
QString windowsUncPath(const QString &host, const QString &share);

// 按虚拟机名持久化共享目录（JSON 文件，空串表示未配置/清除）。
QString spiceFolder(const QString &domainName);
bool setSpiceFolder(const QString &domainName, const QString &path);
QString smbFolder(const QString &domainName);
bool setSmbFolder(const QString &domainName, const QString &path);

// net usershare 参数（不含程序名）。readOnly=false 时为 Everyone:F。
QStringList usershareAddArgs(const QString &shareName, const QString &path, bool readOnly);
QStringList usershareDeleteArgs(const QString &shareName);

} // namespace sharelogic

#endif // SHARELOGIC_H
