#include "versioninfo.h"

#include "envdetector.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSet>

namespace versioninfo {

namespace {

QString readTextFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return QString();
    return QString::fromUtf8(f.readAll());
}

QStringList resolvedWhitelist(const QStringList &whitelist)
{
    return whitelist.isEmpty() ? env::EnvDetector::installSet() : whitelist;
}

// 概要行使用的友好名称；未列出的包回退为包名本身。
QString friendlyName(const QString &package)
{
    if (package == QStringLiteral("qemu-system-x86"))
        return QStringLiteral("QEMU");
    if (package == QStringLiteral("libvirt-daemon-system"))
        return QStringLiteral("libvirt");
    if (package == QStringLiteral("ovmf"))
        return QStringLiteral("OVMF");
    if (package == QStringLiteral("swtpm"))
        return QStringLiteral("swtpm");
    return package;
}

// 概要行只展示主组件，避免六个版本挤成一行；qemu-utils/libvirt-clients 进 tooltip。
bool isSummaryPackage(const QString &package)
{
    return package == QStringLiteral("qemu-system-x86")
           || package == QStringLiteral("libvirt-daemon-system")
           || package == QStringLiteral("ovmf")
           || package == QStringLiteral("swtpm");
}

bool sourceFileHasEntry(const QString &path)
{
    return sourceTextHasEntry(readTextFile(path));
}

} // namespace

QMap<QString, QString> parseInstalled(const QString &dpkgOutput, const QStringList &whitelist)
{
    const QStringList allowed = resolvedWhitelist(whitelist);
    QMap<QString, QString> result;
    const auto lines = dpkgOutput.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const QStringList fields = line.trimmed().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (fields.size() < 3)
            continue;
        const QString name = fields.at(0);
        const QString version = fields.at(1);
        const QString status = fields.mid(2).join(QLatin1Char(' '));
        if (!allowed.contains(name))
            continue;
        // rc（deinstall ok config-files）只剩配置，视为未安装，不展示版本。
        if (status != QStringLiteral("install ok installed"))
            continue;
        result.insert(name, version);
    }
    return result;
}

QString versionLine(const QMap<QString, QString> &installed)
{
    QStringList parts;
    for (const QString &package : env::EnvDetector::installSet()) {
        if (!isSummaryPackage(package))
            continue;
        const QString version = installed.value(package);
        if (version.isEmpty())
            continue;
        parts << QStringLiteral("%1 %2").arg(friendlyName(package), version);
    }
    if (parts.isEmpty())
        return QStringLiteral("未检测到已安装的 KVM 组件（以 deepin 官方仓库为准）");
    return parts.join(QStringLiteral(" · "))
           + QStringLiteral("（以 deepin 官方仓库为准）");
}

QString installedDetail(const QMap<QString, QString> &installed)
{
    QStringList lines;
    for (const QString &package : env::EnvDetector::installSet()) {
        const QString version = installed.value(package);
        lines << (version.isEmpty()
                      ? QStringLiteral("%1：未安装").arg(package)
                      : QStringLiteral("%1 %2").arg(package, version));
    }
    return lines.join(QLatin1Char('\n'));
}

bool parsePackageId(const QString &id, QString *name, QString *version)
{
    const QStringList fields = id.split(QLatin1Char(';'));
    if (fields.size() < 2 || fields.at(0).isEmpty() || fields.at(1).isEmpty())
        return false;
    if (name)
        *name = fields.at(0);
    if (version)
        *version = fields.at(1);
    return true;
}

bool hasUpdate(const QString &current, const QString &candidate)
{
    return !current.isEmpty() && !candidate.isEmpty() && current != candidate;
}

QVector<UpdateItem> buildUpdates(const QStringList &packageIds,
                                 const QMap<QString, QString> &installed,
                                 const QStringList &whitelist,
                                 const QMap<QString, quint64> &sizes)
{
    const QStringList allowed = resolvedWhitelist(whitelist);
    QVector<UpdateItem> updates;
    QSet<QString> seen;
    for (const QString &id : packageIds) {
        QString name;
        QString candidate;
        if (!parsePackageId(id, &name, &candidate))
            continue;
        if (!allowed.contains(name))
            continue;
        if (seen.contains(name))
            continue;
        const QString current = installed.value(name);
        if (current.isEmpty() || !hasUpdate(current, candidate))
            continue;
        seen.insert(name);
        UpdateItem item;
        item.id = id;
        item.name = name;
        item.current = current;
        item.candidate = candidate;
        item.sizeBytes = sizes.value(name, 0);
        updates << item;
    }
    return updates;
}

QVector<UpdateItem> parseAptSimulation(const QString &output,
                                       const QMap<QString, QString> &installed,
                                       const QStringList &whitelist)
{
    const QStringList allowed = resolvedWhitelist(whitelist);
    // Inst <pkg> [<当前版本>] (<候选版本> <仓库/系列> [<arch>])
    static const QRegularExpression re(
        QStringLiteral("^Inst\\s+(\\S+)\\s+\\[([^\\]]+)\\]\\s+\\((\\S+)"));
    QVector<UpdateItem> updates;
    QSet<QString> seen;
    const auto lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const auto match = re.match(line.trimmed());
        if (!match.hasMatch())
            continue;
        const QString name = match.captured(1);
        if (!allowed.contains(name) || seen.contains(name))
            continue;
        const QString current = installed.value(name, match.captured(2));
        const QString candidate = match.captured(3);
        if (!hasUpdate(current, candidate))
            continue;
        seen.insert(name);
        UpdateItem item;
        item.name = name;
        item.current = current;
        item.candidate = candidate;
        updates << item;
    }
    return updates;
}

