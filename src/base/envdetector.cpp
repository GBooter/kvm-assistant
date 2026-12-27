#include "envdetector.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>

#include <libvirt/libvirt.h>
#include <libvirt/virterror.h>
#include <pwd.h>
#include <unistd.h>

#include <algorithm>

namespace env {

// 多语言约定（检测层）：凡是会显示在界面上的 detail，一律用
// `QCoreApplication::translate("env.detector", "源文案")` 包裹，统一放在
// env.detector 这个 context 里。
//
// 源语言是中文：加载中文 .qm 时即使没有任何条目也会回落到源文案，所以现在
// 不配翻译文件也不影响使用；将来做英文时只需新增一张只含 en 条目的 .ts，
// 译文集中在这一个 context 内，不必再去全代码里翻英文短语。
//
// 不要用 QStringLiteral 直接写会进界面的句子（包名、设备路径这类技术标识除外），
// 也不要把变量拼进可翻译句子——需要变量时用 translate("缺少 %1").arg(...)。

namespace {

QString readTextFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return QString();
    return QString::fromUtf8(f.readAll());
}

CardResult make(Card card, State state, Guidance guidance, const QString &detail = QString())
{
    return CardResult{card, state, guidance, detail};
}

} // namespace

SessionGroupInfo EnvDetector::inspectSessionGroups()
{
    SessionGroupInfo info;
    // 用真实 uid 反查用户名，而非 $USER 环境变量（su/sudo/显示管理器下可能不准或被篡改）。
    if (const struct passwd *pw = ::getpwuid(::getuid()))
        info.userName = QString::fromUtf8(pw->pw_name);

    // getgroups() 返回的是进程启动瞬间的补充组快照：会话内新加的组不会自动出现，
    // 这正是「加组后仍提示」的根因来源，诊断里要如实呈现这份快照。
    const int ngroups = ::getgroups(0, nullptr);
    if (ngroups > 0) {
        QVector<gid_t> sessionGroups;
        sessionGroups.resize(ngroups);
        ::getgroups(ngroups, sessionGroups.data());
        for (gid_t gid : sessionGroups)
            info.sessionGids << quint32(gid);
    }

    const QString groupText = readTextFile(QStringLiteral("/etc/group"));
    for (const QString &line : groupText.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QStringList fields = line.split(QLatin1Char(':'));
        if (fields.size() < 4)
            continue;
        const QString &name = fields[0];
        if (name != QStringLiteral("libvirt") && name != QStringLiteral("kvm"))
            continue;
        const QStringList members = fields[3].split(QLatin1Char(','), Qt::SkipEmptyParts);
        const bool isMember = members.contains(info.userName);
        const quint32 gid = fields[2].toUInt();
        const bool isEffective = info.sessionGids.contains(gid);
        if (name == QStringLiteral("libvirt")) {
            info.libvirtInEtc = isMember;
            info.libvirtEffective = isEffective;
        } else {
            info.kvmInEtc = isMember;
            info.kvmEffective = isEffective;
        }
    }
    return info;
}

QString EnvDetector::describeSessionGroups(const SessionGroupInfo &info)
{
    const QString yes = QCoreApplication::translate("env.detector", "是");
    const QString no = QCoreApplication::translate("env.detector", "否");

    QString gids;
    for (quint32 gid : info.sessionGids) {
        if (!gids.isEmpty())
            gids += QStringLiteral(", ");
        gids += QString::number(gid);
    }
    if (gids.isEmpty())
        gids = QCoreApplication::translate("env.detector", "（无补充组）");

    QString lines;
    lines += QCoreApplication::translate("env.detector", "当前登录用户：%1").arg(info.userName) + QLatin1Char('\n');
    lines += QCoreApplication::translate("env.detector", "会话补充组 GID：%1").arg(gids) + QLatin1Char('\n');
    lines += QCoreApplication::translate("env.detector", "libvirt 组：已在 /etc/group=%1，本会话生效=%2")
                  .arg(info.libvirtInEtc ? yes : no, info.libvirtEffective ? yes : no)
             + QLatin1Char('\n');
    lines += QCoreApplication::translate("env.detector", "kvm 组：已在 /etc/group=%1，本会话生效=%2")
                  .arg(info.kvmInEtc ? yes : no, info.kvmEffective ? yes : no);

    if (!info.inEtc()) {
        lines += QStringLiteral("\n\n")
               + QCoreApplication::translate(
                     "env.detector",
                     "诊断：当前用户尚未写入 libvirt/kvm 组，请重新执行加组（需授权）。");
    } else if (!info.effective()) {
        lines += QStringLiteral("\n\n")
               + QCoreApplication::translate(
                     "env.detector",
                     "诊断：组已写入，但本进程启动时的补充组快照不含这些组。请重启系统后"
                     "重新打开本应用——会话期间新加入的组不会自动刷新到已运行的进程。");
    } else {
        lines += QStringLiteral("\n\n")
               + QCoreApplication::translate(
                     "env.detector",
                     "诊断：libvirt/kvm 组已在本会话生效。若仍提示，请点击「重新检测」继续配置。");
    }
    return lines;
}

