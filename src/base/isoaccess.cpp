#include "isoaccess.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryFile>

#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

namespace isoaccess {

namespace {

constexpr int BITS_R = 4;
constexpr int BITS_W = 2;
constexpr int BITS_X = 1;

int parsePermString(const QString &text)
{
    int bits = 0;
    if (text.contains(QLatin1Char('r')))
        bits |= BITS_R;
    if (text.contains(QLatin1Char('w')))
        bits |= BITS_W;
    if (text.contains(QLatin1Char('x')))
        bits |= BITS_X;
    return bits;
}

QString aclPath(const QString &path)
{
    QString canonical = QFileInfo(path).canonicalFilePath();
    if (canonical.isEmpty())
        canonical = QFileInfo(path).absoluteFilePath();
    return canonical;
}

struct StatInfo {
    bool ok = false;
    uid_t uid = 0;
    gid_t gid = 0;
    mode_t mode = 0;
};

StatInfo statPath(const QString &path)
{
    StatInfo out;
    struct stat st;
    if (::stat(QFile::encodeName(path).constData(), &st) != 0)
        return out;
    out.ok = true;
    out.uid = st.st_uid;
    out.gid = st.st_gid;
    out.mode = st.st_mode;
    return out;
}

int modeBits(mode_t mode)
{
    return int(mode & 0777);
}

// 返回 qemu 用户在 path 上的有效权限位（r=4,w=2,x=1）；解析失败返回 -1。
int effectivePerms(const QString &path, uid_t ownerUid, gid_t fileGid,
                   const StatInfo &st, const QString &qemuUidText, const QString &qemuGidText)
{
    const int mode = modeBits(st.mode);
    int ownerPerm = (mode >> 6) & 7;
    int groupPerm = (mode >> 3) & 7;
    int otherPerm = mode & 7;
    int namedPerm = -1;
    int maskPerm = 7;

    const QString getfacl = QStandardPaths::findExecutable(QStringLiteral("getfacl"));
    if (!getfacl.isEmpty()) {
        QProcess proc;
        proc.start(getfacl, {QStringLiteral("-p"), QStringLiteral("-n"), QStringLiteral("--"), path});
        if (proc.waitForFinished(2500) && proc.exitStatus() == QProcess::NormalExit
            && proc.exitCode() == 0) {
            const QString out = QString::fromLocal8Bit(proc.readAllStandardOutput());
            const QStringList lines = out.split(QLatin1Char('\n'));
            for (QString line : lines) {
                line = line.trimmed();
                if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
                    continue;
                const int first = line.indexOf(QLatin1Char(':'));
                if (first <= 0)
                    continue;
                const int second = line.indexOf(QLatin1Char(':'), first + 1);
                if (second <= first)
                    continue;
                const QString tag = line.left(first);
                const QString id = line.mid(first + 1, second - first - 1);
                QString permText = line.mid(second + 1);
                const int hash = permText.indexOf(QLatin1Char('#'));
                if (hash >= 0)
                    permText = permText.left(hash);
                permText = permText.trimmed();
                if (permText.isEmpty())
                    continue;
                const int bits = parsePermString(permText);
                if (tag == QLatin1String("user")) {
                    if (id.isEmpty())
                        ownerPerm = bits;
                    else if (id == qemuUidText)
                        namedPerm = bits;
                } else if (tag == QLatin1String("group")) {
                    if (id.isEmpty())
                        groupPerm = bits;
                } else if (tag == QLatin1String("mask")) {
                    if (id.isEmpty())
                        maskPerm = bits;
                } else if (tag == QLatin1String("other")) {
                    if (id.isEmpty())
                        otherPerm = bits;
                }
            }
        }
    }

    const uid_t qUid = qemuUidText.toUInt();
    const gid_t qGid = qemuGidText.toUInt();
    if (qUid == ownerUid)
        return ownerPerm;
    if (namedPerm >= 0)
        return namedPerm & maskPerm;
    if (qGid == fileGid)
        return groupPerm & maskPerm;
    return otherPerm;
}

bool readableForQemu(const QString &canonical, bool isDir, int &missingBits)
{
    const QString qUser = qemuUser();
    struct passwd *pw = ::getpwnam(qUser.toUtf8().constData());
    if (!pw)
        return false;
    const StatInfo st = statPath(canonical);
    if (!st.ok)
        return false;
    const int perms = effectivePerms(canonical, st.uid, st.gid, st,
                                     QString::number(pw->pw_uid), QString::number(pw->pw_gid));
    if (perms < 0)
        return false;
    const int need = isDir ? BITS_X : BITS_R;
    if ((perms & need) == need) {
        missingBits = 0;
        return true;
    }
    missingBits = need & ~perms;
    return false;
}

bool runSetfacl(const QStringList &args, QString *error)
{
    const QString setfacl = setfaclBinary();
    if (setfacl.isEmpty()) {
        if (error)
            *error = QStringLiteral("系统缺少 setfacl（acl）工具");
        return false;
    }
    QProcess proc;
    proc.start(setfacl, args);
    if (!proc.waitForFinished(5000)) {
        proc.kill();
        proc.waitForFinished(500);
        if (error)
            *error = QStringLiteral("执行 setfacl 超时");
        return false;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        if (error) {
            const QString detail = QString::fromLocal8Bit(proc.readAllStandardError()).trimmed();
            *error = detail.isEmpty()
                         ? QStringLiteral("设置 ACL 失败（%1）").arg(proc.exitCode())
                         : detail;
        }
        return false;
    }
    return true;
}

} // namespace

QString qemuUser()
{
    QFile conf(QStringLiteral("/etc/libvirt/qemu.conf"));
    if (conf.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString text = QString::fromUtf8(conf.readAll());
        static const QRegularExpression re(
            QStringLiteral("^\\s*user\\s*=\\s*\"([A-Za-z0-9_.-]+)\""),
            QRegularExpression::MultilineOption);
        const QRegularExpressionMatch match = re.match(text);
        if (match.hasMatch())
            return match.captured(1);
    }
    if (::getpwnam("libvirt-qemu"))
        return QStringLiteral("libvirt-qemu");
    if (::getpwnam("qemu"))
        return QStringLiteral("qemu");
    return QStringLiteral("libvirt-qemu");
}

AccessInfo inspect(const QString &path)
{
    AccessInfo info;
    info.qemuUser = qemuUser();
    if (path.trimmed().isEmpty())
        return info;
    const QFileInfo input(path);
    info.path = input.canonicalFilePath();
    if (info.path.isEmpty())
        info.path = input.absoluteFilePath();
    const QFileInfo fi(info.path);
    info.exists = fi.exists() && fi.isFile();
    info.isIso = fi.suffix().compare(QStringLiteral("iso"), Qt::CaseInsensitive) == 0;
    if (!info.exists)
        return info;

    struct passwd *pw = ::getpwnam(info.qemuUser.toUtf8().constData());
    if (!pw) {
        info.accessible = false;
        info.filesNeedingGrant << info.path;
        return info;
    }

    // 从根到父目录逐级检查 execute，文件自身检查 read。
    QStringList ancestors;
    QDir dir = fi.absoluteDir();
    while (true) {
        const QString d = dir.absolutePath();
        ancestors.prepend(d);
        if (d == QLatin1String("/"))
            break;
        if (!dir.cdUp())
            break;
    }
    for (const QString &d : ancestors) {
        int missing = 0;
        if (!readableForQemu(d, true, missing))
            info.dirsNeedingGrant << d;
    }
    int missingFile = 0;
    if (!readableForQemu(info.path, false, missingFile))
        info.filesNeedingGrant << info.path;
    info.accessible = info.dirsNeedingGrant.isEmpty() && info.filesNeedingGrant.isEmpty();

    const uid_t me = ::geteuid();
    for (const QString &d : info.dirsNeedingGrant) {
        const StatInfo st = statPath(d);
        if (!st.ok || st.uid != me) {
            info.requiresAdmin = true;
            break;
        }
    }
    if (!info.requiresAdmin) {
        for (const QString &f : info.filesNeedingGrant) {
            const StatInfo st = statPath(f);
            if (!st.ok || st.uid != me) {
                info.requiresAdmin = true;
                break;
            }
        }
    }
    return info;
}

QString errorText(const AccessInfo &info)
{
    if (info.path.isEmpty())
        return QStringLiteral("请选择 ISO 文件");
    if (!info.exists)
        return QStringLiteral("ISO 文件不存在");
    if (!info.isIso)
        return QStringLiteral("仅支持 .iso 文件");
    if (info.accessible)
        return QString();
    return QStringLiteral("QEMU 用户（%1）当前无法读取此文件，需要授予只读访问权限。")
        .arg(info.qemuUser);
}

QStringList permissionSummary(const AccessInfo &info)
{
    QStringList out;
    for (const QString &d : info.dirsNeedingGrant)
        out << QStringLiteral("%1（目录，仅允许穿过）").arg(d);
    for (const QString &f : info.filesNeedingGrant)
        out << QStringLiteral("%1（文件，仅允许只读）").arg(f);
    return out;
}

QStringList dirAclArgv(const QString &qemuUser, const QString &dirPath)
{
    return {QStringLiteral("-m"), QStringLiteral("u:%1:x").arg(qemuUser), dirPath};
}

QStringList fileAclArgv(const QString &qemuUser, const QString &filePath)
{
    return {QStringLiteral("-m"), QStringLiteral("u:%1:r").arg(qemuUser), filePath};
}

QString setfaclBinary()
{
    const QString found = QStandardPaths::findExecutable(QStringLiteral("setfacl"));
    if (!found.isEmpty())
        return found;
    if (QFileInfo::exists(QStringLiteral("/usr/bin/setfacl")))
        return QStringLiteral("/usr/bin/setfacl");
    return QString();
}

bool aclToolAvailable(const QString &probePath)
{
    const QString setfacl = setfaclBinary();
    if (setfacl.isEmpty())
        return false;
    // 不能只看二进制存在：tmpfs 等文件系统上 setfacl 会返回 EINVAL。
    // 在目标路径所在文件系统创建临时文件实际试写一条 ACL，成功才算可用。
    QString probeDir = QDir::tempPath();
    if (!probePath.trimmed().isEmpty()) {
        const QFileInfo info(probePath);
        const QString candidate = info.isDir() ? info.absoluteFilePath() : info.absolutePath();
        if (QDir(candidate).exists())
            probeDir = candidate;
    }
    QTemporaryFile probe(QDir(probeDir).filePath(QStringLiteral(".kvm-assistant-acl-probe-XXXXXX")));
    if (!probe.open())
        return false;
    if (probe.write("x") != 1 || !probe.flush())
        return false;
    QProcess proc;
    proc.start(setfacl, {QStringLiteral("-m"),
                         QStringLiteral("u:%1:r").arg(qemuUser()),
                         QStringLiteral("--"), probe.fileName()});
    if (!proc.waitForFinished(3000)) {
        proc.kill();
        proc.waitForFinished(300);
        return false;
    }
    return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
}

bool grantUnprivileged(const AccessInfo &info, QString *error)
{
    if (info.accessible)
        return true;
    if (info.requiresAdmin) {
        if (error)
            *error = QStringLiteral("部分路径需要管理员权限");
        return false;
    }
    if (!aclToolAvailable(info.path)) {
        if (error)
            *error = QStringLiteral("系统缺少 setfacl 或当前文件系统不支持 ACL");
        return false;
    }
    for (const QString &d : info.dirsNeedingGrant) {
        if (!runSetfacl(dirAclArgv(info.qemuUser, d), error))
            return false;
    }
    for (const QString &f : info.filesNeedingGrant) {
        if (!runSetfacl(fileAclArgv(info.qemuUser, f), error))
            return false;
    }
    return true;
}

} // namespace isoaccess
