#ifndef VIEWERLAUNCHER_H
#define VIEWERLAUNCHER_H

// M2-⑥ ViewerLauncher（方案 §2.2.2「打开显示」/ §4.1）。
// virt-viewer 以 detached 子进程启动，应用退出不带走显示窗口。
// 参数构造与失败判定为纯逻辑，可单测；不依赖真实 SPICE 会话。

#include <QString>
#include <QStringList>

namespace viewer {

QString programName();
QStringList buildArguments(const QString &domainName, bool wait);
bool isValidDomainName(const QString &domainName);

// program 为空 → 用 QStandardPaths 查找 virt-viewer。
bool launch(const QString &domainName, bool wait = false, QString *error = nullptr);

// 测试/自定义路径注入：program 非空时直接使用，仍做可执行性校验。
bool launchWithProgram(const QString &program, const QString &domainName, bool wait,
                       QString *error = nullptr);

} // namespace viewer

#endif // VIEWERLAUNCHER_H
