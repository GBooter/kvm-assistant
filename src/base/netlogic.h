#ifndef NETLOGIC_H
#define NETLOGIC_H

#include <QString>
#include <QStringList>
#include <QXmlStreamReader>
#include <QtGlobal>

// 虚拟网络网段选择与校验：纯逻辑、无 libvirt 依赖，便于单元测试。
// 背景：libvirt 的 default 网络默认使用 192.168.122.0/24。若主机上联恰好也是该网段，
// 虚拟机会出现路由/网关冲突而无法联网（V1 实测）；此外，虚拟机内部若也安装了
// libvirt / KVM 助手，其默认网络同样会占用 192.168.122.0/24，宿主机 NAT 网关
// 与 DNS 会被虚拟机自身的 virbr0 路由抢走，表现为能 ping 通外网 IP 但无法解析域名。
// 因此优先使用不与主机冲突的私有网段，仅在其余候选都与主机冲突时才回退。
//
// 2.0.21 网络编辑器：NAT 默认建议 192.168.1.0/24、仅主机默认建议 192.168.10.0/24；
// 两者若与主机网卡网段冲突都会自动改用候选网段，并允许用户在「网络编辑器」中自行修改。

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

inline QString normalizeCidr(const QString &cidr)
{
    quint32 network = 0;
    int prefix = 0;
    if (!parseCidr(cidr.trimmed(), network, prefix))
        return QString();
    return QStringLiteral("%1/%2").arg(uintToIpv4(network)).arg(prefix);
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

inline QString libvirtDefaultNatSubnet()
{
    return QStringLiteral("192.168.122.0/24");
}

// 网络编辑器里 NAT 网络的默认建议网段（若与主机冲突会自动改用候选网段）。
inline QString defaultNatSubnet()
{
    return QStringLiteral("192.168.1.0/24");
}

// 网络编辑器里仅主机（Host-Only）网络的默认建议网段。
inline QString defaultHostOnlySubnet()
{
    return QStringLiteral("192.168.10.0/24");
}

// 旧版本自动为 hostonly0 选择的网段，用于启动时迁移到新的默认建议网段。
inline QString legacyHostOnlySubnet()
{
    return QStringLiteral("192.168.150.0/24");
}

inline QString cidrFromIpv4AndPrefix(const QString &address, int prefix)
{
    quint32 ip = 0;
    if (!ipv4ToUint(address.trimmed(), ip) || prefix < 0 || prefix > 32)
        return QString();
    const quint32 mask = prefix == 0 ? 0u : (0xFFFFFFFFu << (32 - prefix));
    return QStringLiteral("%1/%2").arg(uintToIpv4(ip & mask)).arg(prefix);
}

inline QString cidrFromIpv4AndNetmask(const QString &address, const QString &netmask)
{
    quint32 ip = 0;
    quint32 mask = 0;
    if (!ipv4ToUint(address.trimmed(), ip) || !ipv4ToUint(netmask.trimmed(), mask))
        return QString();
    const quint32 inverted = ~mask;
    if (inverted & (inverted + 1)) // 掩码必须是连续的 1
        return QString();
    int prefix = 0;
    for (quint32 m = mask; m; m <<= 1)
        ++prefix;
    return QStringLiteral("%1/%2").arg(uintToIpv4(ip & mask)).arg(prefix);
}

inline QString netmaskFromPrefix(int prefix)
{
    if (prefix < 0 || prefix > 32)
        return QString();
    const quint32 mask = prefix == 0 ? 0u : (0xFFFFFFFFu << (32 - prefix));
    return uintToIpv4(mask);
}

// 从 libvirt 网络 XML 中解析第一个 IPv4 网段（用于读取 default 网络当前网段）。
inline QString networkIpv4CidrFromXml(const QString &xml)
{
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement() || reader.name() != QLatin1String("ip"))
            continue;
        const QXmlStreamAttributes attrs = reader.attributes();
        const QString family = attrs.value(QLatin1String("family")).toString();
        if (!family.isEmpty() && family != QLatin1String("ipv4"))
            continue;
        const QString address = attrs.value(QLatin1String("address")).toString().trimmed();
        if (address.isEmpty())
            continue;
        const QString prefixText = attrs.value(QLatin1String("prefix")).toString();
        if (!prefixText.isEmpty()) {
            bool ok = false;
            const int prefix = prefixText.toInt(&ok);
            if (ok) {
                const QString cidr = cidrFromIpv4AndPrefix(address, prefix);
                if (!cidr.isEmpty())
                    return cidr;
            }
        }
        const QString netmask = attrs.value(QLatin1String("netmask")).toString().trimmed();
        if (!netmask.isEmpty()) {
            const QString cidr = cidrFromIpv4AndNetmask(address, netmask);
            if (!cidr.isEmpty())
                return cidr;
        }
    }
    return QString();
}