QStringList EnvDetector::installSet()
{
    return {QStringLiteral("qemu-system-x86"), QStringLiteral("qemu-utils"),
            QStringLiteral("libvirt-daemon-system"), QStringLiteral("libvirt-clients"),
            QStringLiteral("ovmf"), QStringLiteral("swtpm")};
}

CardResult EnvDetector::cpuVirt(const QString &cpuinfo)
{
    const bool has = QRegularExpression(QStringLiteral("\\b(vmx|svm)\\b")).match(cpuinfo).hasMatch();
    if (has)
        return make(Card::CpuVirt, State::Green, Guidance::None);
    return make(Card::CpuVirt, State::Yellow, Guidance::BiosEnable,
                QCoreApplication::translate("env.detector",
                                            "CPU 未提供 vmx/svm 虚拟化标志"));
}

CardResult EnvDetector::kvmModule(const QString &modules)
{
    const bool has = modules.contains(QStringLiteral("kvm_intel "))
                     || modules.contains(QStringLiteral("kvm_amd "));
    if (has)
        return make(Card::KvmModule, State::Green, Guidance::None);
    return make(Card::KvmModule, State::Red, Guidance::ReloadModule,
                QCoreApplication::translate("env.detector",
                                            "kvm_intel / kvm_amd 未加载"));
}

CardResult EnvDetector::devKvm(bool exists, bool readable, bool writable)
{
    if (!exists)
        return make(Card::DevKvm, State::Red, Guidance::PassthroughOrNested,
                    QCoreApplication::translate("env.detector",
                                                "设备文件不存在，无法硬件加速"));
    if (!readable || !writable)
        return make(Card::DevKvm, State::Red, Guidance::AddGroups,
                    QCoreApplication::translate("env.detector",
                                                "存在但当前用户不可读写"));
    return make(Card::DevKvm, State::Green, Guidance::None);
}

CardResult EnvDetector::packages(const QMap<QString, QString> &dpkgStatus)
{
    // 卸载（apt remove）后包会停留在 deinstall ok config-files（rc）：只剩配置文件，
    // 实际已不可用，应视为「未安装」，而不是提示「半配置状态：需修复」。
    const auto isRemoved = [](const QString &status) {
        return status == QLatin1String("deinstall ok config-files")
               || status == QLatin1String("deinstall ok not-installed")
               || status == QLatin1String("unknown ok not-installed");
    };
    QStringList missing;
    QStringList broken;
    for (const QString &pkg : installSet()) {
        const QString status = dpkgStatus.value(pkg);
        if (status.isEmpty() || isRemoved(status))
            missing << pkg;
        else if (status != QStringLiteral("install ok installed"))
            broken << pkg + QLatin1Char('(') + status + QLatin1Char(')');
    }
    if (!broken.isEmpty())
        return make(Card::Packages, State::Yellow, Guidance::RepairPackages, broken.join(QLatin1Char(' ')));
    if (!missing.isEmpty())
        return make(Card::Packages, State::Red, Guidance::InstallPackages, missing.join(QLatin1Char(' ')));
    return make(Card::Packages, State::Green, Guidance::None);
}

