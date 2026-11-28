#ifndef DOWNLOADLOGIC_H
#define DOWNLOADLOGIC_H

// ISO 库 URL 下载的纯逻辑层：URL 校验、文件名推导、aria2c 参数、状态解析与错误映射。
// 不触网、不起进程，便于单元测试。

#include <QByteArray>
#include <QJsonArray>
#include <QString>
#include <QStringList>

namespace downloadlogic {

struct DownloadOptions {
    QString dir;             // aria2 --dir
    int rpcPort = 0;         // aria2 --rpc-listen-port
    QString rpcSecret;       // aria2 --rpc-secret
    QString checksumSha256;  // 可空；非空必须是 64 位十六进制
};

struct DownloadProgress {
    qint64 completed = 0;
    qint64 total = 0;
    int percent = 0;
    QString speed;
    QString status;
};

// 只接受 http:// 或 https://；拒绝空串、file:// 等其它 scheme 及含空白字符的串。
bool isSupportedUrl(const QString &url);

// 取 URL 路径最后一段并百分号解码；无有效文件名（空、含 / 或 ..）时回退 download.iso。
QString suggestedFileName(const QString &url);

// 按固定安全参数构造 aria2c 命令行；checksumSha256 非法时返回空列表表示拒绝。
QStringList buildAria2Args(const DownloadOptions &opt);

// 解析 aria2 tellStatus 的 JSON（兼容带 jsonrpc 外壳与裸 result）；缺失/非法按 0 处理。
DownloadProgress parseTellStatus(const QByteArray &json);

// aria2.addUri 的 params（不含 token，由调用方拼接）。uris 必须是字符串数组，
// 写成裸字符串会被 aria2 拒绝为「The parameter at 0 has wrong type.」。
QJsonArray addUriParams(const QString &url, const QString &fileName);

// aria2 错误码 → 中文可执行提示；未知码回退「下载失败：<message>」。
QString mapDownloadError(const QString &aria2ErrorCode, const QString &message);

} // namespace downloadlogic

#endif // DOWNLOADLOGIC_H