inline QString networkForwardModeFromXml(const QString &xml)
{
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement() && reader.name() == QLatin1String("forward"))
            return reader.attributes().value(QLatin1String("mode")).toString().trimmed();
    }
    return QString();
}

// 网络类型：nat（default 正常上网）/ hostonly（hostonly0 仅主机）/ private（用户创建的
// 私有网络，仅虚拟机之间互通）/ other（其它 libvirt 网络，只读展示）。
inline QString networkKindFromXml(const QString &name, const QString &xml)
{
    if (name == QLatin1String("default"))
        return QStringLiteral("nat");
    if (name == QLatin1String("hostonly0"))
        return QStringLiteral("hostonly");
    const QString mode = networkForwardModeFromXml(xml);
    if (mode == QLatin1String("none") || mode.isEmpty())
        return QStringLiteral("private");
    return QStringLiteral("other");
}

// 网络名称只允许字母数字与 _ - .，避免 XML/桥名注入。
inline bool isValidNetworkName(const QString &name)
{
    if (name.isEmpty() || name.size() > 32)
        return false;
    for (int i = 0; i < name.size(); ++i) {
        const ushort u = name.at(i).unicode();
        const bool alphaNum = (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z')
                              || (u >= '0' && u <= '9');
        if (i == 0 && !alphaNum)
            return false;
        if (!alphaNum && u != '_' && u != '-' && u != '.')
            return false;
    }
    return true;
}

inline bool isValidSubnetCidr(const QString &cidr, int minPrefix = 16, int maxPrefix = 30)
{
    quint32 network = 0;
    int prefix = 0;
    if (!parseCidr(cidr.trimmed(), network, prefix))
        return false;
    if (prefix < minPrefix || prefix > maxPrefix)
        return false;
    const quint32 first = (network >> 24) & 0xFF;
    const quint32 second = (network >> 16) & 0xFF;
    if (first == 0 || first == 127 || first >= 224)
        return false; // 保留 / 回环 / 组播
    if (first == 169 && second == 254)
        return false; // 链路本地
    if (first == 255)
        return false;
    return true;
}

// 校验用户填写的网段：格式、前缀范围、保留地址、与主机网卡、与其它虚拟网络冲突。
// 返回空串表示可用；否则返回可直接展示给用户的中文错误。
inline QString subnetValidationError(const QString &cidr, const QStringList &hostCidrs,
                                    const QStringList &otherNetworkCidrs)
{
    const QString normalized = normalizeCidr(cidr);
    if (normalized.isEmpty())
        return QStringLiteral("网段格式不正确，请按「192.168.10.0/24」的格式填写。");
    quint32 network = 0;
    int prefix = 0;
    parseCidr(normalized, network, prefix);
    if (prefix < 16 || prefix > 30)
        return QStringLiteral("子网前缀请使用 /16 到 /30（常用 /24）。");
    if (!isValidSubnetCidr(normalized))
        return QStringLiteral("该网段属于保留地址段（回环/链路本地/组播等），请换一个私有网段。");
    for (const QString &host : hostCidrs) {
        if (cidrOverlaps(normalized, host))
            return QStringLiteral("网段 %1 与主机网络 %2 冲突，请换一个不冲突的网段。")
                .arg(normalized, host);
    }
    for (const QString &other : otherNetworkCidrs) {
        if (cidrOverlaps(normalized, other))
            return QStringLiteral("网段 %1 与已有虚拟网络（%2）冲突，请换一个网段。")
                .arg(normalized, other);
    }
    return QString();
}

// 候选网段：优先 NAT 默认建议网段 192.168.1.0/24，其次避开 libvirt 默认网段；
// 192.168.122.0/24 仅作为最后的回退候选。
inline QStringList natSubnetCandidates()
{
    return {defaultNatSubnet(), QStringLiteral("10.0.122.0/24"),
            QStringLiteral("10.0.123.0/24"), QStringLiteral("172.16.122.0/24"),
            libvirtDefaultNatSubnet()};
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

// 仅主机（Host-Only）网段候选：默认 192.168.10.0/24，避开常见家用/办公网段。
inline QStringList hostOnlySubnetCandidates()
{
    return {defaultHostOnlySubnet(), legacyHostOnlySubnet(),
            QStringLiteral("10.0.150.0/24"), QStringLiteral("10.0.151.0/24"),
            QStringLiteral("172.16.150.0/24")};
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

// 从候选列表中挑选第一个不与 usedCidrs 任一网段重叠的；全部冲突时返回 fallback。
inline QString pickSubnetAvoiding(const QStringList &candidates, const QStringList &usedCidrs,
                                  const QString &fallback)
{
    for (const QString &candidate : candidates) {
        bool clash = false;
        for (const QString &used : usedCidrs) {
            if (cidrOverlaps(candidate, used)) {
                clash = true;
                break;
            }
        }
        if (!clash)
            return candidate;
    }
    return fallback;
}

// 私有网络（多台虚拟机之间互通、不能访问外网）的建议网段候选。
inline QStringList privateSubnetCandidates()
{
    return {QStringLiteral("192.168.20.0/24"), QStringLiteral("192.168.21.0/24"),
            QStringLiteral("192.168.22.0/24"), QStringLiteral("10.0.200.0/24"),
            QStringLiteral("10.0.201.0/24"), QStringLiteral("172.16.200.0/24")};
}

// 选择第一个不与主机/已有虚拟网络重叠的私有网段；全部冲突时回退到 192.168.20.0/24。
inline QString pickPrivateSubnet(const QStringList &usedCidrs)
{
    const QStringList candidates = privateSubnetCandidates();
    for (const QString &candidate : candidates) {
        bool clash = false;
        for (const QString &used : usedCidrs) {
            if (cidrOverlaps(candidate, used)) {
                clash = true;
                break;
            }
        }
        if (!clash)
            return candidate;
    }
    return QStringLiteral("192.168.20.0/24");
}

inline QString escapeXmlText(const QString &value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    escaped.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    escaped.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    escaped.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
    escaped.replace(QLatin1Char('\''), QStringLiteral("&apos;"));
    return escaped;
}

// 生成 libvirt 网络 XML。kind: nat / hostonly / private。
// 网关取网络号 +1，DHCP 池为 +2 ~ 广播地址 -1；不指定 bridge 名称，由 libvirt 自动分配
// virbrN，避免与已有桥或其它网络冲突。
inline QString networkXml(const QString &name, const QString &cidr, const QString &kind)
{
    quint32 network = 0;
    int prefix = 24;
    if (!parseCidr(cidr, network, prefix) || prefix < 1 || prefix > 30)
        return QString();
    const quint32 size = 1u << (32 - prefix);
    const QString gateway = uintToIpv4(network + 1);
    const QString dhcpStart = uintToIpv4(network + 2);
    const QString dhcpEnd = uintToIpv4(network + size - 2);
    const QString forward = kind == QLatin1String("nat")
        ? QStringLiteral("<forward mode='nat'><nat><port start='1024' end='65535'/></nat></forward>")
        : QStringLiteral("<forward mode='none'/>");
    return QStringLiteral(
        "<network>"
        "<name>%1</name>"
        "%2"
        "<ip address='%3' netmask='%4'>"
        "<dhcp><range start='%5' end='%6'/></dhcp>"
        "</ip>"
        "</network>")
        .arg(escapeXmlText(name), forward, gateway, netmaskFromPrefix(prefix), dhcpStart,
             dhcpEnd);
}

// 由网段生成 libvirt default 网络 XML（NAT）。
inline QString natNetworkXml(const QString &name, const QString &cidr)
{
    return networkXml(name, cidr, QStringLiteral("nat"));
}

// 仅主机网络 XML：forward mode='none' 等价 VMware VMnet1，仅有本机与虚拟机互通，
// 不能访问外网。
inline QString hostOnlyNetworkXml(const QString &name, const QString &cidr)
{
    return networkXml(name, cidr, QStringLiteral("hostonly"));
}

// 私有网络 XML：forward mode='none'，多台虚拟机接入同一网络时可互相通信，
// 不能访问外网，也不能被局域网其它设备访问。
inline QString isolatedNetworkXml(const QString &name, const QString &cidr)
{
    return networkXml(name, cidr, QStringLiteral("private"));
}

} // namespace netlogic

#endif // NETLOGIC_H
