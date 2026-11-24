#ifndef ISOLIBRARY_H
#define ISOLIBRARY_H

// M3a-D6 ISO 库纯逻辑：扫描目录、唯一卷名、大小文案、清理候选。
// 不调用 libvirt，不做实际文件复制。

#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVector>

namespace isolibrary {

struct IsoEntry {
    QString fileName;
    QString path;         // 本地路径或池内卷路径
    QString source;       // 最近使用 / 下载目录 / 池内
    QString volumeName;   // 池内卷名（导入后）
    QString poolName;     // 池内卷所属池
    qint64 sizeBytes = 0;
    QDateTime modified;
    QDateTime lastUsedAt;
    bool imported = false;
};

QStringList defaultScanDirs();

// 非递归扫描目录中的 *.iso；按修改时间倒序，最多 maxEntries 条。
QVector<IsoEntry> scanDirectories(const QStringList &dirs, int maxEntries,
                                  QStringList *warnings = nullptr);

// 池内卷名：非法字符替换；重名时追加 -1、-2…
QString uniqueVolumeName(const QString &fileName, const QStringList &existing);

QString sizeText(qint64 bytes);

// 已导入且最近使用（无则用修改时间）早于 now - daysUnused 的条目。
QVector<IsoEntry> cleanupCandidates(const QVector<IsoEntry> &entries, const QDateTime &now,
                                    int daysUnused);

} // namespace isolibrary

#endif // ISOLIBRARY_H
