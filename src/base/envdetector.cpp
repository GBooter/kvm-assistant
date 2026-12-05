#include "envdetector.h"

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
                QStringLiteral("no vmx/svm flag in /proc/cpuinfo"));
}

CardResult EnvDetector::kvmModule(const QString &modules)
{
    const bool has = modules.contains(QStringLiteral("kvm_intel "))
                     || modules.contains(QStringLiteral("kvm_amd "));
    if (has)
        return make(Card::KvmModule, State::Green, Guidance::None);
    return make(Card::KvmModule, State::Red, Guidance::ReloadModule,
                QStringLiteral("kvm_intel/kvm_amd not loaded"));
}

CardResult EnvDetector::devKvm(bool exists, bool readable, bool writable)
{
    if (!exists)
        return make(Card::DevKvm, State::Red, Guidance::PassthroughOrNested,
                    QStringLiteral("/dev/kvm missing"));
    if (!readable || !writable)
        return make(Card::DevKvm, State::Red, Guidance::AddGroups,
                    QStringLiteral("/dev/kvm present but not readable/writable"));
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
    if (inEtcGroup)
        return make(Card::Groups, State::Yellow, Guidance::Relogin,
                    QStringLiteral("in /etc/group but not in session groups"));
    return make(Card::Groups, State::Red, Guidance::AddGroups,
                QStringLiteral("not a member of libvirt/kvm in /etc/group"));
}

CardResult EnvDetector::libvirtObject(bool exists, bool active, bool autostart, Card card)
{
    const Guidance guidance = card == Card::DefaultNet ? Guidance::DefineNet : Guidance::DefinePool;
    if (!exists)
        return make(card, State::Red, guidance, QStringLiteral("not defined"));
    if (!active)
        return make(card, State::Yellow, guidance, QStringLiteral("defined but inactive"));
    if (!autostart)
        return make(card, State::Yellow, guidance, QStringLiteral("active but autostart off"));
    return make(card, State::Green, Guidance::None);
}

CardResult EnvDetector::win11Ready(bool ovmfPresent, bool swtpmPresent)
{
    if (ovmfPresent && swtpmPresent)
        return make(Card::Win11Ready, State::Green, Guidance::None);
    QStringList missing;
    if (!ovmfPresent)
        missing << QStringLiteral("ovmf");
    if (!swtpmPresent)
        missing << QStringLiteral("swtpm");
    return make(Card::Win11Ready, State::Red, Guidance::InstallOvmfSwtpm, missing.join(QLatin1Char(' ')));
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

    // 用真实 uid 反查用户名，而非 $USER 环境变量（su/sudo/显示管理器下可能不准或被篡改）。
    QString userName;
    if (const struct passwd *pw = ::getpwuid(::getuid()))
        userName = QString::fromUtf8(pw->pw_name);
    bool inEtcGroup = false;
    bool effective = false;
    const QString groupText = readTextFile(QStringLiteral("/etc/group"));
    QVector<gid_t> sessionGroups;
    const int ngroups = ::getgroups(0, nullptr);
    if (ngroups > 0) {
        sessionGroups.resize(ngroups);
        ::getgroups(ngroups, sessionGroups.data());
    }
    for (const QString &line : groupText.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QStringList fields = line.split(QLatin1Char(':'));
        if (fields.size() < 4)
            continue;
        if (fields[0] != QStringLiteral("libvirt") && fields[0] != QStringLiteral("kvm"))
            continue;
        const QStringList members = fields[3].split(QLatin1Char(','), Qt::SkipEmptyParts);
        if (members.contains(userName))
            inEtcGroup = true;
        const gid_t gid = fields[2].toUInt();
        if (sessionGroups.contains(gid))
            effective = true;
    }
    // 九卡顺序须与方案 §2.1.1 及 enum Card 声明一致；本地项按采集顺序返回，
    // detectAll() 会再按 enum 排序合并 libvirt 三项。
    results << groups(inEtcGroup, effective);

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
        const QString detail = err ? QString::fromUtf8(err->message) : QStringLiteral("connect failed");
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