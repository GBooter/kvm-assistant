#ifndef VIEWERLAUNCHER_H
#define VIEWERLAUNCHER_H

// M2-⑥ ViewerLauncher（方案 §2.2.2「打开显示」/ §4.1）。
// virt-viewer 以 detached 子进程启动，应用退出不带走显示窗口。
// 参数构造与失败判定为纯逻辑，可单测；不依赖真实 SPICE 会话。

#include <QString>
#include <QStringList>

#include <functional>

class QProcess;

namespace viewer {

// 主题类型 → GTK 主题名（供 virt-viewer 继承主程序亮/暗主题）。
// themeType 用整数（1=Light, 2=Dark），避免 base 层依赖 DTK GUI 头文件。
// 未知值返回空串（不注入）。
QString gtkThemeName(int themeType);

// 主题提供者：返回当前 GTK_THEME 值。默认返回空串（不注入）。
// 由应用启动处注册读取 DGuiApplicationHelper 的实现，base 层因此不依赖 DTK。
using ThemeProvider = std::function<QString()>;
void setThemeProvider(ThemeProvider provider);
QString currentGtkTheme();

QString programName();
QStringList buildArguments(const QString &domainName, bool wait,
                           const QString &sharedDir = QString());
bool isValidDomainName(const QString &domainName);

// program 为空 → 用 QStandardPaths 查找 virt-viewer。
// sharedDir 非空时追加 --spice-shared-dir（客户机需安装 spice-webdavd / spice-guest-tools）。
bool launch(const QString &domainName, bool wait = false, QString *error = nullptr,
            const QString &sharedDir = QString());

// 测试/自定义路径注入：program 非空时直接使用，仍做可执行性校验。
bool launchWithProgram(const QString &program, const QString &domainName, bool wait,
                       QString *error = nullptr, const QString &sharedDir = QString());

// 受管启动：返回仍在运行的 QProcess（非 detached），调用方持有并负责连接 finished。
// 用于标签页模式——需要 PID 才能置前/终止窗口。失败返回 nullptr。
QProcess *startTracked(const QString &program, const QString &domainName,
                       const QString &sharedDir, QString *error = nullptr);

} // namespace viewer

#endif // VIEWERLAUNCHER_H
