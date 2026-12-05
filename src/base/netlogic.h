#ifndef NETLOGIC_H
#define NETLOGIC_H

#include <QString>
#include <QStringList>
#include <QtGlobal>

// S5 默认网络（NAT）网段选择：纯逻辑、无 libvirt 依赖，便于单元测试。
// 背景：libvirt 的 default 网络固定使用 192.168.122.0/24，若主机上联恰好也是该网段，
// 虚拟机会出现路由/网关冲突而无法联网（V1 实测）。这里在与主机网段冲突时给出备用网段。

namespace netlogic {

inline bool ipv4ToUint(const QString &addr, quint32 &out)
{
    const QStringList parts = addr.split(QLatin1Char('.'));
    if (parts.size() != 4)
        return false;
    quint32 value = 0;
    for (const QString &part : parts) {
        bool ok = false;
        const int octet = part.toInt(&ok);
        if (!ok || octet < 0 || octet > 255)
            return false;
        value = (value << 8) | quint32(octet);
    }
    out = value;
    return true;
}

inline QString uintToIpv4(quint32 value)
{
    return QStringLiteral("%1.%2.%3.%4")
        .arg((value >> 24) & 0xFF).arg((value >> 16) & 0xFF)
        .arg((value >> 8) & 0xFF).arg(value & 0xFF);
}

inline bool parseCidr(const QString &cidr, quint32 &network, int &prefix)
{
    const QStringList parts = cidr.split(QLatin1Char('/'));
    if (parts.size() != 2)
        return false;
    quint32 ip = 0;
    bool ok = false;
    const int p = parts.at(1).toInt(&ok);
    if (!ipv4ToUint(parts.at(0).trimmed(), ip) || !ok || p < 0 || p > 32)
        return false;
    const quint32 mask = p == 0 ? 0u : (0xFFFFFFFFu << (32 - p));
    network = ip & mask;
    prefix = p;
    return true;
}

// 两个 IPv4 网段是否有重叠（按前缀取较短者比较）。
inline bool cidrOverlaps(const QString &a, const QString &b)
{
    quint32 na = 0, nb = 0;
    int pa = 0, pb = 0;
    if (!parseCidr(a, na, pa) || !parseCidr(b, nb, pb))
        return false;
    const int p = qMin(pa, pb);
    const quint32 mask = p == 0 ? 0u : (0xFFFFFFFFu << (32 - p));
    return (na & mask) == (nb & mask);
}

// 候选网段：优先 libvirt 惯例的 192.168.122.0/24，冲突时依次退到私有网段。
inline QStringList natSubnetCandidates()
{
    return {QStringLiteral("192.168.122.0/24"), QStringLiteral("10.0.122.0/24"),
            QStringLiteral("10.0.123.0/24"), QStringLiteral("172.16.122.0/24")};
}

// 选择第一个不与主机地址重叠的候选网段；全部冲突时仍回退到 10.0.122.0/24 并由调用方提示。
inline QString pickNatSubnet(const QStringList &hostCidrs)
{
    const QStringList candidates = natSubnetCandidates();
    for (const QString &candidate : candidates) {
        bool clash = false;
        for (const QString &host : hostCidrs) {
            if (cidrOverlaps(candidate, host)) {
                clash = true;
                break;
            }
        }
        if (!clash)
            return candidate;
    }
    return QStringLiteral("10.0.122.0/24");
}

// 仅主机（Host-Only）网段候选：默认 192.168.150.0/24，避开常见家用/办公网段。
inline QStringList hostOnlySubnetCandidates()
{
    return {QStringLiteral("192.168.150.0/24"), QStringLiteral("10.0.150.0/24"),
            QStringLiteral("10.0.151.0/24"), QStringLiteral("172.16.150.0/24")};
}

// 选择第一个不与主机地址重叠的仅主机网段；全部冲突时回退到 10.0.150.0/24。
inline QString pickHostOnlySubnet(const QStringList &hostCidrs)
{
    const QStringList candidates = hostOnlySubnetCandidates();
    for (const QString &candidate : candidates) {
        bool clash = false;
        for (const QString &host : hostCidrs) {
            if (cidrOverlaps(candidate, host)) {
                clash = true;
                break;
            }
        }
        if (!clash)
            return candidate;
    }
    return QStringLiteral("10.0.150.0/24");
}

// 由网段生成 libvirt default 网络 XML：网关取 .1，DHCP 池 .2 ~ .254。
inline QString natNetworkXml(const QString &name, const QString &cidr)
{
    quint32 network = 0;
    int prefix = 24;
    parseCidr(cidr, network, prefix);
    const QString gateway = uintToIpv4(network + 1);
    const QString dhcpStart = uintToIpv4(network + 2);
    const QString dhcpEnd = uintToIpv4(network + 254);
    return QStringLiteral(
        "<network>"
        "<name>%1</name>"
        "<forward mode='nat'><nat><port start='1024' end='65535'/></nat></forward>"
        "<bridge name='virbr0' stp='on' delay='0'/>"
        "<ip address='%2' netmask='255.255.255.0'>"
        "<dhcp><range start='%3' end='%4'/></dhcp>"
        "</ip>"
        "</network>")
        .arg(name, gateway, dhcpStart, dhcpEnd);
}

// 仅主机网络 XML：forward mode='none' 等价 VMware VMnet1，仅有本机与虚拟机互通，
// 不能访问外网。不指定 bridge 名称，由 libvirt 自动分配 virbrN，避免与已有桥冲突。
inline QString hostOnlyNetworkXml(const QString &name, const QString &cidr)
{
    quint32 network = 0;
    int prefix = 24;
    parseCidr(cidr, network, prefix);
    const QString gateway = uintToIpv4(network + 1);
    const QString dhcpStart = uintToIpv4(network + 2);
    const QString dhcpEnd = uintToIpv4(network + 254);
    return QStringLiteral(
        "<network>"
        "<name>%1</name>"
        "<forward mode='none'/>"
        "<ip address='%2' netmask='255.255.255.0'>"
        "<dhcp><range start='%3' end='%4'/></dhcp>"
        "</ip>"
        "</network>")
        .arg(name, gateway, dhcpStart, dhcpEnd);
}

} // namespace netlogic

#endif // NETLOGIC_H
