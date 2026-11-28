#ifndef PREFETCHLOGIC_H
#define PREFETCHLOGIC_H

// M1-⑯ 安装/升级前 deb 预取的纯逻辑层：只做字符串解析与参数拼装，
// 不触网、不起进程、不读写系统文件，便于脱离 root/aria2c 单测。
// 实际下载由 setup-helper 的 apt-prefetch 以 root 执行，随后仍走 PackageKit
// 安装事务（签名/哈希校验与 dpkg 事务不变）。

#include <QString>
#include <QStringList>
#include <QVector>

namespace prefetchlogic {

struct PrefetchItem {
    QString uri;        // http(s) 下载地址
    QString fileName;   // 缓存文件名（不含目录）
    qint64 size = 0;    // 字节数；非数字记 0
    QString hash;       // 形如 SHA256:xxxx；可能为空
};

// 解析 `apt-get install --print-uris` 的 stdout：每行形如
// `'<uri>' <filename> <size> <hash>`（hash 也可能为 MD5Sum:/SHA512:，或无第四列）。
// 只保留 http/https；fileName 为空或含 `/` 的条目丢弃。
QVector<PrefetchItem> parsePrintUris(const QString &stdout);

// 已缓存的条目可跳过：existsInCache 为真即跳过（size>0 表示尺寸已验证；
// size<=0 视为尺寸未知，只要文件存在也跳过）。
bool shouldSkip(const QString &fileName, qint64 size, bool existsInCache);

// aria2 `-i` 输入文件内容：每个条目两行（`<uri>` 与 `  out=<fileName>`），
// 条目之间空行；out 只写文件名，目录由 helper 启动 aria2c 时的 --dir=<cacheDir> 决定。
// items 为空返回空串。
QString renderAria2Input(const QVector<PrefetchItem> &items, const QString &cacheDir);

// aria2c 固定安全参数（不含程序路径）：关闭覆盖/自动改名，按后缀续传。
QStringList buildPrefetchArgs(const QString &cacheDir, const QString &inputFile);

// 包名列表 → 空格分隔串（仅用于 helper 的 apt-get 参数）；
// 包名须匹配 ^[a-z0-9][a-z0-9+.-]*$，任一非法或列表为空则返回空串表示拒绝。
QString packageListArg(const QStringList &packages);

} // namespace prefetchlogic

#endif // PREFETCHLOGIC_H