QString humanSize(quint64 bytes)
{
    if (bytes == 0)
        return QStringLiteral("未知");
    constexpr double kKiB = 1024.0;
    constexpr double kMiB = 1024.0 * 1024.0;
    constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
    if (bytes >= quint64(kGiB))
        return QStringLiteral("%1 GiB").arg(QString::number(double(bytes) / kGiB, 'f', 1));
    if (bytes >= quint64(kMiB))
        return QStringLiteral("%1 MiB").arg(QString::number(double(bytes) / kMiB, 'f', 1));
    if (bytes >= quint64(kKiB))
        return QStringLiteral("%1 KiB").arg(QString::number(double(bytes) / kKiB, 'f', 1));
    return QStringLiteral("%1 B").arg(bytes);
}

QString updateLine(const UpdateItem &item)
{
    return QStringLiteral("%1  %2 → %3（%4）")
        .arg(item.name, item.current, item.candidate, humanSize(item.sizeBytes));
}

QString updatesText(const QVector<UpdateItem> &items)
{
    QStringList lines;
    lines.reserve(items.size());
    for (const UpdateItem &item : items)
        lines << updateLine(item);
    return lines.join(QLatin1Char('\n'));
}

QString checkMessage(CheckOutcome outcome, int updateCount)
{
    switch (outcome) {
    case CheckOutcome::Updates:
        return QStringLiteral("发现 %1 个 KVM 组件可升级。").arg(updateCount);
    case CheckOutcome::NoUpdates:
        return QStringLiteral("KVM 组件已是最新版本（以 deepin 官方仓库为准）。");
    case CheckOutcome::NoRepository:
        return QStringLiteral("未检测到可用的软件源或仓库索引为空，无法检查升级。"
                              "请先在系统设置中启用 deepin 官方仓库并刷新索引。");
    case CheckOutcome::PackageKitUnavailable:
        return QStringLiteral("PackageKit 不可用，未能通过系统包管理服务检查升级；"
                              "已尝试使用 apt 只读模拟。");
    }
    return QString();
}

bool sourceTextHasEntry(const QString &text)
{
    const auto lines = text.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#')))
            continue;
        // 传统 one-line 源 与 Deb822(.sources) 均视为已配置。
        if (trimmed.startsWith(QStringLiteral("deb "))
            || trimmed.startsWith(QStringLiteral("deb\t"))
            || trimmed.startsWith(QStringLiteral("deb-src "))
            || trimmed.startsWith(QStringLiteral("deb["))
            || trimmed.startsWith(QStringLiteral("Types:"))
            || trimmed.startsWith(QStringLiteral("URIs:")))
            return true;
    }
    return false;
}

bool hasPackageIndex(const QStringList &fileNames)
{
    for (const QString &name : fileNames) {
        if (name.contains(QStringLiteral("_Packages")))
            return true;
    }
    return false;
}

QMap<QString, QString> readInstalled()
{
    QProcess process;
    QStringList args{QStringLiteral("-W"), QStringLiteral("-f=${Package} ${Version} ${Status}\\n")};
    args << env::EnvDetector::installSet();
    process.start(QStringLiteral("dpkg-query"), args);
    if (!process.waitForFinished(5000))
        return QMap<QString, QString>();
    return parseInstalled(QString::fromUtf8(process.readAllStandardOutput()));
}

QVector<UpdateItem> simulateAptUpgrade()
{
    QProcess process;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    // 输出文案随语言变化，固定 C locale 保证 Inst 行可解析。
    env.insert(QStringLiteral("LANG"), QStringLiteral("C"));
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    process.setProcessEnvironment(env);

    QStringList args{QStringLiteral("-s"), QStringLiteral("install"),
                     QStringLiteral("--only-upgrade"), QStringLiteral("--")};
    args << env::EnvDetector::installSet();
    process.start(QStringLiteral("apt-get"), args);
    if (!process.waitForFinished(20000)) {
        process.kill();
        process.waitForFinished();
        return QVector<UpdateItem>();
    }
    return parseAptSimulation(QString::fromUtf8(process.readAllStandardOutput()),
                              readInstalled());
}

bool repositoryUsable()
{
    bool source = sourceFileHasEntry(QStringLiteral("/etc/apt/sources.list"));
    const QDir sourceDir(QStringLiteral("/etc/apt/sources.list.d"));
    if (!source && sourceDir.exists()) {
        const QStringList files = sourceDir.entryList(
            {QStringLiteral("*.list"), QStringLiteral("*.sources")}, QDir::Files);
        for (const QString &file : files) {
            if (sourceFileHasEntry(sourceDir.filePath(file))) {
                source = true;
                break;
            }
        }
    }
    if (!source)
        return false;

    const QDir listsDir(QStringLiteral("/var/lib/apt/lists"));
    if (!listsDir.exists())
        return false;
    return hasPackageIndex(listsDir.entryList(QDir::Files));
}

} // namespace versioninfo
