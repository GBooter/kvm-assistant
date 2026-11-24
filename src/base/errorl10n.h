#ifndef ERRORL10N_H
#define ERRORL10N_H

// M3a-D7 错误本地化：libvirt / PackageKit / 文件系统常见错误 → 中文文案。
// 纯逻辑；未命中映射时保留原文，由 UI 折叠展示（B13）。

#include <QString>

namespace errorl10n {

struct Result {
    QString message;   // 展示文案
    QString detail;    // 原始错误
    bool mapped = false;
};

Result translate(const QString &raw);

// PackageKit 忙/锁：不抢锁，提示稍后重试。
bool isBusyPackageError(const QString &raw);

} // namespace errorl10n

#endif // ERRORL10N_H
