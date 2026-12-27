// kvm-assistant-setup-helper：最小化特权助手，由 pkexec 调用。
// 安全边界（方案 §4.4）：GUI 永不 root；本进程经 polkit 授权后以 root 运行，
//   - 只接受白名单操作，未知/bridge-ctl 一律拒绝
//   - argv 直传 execve（QProcess::start 不经 shell），杜绝命令注入
//   - 用户名 getpwnam 校验 uid≥1000；read-vm-log 只接受域名，路径内部拼接
//   - syslog 审计（操作/目标/调用者 uid）
// 本文件在 M1-③ 只交付源码与编译；真实安装到 /usr/lib/kvm-assistant/ 与提权实测留 M4。

#include "helperguard.h"

#include "base/mirrorlogic.h"
#include "base/prefetchlogic.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryFile>
#include <QVector>

#include <pwd.h>
#include <syslog.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>

namespace {

int reject(const char *op, const QString &reason, uid_t caller)
{
    syslog(LOG_AUTH | LOG_WARNING, "kvm-assistant-helper DENY op=%s reason=%s caller_uid=%u",
           op, reason.toUtf8().constData(), static_cast<unsigned>(caller));
    std::fprintf(stderr, "denied: %s\n", reason.toUtf8().constData());
    return 2;   // 统一拒绝码，GUI 侧映射为错误文案
}

void auditAllow(const char *op, const QString &target, uid_t caller)
{
    syslog(LOG_AUTH | LOG_INFO, "kvm-assistant-helper ALLOW op=%s target=%s caller_uid=%u",
           op, target.toUtf8().constData(), static_cast<unsigned>(caller));
}

int ioFailure(const QString &reason)
{
    std::fprintf(stderr, "failed: %s\n", reason.toUtf8().constData());
    return 3;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    openlog("kvm-assistant-helper", LOG_PID | LOG_NDELAY, LOG_AUTH);
    // pkexec 提权后 getuid()=0，审计若记它会失去调用者追溯能力。
    // pkexec 在环境中设置 PKEXEC_UID 为原始调用者 uid；优先取它，取不到再用 getuid() 留痕。
    uid_t caller = ::getuid();
    if (caller == 0) {
        if (const char *p = ::getenv("PKEXEC_UID")) {
            char *end = nullptr;
            const unsigned long v = ::strtoul(p, &end, 10);
            if (end && *end == '\0' && v <= 0xFFFFFFFFUL)
                caller = static_cast<uid_t>(v);
        }
    }

    const QStringList args = app.arguments();
    if (args.size() < 2)
        return reject("none", QStringLiteral("missing operation"), caller);

    const QString opName = args.at(1);
    helperguard::Operation op;
    if (!helperguard::parseOperation(opName, op))
        return reject(opName.toUtf8().constData(), QStringLiteral("unknown operation"), caller);

    if (!helperguard::isAllowedOperation(op))
        return reject(opName.toUtf8().constData(), QStringLiteral("operation not allowed in phase 1"), caller);

    QStringList command;
    QString target;

    switch (op) {
    case helperguard::Operation::AddGroups:
    case helperguard::Operation::RemoveGroups: {
        if (args.size() < 3)
            return reject(opName.toUtf8().constData(), QStringLiteral("missing user"), caller);
        const QString user = args.at(2);
        if (!helperguard::validUserName(user))
            return reject(opName.toUtf8().constData(), QStringLiteral("invalid user name"), caller);
        struct passwd *pw = ::getpwnam(user.toUtf8().constData());
        if (!pw || !helperguard::uidAtLeast1000(pw->pw_uid))
            return reject(opName.toUtf8().constData(), QStringLiteral("user uid below 1000 or not found"), caller);
        if (op == helperguard::Operation::AddGroups) {
            command = helperguard::addGroupsArgv(user);
            target = user + QStringLiteral(" -> libvirt,kvm");
        } else {
            if (args.size() < 4 || !helperguard::validGroupName(args.at(3)))
                return reject(opName.toUtf8().constData(), QStringLiteral("invalid group"), caller);
            command = helperguard::removeGroupsArgv(user, args.at(3));
            target = user + QStringLiteral(" -> ") + args.at(3);
        }
        break;
    }
    case helperguard::Operation::ServiceCtl: {
        if (args.size() < 3)
            return reject(opName.toUtf8().constData(), QStringLiteral("missing service action"), caller);
        helperguard::ServiceAction action;
        if (!helperguard::parseServiceAction(args.at(2), action)
            || !helperguard::isAllowedServiceAction(action))
            return reject(opName.toUtf8().constData(), QStringLiteral("invalid service action"), caller);
        command = helperguard::serviceCtlArgv(action);
        target = helperguard::serviceActionName(action) + QLatin1Char(' ')
                 + helperguard::fixedServiceName();
        break;
    }
    case helperguard::Operation::ReadVmLog: {
        if (args.size() < 3)
            return reject(opName.toUtf8().constData(), QStringLiteral("missing domain"), caller);
        const QString domain = args.at(2);
        if (!helperguard::validDomainName(domain))
            return reject(opName.toUtf8().constData(), QStringLiteral("invalid domain name"), caller);
        command = helperguard::readVmLogArgv(domain);
        target = domain;
        break;
    }
    case helperguard::Operation::ListLibvirtClients: {
        // 只读枚举（F2）：内置扫描，不执行外部程序；输出仅一个整数。
        qint64 excludePid = 0;
        if (args.size() >= 3 && !helperguard::validPidArg(args.at(2), excludePid))
            return reject(opName.toUtf8().constData(), QStringLiteral("invalid pid"), caller);
        auditAllow(opName.toUtf8().constData(),
                   QStringLiteral("exclude_pid=%1").arg(excludePid), caller);
        const int clients = helperguard::countLibvirtClients(QStringLiteral("/proc"), excludePid);
        std::printf("%d\n", clients);
        std::fflush(stdout);
        closelog();
        return 0;
    }
    case helperguard::Operation::PurgeConfig:
        command = helperguard::purgeConfigArgv();
        target = QStringLiteral("/etc/libvirt");
        break;
    case helperguard::Operation::AptInstall:
    case helperguard::Operation::AptRemove:
    case helperguard::Operation::AptUpgrade: {
        // apt 兜底：只允许固定 KVM 安装集；参数为空表示整个安装集。
        QStringList packages;
        for (int i = 2; i < args.size(); ++i)
            packages << args.at(i);
        if (!helperguard::validAptPackages(packages))
            return reject(opName.toUtf8().constData(), QStringLiteral("package not allowed"), caller);
        if (op == helperguard::Operation::AptUpgrade)
            command = helperguard::aptUpgradeArgv(packages);
        else
            command = helperguard::aptArgv(op == helperguard::Operation::AptInstall, packages);
        target = packages.isEmpty() ? QStringLiteral("kvm-set") : packages.join(QLatin1Char(','));
        break;
    }
    case helperguard::Operation::SetAptMirror: {
        // M1-⑭：切换 /etc/apt/sources.list 中 crimson 源到白名单镜像，然后 apt-get update。
        if (args.size() < 3)
            return reject(opName.toUtf8().constData(), QStringLiteral("missing mirror base"), caller);
        const QString base = args.at(2);
        if (!helperguard::validMirrorBase(base))
            return reject(opName.toUtf8().constData(), QStringLiteral("mirror not allowed"), caller);

        const QString sourcesPath = QStringLiteral("/etc/apt/sources.list");
        const QString backupPath = QStringLiteral("/etc/apt/sources.list.kvm-assistant.bak");

        QFile source(sourcesPath);
        if (!source.open(QIODevice::ReadOnly | QIODevice::Text))
            return ioFailure(QStringLiteral("cannot read %1").arg(sourcesPath));
        const QByteArray original = source.readAll();
        source.close();
        const QString rewritten = mirrorlogic::rewriteSourcesList(QString::fromUtf8(original), base);
        if (rewritten.isEmpty())
            return reject(opName.toUtf8().constData(),
                          QStringLiteral("sources.list has no crimson source"), caller);

        // 校验通过后才备份；QSaveFile 原子替换，避免先删旧备份后拷贝失败丢备份。
        QSaveFile backup(backupPath);
        if (!backup.open(QIODevice::WriteOnly))
            return ioFailure(QStringLiteral("cannot open backup %1").arg(backupPath));
        if (backup.write(original) != original.size())
            return ioFailure(QStringLiteral("cannot write backup %1").arg(backupPath));
        if (!backup.commit())
            return ioFailure(QStringLiteral("cannot commit backup %1").arg(backupPath));

        // 原子写入：QSaveFile 先写临时文件再 rename，避免中断留下半截 sources.list。
        QSaveFile out(sourcesPath);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Text))
            return ioFailure(QStringLiteral("cannot open %1 for writing").arg(sourcesPath));
        const QByteArray data = rewritten.toUtf8();
        if (out.write(data) != data.size())
            return ioFailure(QStringLiteral("cannot write %1").arg(sourcesPath));
        if (!out.commit())
            return ioFailure(QStringLiteral("cannot commit %1").arg(sourcesPath));

        command = {helperguard::binaryFor(op), QStringLiteral("update")};
        target = base;
        break;
    }
    case helperguard::Operation::AptPrefetch: {
        // M1-⑯：第 2 个参数为「空格分隔」的包名列表（GUI 侧由 prefetchlogic::packageListArg 生成）。
        // 预取只加速下载，任何失败都不阻断：打印 skip 并返回 0，调用方继续原 PackageKit 安装。
        if (args.size() < 3)
            return reject(opName.toUtf8().constData(), QStringLiteral("missing packages"), caller);
        const QStringList packages = args.at(2).split(QLatin1Char(' '), Qt::SkipEmptyParts);
        const QString listArg = prefetchlogic::packageListArg(packages);
        if (listArg.isEmpty())
            return reject(opName.toUtf8().constData(), QStringLiteral("invalid package list"), caller);
        auditAllow(opName.toUtf8().constData(), listArg, caller);
        const QStringList packageArgs = listArg.split(QLatin1Char(' '), Qt::SkipEmptyParts);

        // apt-get install -y --print-uris 只解析下载地址，不下载、不写缓存、不动 dpkg。
        QProcess print;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));   // 固定英文输出便于解析
        env.insert(QStringLiteral("DEBIAN_FRONTEND"), QStringLiteral("noninteractive"));
        print.setProcessEnvironment(env);
        QStringList printArgv{QStringLiteral("install"), QStringLiteral("-y"),
                              QStringLiteral("--print-uris")};
        printArgv << packageArgs;
        print.start(helperguard::binaryFor(op), printArgv);
        if (!print.waitForFinished(120000)) {
            print.kill();
            print.waitForFinished();
            std::printf("skip: apt-get --print-uris timed out\n");
            std::fflush(stdout);
            closelog();
            return 0;
        }
        const QVector<prefetchlogic::PrefetchItem> parsed =
            prefetchlogic::parsePrintUris(QString::fromUtf8(print.readAllStandardOutput()));

        const QString cacheDir = QStringLiteral("/var/cache/apt/archives");
        QVector<prefetchlogic::PrefetchItem> todo;
        for (const prefetchlogic::PrefetchItem &item : parsed) {
            const QFileInfo cached(cacheDir + QLatin1Char('/') + item.fileName);
            // 尺寸匹配才算命中；size 未知（0）时文件存在即视为已缓存。
            const bool hit = cached.exists()
                             && (item.size <= 0 || cached.size() == item.size);
            if (!prefetchlogic::shouldSkip(item.fileName, item.size, hit))
                todo << item;
        }
        if (todo.isEmpty()) {
            std::printf("prefetch: nothing to do\n");
            std::fflush(stdout);
            closelog();
            return 0;
        }

        const QString aria2 = QStandardPaths::findExecutable(QStringLiteral("aria2c"));
        if (aria2.isEmpty()) {
            std::printf("skip: aria2c not found\n");
            std::fflush(stdout);
            closelog();
            return 0;
        }

        syslog(LOG_AUTH | LOG_INFO,
               "kvm-assistant-helper op=apt-prefetch packages=%d items=%d caller_uid=%u",
               int(packageArgs.size()), int(todo.size()), static_cast<unsigned>(caller));

        // 临时 input 文件随作用域销毁自动删除。
        QTemporaryFile input(QDir::tempPath()
                             + QStringLiteral("/kvm-assistant-aria2-XXXXXX.txt"));
        if (!input.open()) {
            std::printf("skip: cannot create aria2 input file\n");
            std::fflush(stdout);
            closelog();
            return 0;
        }
        input.write(prefetchlogic::renderAria2Input(todo, cacheDir).toUtf8());
        input.flush();

        // root 身份、argv 直传；--dir=<cacheDir> 决定落盘位置，out 只写文件名。
        QProcess download;
        download.start(aria2, prefetchlogic::buildPrefetchArgs(cacheDir, input.fileName()));
        if (!download.waitForFinished(900000)) {
            download.kill();
            download.waitForFinished();
            std::printf("skip: aria2c timed out\n");
            std::fflush(stdout);
            closelog();
            return 0;
        }
        const int code = download.exitStatus() == QProcess::NormalExit ? download.exitCode() : 4;
        if (code == 0) {
            std::printf("prefetch: %d item(s) fetched\n", int(todo.size()));
        } else {
            const QStringList errLines = QString::fromUtf8(download.readAllStandardError())
                                             .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            const int begin = qMax(0, errLines.size() - 20);
            for (int i = begin; i < errLines.size(); ++i)
                std::fprintf(stderr, "%s\n", errLines.at(i).toUtf8().constData());
        }
        std::fflush(stdout);
        std::fflush(stderr);
        closelog();
        return code;
    }
    case helperguard::Operation::GrantIsoAccess: {
        if (args.size() < 3)
            return reject(opName.toUtf8().constData(), QStringLiteral("missing iso path"), caller);
        const QString input = args.at(2);
        if (!helperguard::validIsoPathForGrant(input))
            return reject(opName.toUtf8().constData(), QStringLiteral("invalid iso path"), caller);
        const QString path = QFileInfo(input).canonicalFilePath();
        QString qemuUser;
        if (::getpwnam("libvirt-qemu"))
            qemuUser = QStringLiteral("libvirt-qemu");
        else if (::getpwnam("qemu"))
            qemuUser = QStringLiteral("qemu");
        else
            return reject(opName.toUtf8().constData(), QStringLiteral("qemu user not found"), caller);
        const QString setfacl = QFileInfo::exists(QStringLiteral("/usr/bin/setfacl"))
                                    ? QStringLiteral("/usr/bin/setfacl")
                                    : QStringLiteral("setfacl");
        auto runSetfacl = [&](const QStringList &argv) -> bool {
            QProcess proc;
            proc.start(setfacl, argv);
            if (!proc.waitForFinished(10000)) {
                proc.kill();
                proc.waitForFinished();
                return false;
            }
            return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
        };
        // 祖先目录仅在缺少 other-execute 时补 qemu 用户 x（不开放目录列表）。
        QStringList ancestors;
        QDir dir = QFileInfo(path).absoluteDir();
        while (true) {
            const QString d = dir.absolutePath();
            ancestors.prepend(d);
            if (d == QLatin1String("/"))
                break;
            if (!dir.cdUp())
                break;
        }
        for (const QString &d : ancestors) {
            const QFileInfo di(d);
            if (!(di.permissions() & QFileDevice::ExeOther)) {
                if (!runSetfacl({QStringLiteral("-m"),
                                 QStringLiteral("u:%1:x").arg(qemuUser), d}))
                    return ioFailure(QStringLiteral("setfacl failed for %1").arg(d));
            }
        }
        if (!runSetfacl({QStringLiteral("-m"),
                         QStringLiteral("u:%1:r").arg(qemuUser), path}))
            return ioFailure(QStringLiteral("setfacl failed for %1").arg(path));
        auditAllow(opName.toUtf8().constData(), path, caller);
        closelog();
        return 0;
    }
    case helperguard::Operation::BridgeCtl:
        // 理论不可达（上面已 isAllowedOperation 拒绝），显式兜底。
        return reject(opName.toUtf8().constData(), QStringLiteral("bridge-ctl is phase 2 only"), caller);
    }

    if (command.isEmpty())
        return reject(opName.toUtf8().constData(), QStringLiteral("empty command"), caller);

    auditAllow(opName.toUtf8().constData(), target, caller);

    // argv 直传，不经 shell：QProcess::start(program, arguments) 内部走 execve。
    const bool isApt = op == helperguard::Operation::AptInstall
                       || op == helperguard::Operation::AptRemove
                       || op == helperguard::Operation::AptUpgrade
                       || op == helperguard::Operation::SetAptMirror;
    QProcess proc;
    if (isApt) {
        // apt 非交互（避免 stdebconf 等弹交互），并放宽超时：装包可能持续数分钟。
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("DEBIAN_FRONTEND"), QStringLiteral("noninteractive"));
        proc.setProcessEnvironment(env);
    }
    proc.start(command.at(0), command.mid(1));
    if (!proc.waitForFinished(isApt ? 900000 : 60000)) {
        proc.kill();
        proc.waitForFinished();
        return 3;
    }
    // 透传子进程 stdout（read-vm-log 需要把日志内容回给 GUI）。
    // 注意：readAll* 会清空缓冲区，必须先取到局部变量再写，不能重复调用。
    const QByteArray out = proc.readAllStandardOutput();
    const QByteArray err = proc.readAllStandardError();
    std::fwrite(out.constData(), 1, out.size(), stdout);
    std::fwrite(err.constData(), 1, err.size(), stderr);
    const int code = proc.exitStatus() == QProcess::NormalExit ? proc.exitCode() : 4;
    closelog();
    return code;
}