CardResult EnvDetector::groups(bool inEtcGroup, bool effective)
{
    if (inEtcGroup && effective)
        return make(Card::Groups, State::Green, Guidance::None);
    // detail 会直接渲染进「用户组权限」状态块的一行结论里，必须是中文短句；
    // 具体怎么做交给 guidance（Relogin / AddGroups）去说，这里只陈述事实。
    if (inEtcGroup)
        return make(Card::Groups, State::Yellow, Guidance::Relogin,
                    QCoreApplication::translate("env.detector",
                                                "已加入组，当前会话未生效"));
    return make(Card::Groups, State::Red, Guidance::AddGroups,
                QCoreApplication::translate("env.detector",
                                            "当前用户不在 libvirt/kvm 组"));
}

CardResult EnvDetector::libvirtObject(bool exists, bool active, bool autostart, Card card)
{
    const Guidance guidance = card == Card::DefaultNet ? Guidance::DefineNet : Guidance::DefinePool;
    if (!exists)
        return make(card, State::Red, guidance,
                    QCoreApplication::translate("env.detector", "尚未定义"));
    if (!active)
        return make(card, State::Yellow, guidance,
                    QCoreApplication::translate("env.detector", "已定义但未激活"));
    // 存储池只要已定义并处于活动状态即可使用；开机自启只影响宿主机重启后的自动激活，
    // 不作为就绪阻塞项（用户新建目录池不会自动开启自启）。
    if (card == Card::DefaultPool)
        return make(card, State::Green, Guidance::None);
    if (!autostart)
        return make(card, State::Yellow, guidance,
                    QCoreApplication::translate("env.detector", "已激活，未设开机自启"));
    return make(card, State::Green, Guidance::None);
}

CardResult EnvDetector::win11Ready(bool ovmfPresent, bool swtpmPresent)
{
    if (ovmfPresent && swtpmPresent)
        return make(Card::Win11Ready, State::Green, Guidance::None);
    // 缺件用界面显示名（OVMF / vTPM），不是 dpkg 包名，翻译时也只翻外层模板。
    QStringList missing;
    if (!ovmfPresent)
        missing << QStringLiteral("OVMF");
    if (!swtpmPresent)
        missing << QStringLiteral("vTPM");
    return make(Card::Win11Ready, State::Red, Guidance::InstallOvmfSwtpm,
                QCoreApplication::translate("env.detector", "缺少 %1")
                    .arg(missing.join(QStringLiteral(" / "))));
}

EnvDetector::EnvDetector(QObject *parent)
    : QObject(parent)
{
}

QVector<CardResult> EnvDetector::detectLocal()
{
    QVector<CardResult> results;
    results << cpuVirt(readTextFile(QStringLiteral("/proc/cpuinfo")));
    results << kvmModule(readTextFile(QStringLiteral("/proc/modules")));

    const QString devKvmPath = QStringLiteral("/dev/kvm");
    results << devKvm(QFileInfo::exists(devKvmPath),
                      ::access(devKvmPath.toLocal8Bit().constData(), R_OK) == 0,
                      ::access(devKvmPath.toLocal8Bit().constData(), W_OK) == 0);

    QMap<QString, QString> dpkgStatus;
    QProcess dpkg;
    QStringList dpkgArgs{QStringLiteral("-W"), QStringLiteral("-f=${Package} ${Status}\\n")};
    dpkgArgs << installSet();
    dpkg.start(QStringLiteral("dpkg-query"), dpkgArgs);
    if (dpkg.waitForFinished(5000)) {
        const auto lines = QString::fromUtf8(dpkg.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString &line : lines) {
            const int sep = line.indexOf(QLatin1Char(' '));
            if (sep > 0)
                dpkgStatus.insert(line.left(sep), line.mid(sep + 1));
        }
    }
    results << packages(dpkgStatus);

    // 组判定统一走 inspectSessionGroups()，与「查看当前会话组」诊断同一口径。
    const SessionGroupInfo groupInfo = inspectSessionGroups();
    // 九卡顺序须与方案 §2.1.1 及 enum Card 声明一致；本地项按采集顺序返回，
    // detectAll() 会再按 enum 排序合并 libvirt 三项。
    results << groups(groupInfo.inEtc(), groupInfo.effective());

    // Win11 安装器要求 Secure Boot，secboot 固件是硬前提。
    const bool ovmf = QFileInfo::exists(QStringLiteral("/usr/share/OVMF/OVMF_CODE_4M.fd"))
                      && QFileInfo::exists(QStringLiteral("/usr/share/OVMF/OVMF_VARS_4M.fd"))
                      && QFileInfo::exists(QStringLiteral("/usr/share/OVMF/OVMF_CODE_4M.secboot.fd"));
    const bool swtpm = !QStandardPaths::findExecutable(QStringLiteral("swtpm")).isEmpty();
    results << win11Ready(ovmf, swtpm);
    return results;
}

