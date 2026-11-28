#ifndef MIRRORLOGIC_H
#define MIRRORLOGIC_H

// 软件源镜像择优的纯逻辑层：不触网、不读写系统文件，便于单元测试。
// 安全约束：只接受内置四个镜像 baseUrl，禁止任意 URL 进入 sources.list 或 helper。

#include <QString>
#include <QVector>

namespace mirrorlogic {

struct MirrorInfo {
    QString id;
    QString label;
    QString baseUrl;
};

// 固定四个镜像，顺序即默认优先级（官方源优先）。
QVector<MirrorInfo> candidateMirrors();

// 白名单校验：必须是 candidateMirrors() 中的一个 baseUrl（https、无空格、无参数）。
bool isAllowedMirrorBase(const QString &base);

QString inReleaseUrl(const QString &base);
QString packagesIndexUrl(const QString &base);

// 把 deb/deb-src 且 suite 为 crimson 的行的第二个字段（URL）整体替换为 newBase + "/"，
// suite 与 components 不变；注释行、其它源行原样保留。
// newBase 不在白名单时返回空串表示拒绝。
QString rewriteSourcesList(const QString &text, const QString &newBase);

} // namespace mirrorlogic

#endif // MIRRORLOGIC_H
