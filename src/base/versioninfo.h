#ifndef VERSIONINFO_H
#define VERSIONINFO_H

// M1-⑨ 版本检测与升级：已装版本读取、仓库候选建模、只读仓库判定与文案。
// 纯函数负责解析/过滤/格式化，便于断言式单测；I/O 函数只读，不安装、不升级、不写系统。
// 安装集白名单与 EnvDetector::installSet() 保持单一来源。

#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

namespace versioninfo {

struct UpdateItem {
    QString id;             // PackageKit 完整 id（name;version;arch;repo）；apt 模拟结果为空
    QString name;           // 包名
    QString current;        // 已装版本
    QString candidate;      // 仓库候选版本
    quint64 sizeBytes = 0;  // 下载大小；0 = 未知
};

// ---- 纯函数 ----

// 解析 dpkg-query 输出（每行：包名 版本 状态）；仅保留 install ok installed 且在白名单内。
QMap<QString, QString> parseInstalled(const QString &dpkgOutput,
                                      const QStringList &whitelist = QStringList());
// 概要版本行（QEMU / libvirt / OVMF / swtpm）；未安装项不出现。
QString versionLine(const QMap<QString, QString> &installed);
// 六包完整详情，用于 tooltip。
QString installedDetail(const QMap<QString, QString> &installed);

// PackageKit package_id 形如 name;version;arch;repo。
bool parsePackageId(const QString &id, QString *name, QString *version);

bool hasUpdate(const QString &current, const QString &candidate);

// 白名单过滤 + 按包名去重 + 仅已安装且候选不同的包。
// whitelist 为空时使用安装集；sizes 按包名给出下载大小（可选）。
QVector<UpdateItem> buildUpdates(const QStringList &packageIds,
                                 const QMap<QString, QString> &installed,
                                 const QStringList &whitelist = QStringList(),
                                 const QMap<QString, quint64> &sizes = QMap<QString, quint64>());

// 解析 `apt-get -s install --only-upgrade` 的 Inst 行（PackageKit 不可用时的只读兜底）。
QVector<UpdateItem> parseAptSimulation(const QString &output,
                                       const QMap<QString, QString> &installed,
                                       const QStringList &whitelist = QStringList());

QString humanSize(quint64 bytes);
QString updateLine(const UpdateItem &item);
QString updatesText(const QVector<UpdateItem> &items);

enum class CheckOutcome { Updates, NoUpdates, NoRepository, PackageKitUnavailable };
QString checkMessage(CheckOutcome outcome, int updateCount = 0);

// 仓库判定（纯函数）：sources.list 文本是否有有效条目（deb/deb-src/Deb822）。
bool sourceTextHasEntry(const QString &text);
// 仓库索引（纯函数）：/var/lib/apt/lists 文件名中是否有 *_Packages*。
bool hasPackageIndex(const QStringList &fileNames);

// ---- 只读 I/O ----

// 读取安装集六包版本；dpkg-query 失败返回空。
QMap<QString, QString> readInstalled();
// 只读模拟升级（非 root、不改系统）；失败/超时返回空。
QVector<UpdateItem> simulateAptUpgrade();
// 是否已配置软件源且存在仓库索引（只读）。
bool repositoryUsable();

} // namespace versioninfo

#endif // VERSIONINFO_H