QVector<CardResult> EnvDetector::detectLibvirt()
{
    QVector<CardResult> results;
    virConnectPtr conn = virConnectOpen("qemu:///system");
    if (!conn) {
        const virErrorPtr err = virGetLastError();
        const QString detail = err ? QString::fromUtf8(err->message)
                                   : QCoreApplication::translate("env.detector",
                                                                 "无法连接 libvirt");
        results << libvirtd(false, detail);
        results << make(Card::DefaultNet, State::Red, Guidance::StartService, detail);
        results << make(Card::DefaultPool, State::Red, Guidance::StartService, detail);
    } else {
        results << libvirtd(true, QString());

        virNetworkPtr net = virNetworkLookupByName(conn, "default");
        if (net) {
            int autostart = 0;
            virNetworkGetAutostart(net, &autostart);
            results << libvirtObject(true, virNetworkIsActive(net) == 1, autostart == 1, Card::DefaultNet);
            virNetworkFree(net);
        } else {
            results << libvirtObject(false, false, false, Card::DefaultNet);
        }

        virStoragePoolPtr pool = virStoragePoolLookupByName(conn, "default");
        if (pool) {
            int autostart = 0;
            virStoragePoolGetAutostart(pool, &autostart);
            results << libvirtObject(true, virStoragePoolIsActive(pool) == 1, autostart == 1, Card::DefaultPool);
            virStoragePoolFree(pool);
        } else {
            results << libvirtObject(false, false, false, Card::DefaultPool);
        }
        virConnectClose(conn);
    }
    return results;
}

QVector<CardResult> EnvDetector::detectAll()
{
    QVector<CardResult> merged = detectLocal() + detectLibvirt();
    std::sort(merged.begin(), merged.end(), [](const CardResult &a, const CardResult &b) {
        return int(a.card) < int(b.card);
    });
    return merged;
}

CardResult EnvDetector::libvirtd(bool connected, const QString &detail)
{
    if (connected)
        return make(Card::Libvirtd, State::Green, Guidance::None);
    return make(Card::Libvirtd, State::Red, Guidance::StartService, detail);
}

HostInfo EnvDetector::hostInfoLocal()
{
    HostInfo info;
    info.threads = QThread::idealThreadCount();
    const QRegularExpression memRe(QStringLiteral("MemTotal:\\s+(\\d+) kB"));
    const auto match = memRe.match(readTextFile(QStringLiteral("/proc/meminfo")));
    if (match.hasMatch())
        info.memTotalKiB = match.captured(1).toULongLong();
    return info;
}

HostInfo EnvDetector::hostInfo()
{
    HostInfo info = hostInfoLocal();

    virConnectPtr conn = virConnectOpen("qemu:///system");
    if (!conn)
        return info;
    virStoragePoolPtr *pools = nullptr;
    const int count = virConnectListAllStoragePools(conn, &pools, VIR_CONNECT_LIST_STORAGE_POOLS_ACTIVE);
    for (int i = 0; i < count; ++i) {
        virStoragePoolInfo pi;
        if (virStoragePoolGetInfo(pools[i], &pi) == 0) {
            PoolSpace space;
            space.name = QString::fromUtf8(virStoragePoolGetName(pools[i]));
            space.availableBytes = pi.available;
            // vir*GetXMLDesc 返回堆分配 char*，调用方必须 free，否则每次 hostInfo() 按池数泄漏。
            char *rawXml = virStoragePoolGetXMLDesc(pools[i], 0);
            const QString xml = QString::fromUtf8(rawXml ? rawXml : "");
            free(rawXml);
            const auto pathMatch = QRegularExpression(QStringLiteral("<path>([^<]+)</path>")).match(xml);
            if (pathMatch.hasMatch())
                space.path = pathMatch.captured(1);
            info.pools << space;
        }
        virStoragePoolFree(pools[i]);
    }
    if (pools)
        free(pools);
    virConnectClose(conn);
    return info;
}

} // namespace env