#include "base/netlogic.h"

#include <QCoreApplication>

#include <cstdio>

// 断言式单测：S5 default 网络网段选择纯逻辑（⑦e）。
// 只测纯函数，不连接 libvirt、不改主机网络。

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char *what)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what);
    }
}

static void testIpConversion()
{
    using namespace netlogic;
    quint32 v = 0;
    check(ipv4ToUint(QStringLiteral("192.168.122.1"), v) && v == 0xC0A87A01u, "ipv4 to uint");
    check(uintToIpv4(0xC0A87A01u) == QStringLiteral("192.168.122.1"), "uint to ipv4");
    check(!ipv4ToUint(QStringLiteral("192.168.122"), v), "reject 3 octets");
    check(!ipv4ToUint(QStringLiteral("192.168.122.256"), v), "reject octet 256");
    check(!ipv4ToUint(QStringLiteral("a.b.c.d"), v), "reject non numeric");
}

static void testParseCidr()
{
    using namespace netlogic;
    quint32 net = 0;
    int prefix = 0;
    check(parseCidr(QStringLiteral("192.168.122.0/24"), net, prefix)
              && net == 0xC0A87A00u && prefix == 24, "parse /24");
    // 带主机位的地址要按掩码归一成网络号
    check(parseCidr(QStringLiteral("192.168.122.77/24"), net, prefix)
              && net == 0xC0A87A00u, "parse host bits masked");
    check(parseCidr(QStringLiteral("10.0.0.0/8"), net, prefix) && net == 0x0A000000u && prefix == 8,
          "parse /8");
    check(!parseCidr(QStringLiteral("192.168.122.0"), net, prefix), "reject missing prefix");
    check(!parseCidr(QStringLiteral("192.168.122.0/33"), net, prefix), "reject prefix 33");
}

static void testOverlap()
{
    using namespace netlogic;
    check(cidrOverlaps(QStringLiteral("192.168.122.0/24"), QStringLiteral("192.168.122.0/24")),
          "same subnet overlaps");
    check(cidrOverlaps(QStringLiteral("192.168.122.0/24"), QStringLiteral("192.168.122.200/32")),
          "host inside subnet overlaps");
    check(!cidrOverlaps(QStringLiteral("192.168.122.0/24"), QStringLiteral("192.168.123.0/24")),
          "adjacent /24 no overlap");
    check(cidrOverlaps(QStringLiteral("10.0.0.0/8"), QStringLiteral("10.1.2.0/24")),
          "supernet overlaps");
    check(!cidrOverlaps(QStringLiteral("192.168.122.0/24"), QStringLiteral("garbage")),
          "invalid input no overlap");
}

static void testPickSubnet()
{
    using namespace netlogic;
    const QString preferred = defaultNatSubnet();
    const QString fallback = QStringLiteral("10.0.122.0/24");
    const QString standard = libvirtDefaultNatSubnet();
    check(preferred == QStringLiteral("192.168.1.0/24"), "nat default suggestion is 192.168.1.0/24");
    check(pickNatSubnet({}) == preferred, "no host cidrs -> 192.168.1.0/24");
    // 主机已占用 192.168.1.0/24（如家用路由常见网段）→ 自动改用不冲突候选
    check(pickNatSubnet({QStringLiteral("192.168.1.0/24")}) == fallback,
          "host uses 192.168.1.0/24 -> fallback non-conflicting");
    check(pickNatSubnet({QStringLiteral("192.168.1.0/24"), QStringLiteral("10.0.122.0/24")})
              == QStringLiteral("10.0.123.0/24"),
          "two conflicts -> third candidate");
    check(pickNatSubnet({QStringLiteral("192.168.1.0/24"), QStringLiteral("10.0.122.0/24"),
                         QStringLiteral("10.0.123.0/24")})
              == QStringLiteral("172.16.122.0/24"), "three conflicts -> fourth candidate");
    // 只有前四个都冲突时才回退到 libvirt 默认网段
    check(pickNatSubnet({QStringLiteral("192.168.1.0/24"), QStringLiteral("10.0.122.0/24"),
                         QStringLiteral("10.0.123.0/24"), QStringLiteral("172.16.122.0/24")})
              == standard, "only last fallback is libvirt default");
    // 全部冲突：仍回退到 10.0.122.0/24 并由调用方提示
    check(pickNatSubnet(natSubnetCandidates()) == fallback, "all conflict -> fallback");
    check(natSubnetCandidates().size() == 5, "five candidates");
    check(natSubnetCandidates().first() == preferred, "first candidate is requested nat default");
    check(natSubnetCandidates().last() == standard, "libvirt default is last resort");
}

static void testCidrParsing()
{
    using namespace netlogic;
    check(cidrFromIpv4AndNetmask(QStringLiteral("192.168.122.1"), QStringLiteral("255.255.255.0"))
              == QStringLiteral("192.168.122.0/24"), "netmask to cidr");
    check(cidrFromIpv4AndPrefix(QStringLiteral("10.0.122.1"), 24) == QStringLiteral("10.0.122.0/24"),
          "prefix to cidr");
    check(networkIpv4CidrFromXml(QStringLiteral(
              "<network><ip address='192.168.122.1' netmask='255.255.255.0'>"
              "<dhcp><range start='192.168.122.2' end='192.168.122.254'/></dhcp></ip></network>"))
              == QStringLiteral("192.168.122.0/24"), "parse network xml cidr");
    check(networkIpv4CidrFromXml(QStringLiteral(
              "<network><ip family='ipv4' address='10.0.123.1' prefix='24'/></network>"))
              == QStringLiteral("10.0.123.0/24"), "parse network xml prefix cidr");
    check(networkIpv4CidrFromXml(QStringLiteral(
              "<network><ip family='ipv6' address='fd00::1'/></network>"))
              .isEmpty(), "ignore ipv6 cidr");
}

static void testNetworkXml()
{
    using namespace netlogic;
    const QString xml = natNetworkXml(QStringLiteral("default"), QStringLiteral("10.0.122.0/24"));
    check(xml.contains(QStringLiteral("<name>default</name>")), "xml name");
    check(xml.contains(QStringLiteral("<forward mode='nat'>")), "xml nat forward");
    check(xml.contains(QStringLiteral("address='10.0.122.1'")), "xml gateway .1");
    check(xml.contains(QStringLiteral("start='10.0.122.2'")), "xml dhcp start .2");
    check(xml.contains(QStringLiteral("end='10.0.122.254'")), "xml dhcp end .254");
    check(xml.contains(QStringLiteral("netmask='255.255.255.0'")), "xml netmask");
}

static void testPickHostOnlySubnet()
{
    using namespace netlogic;
    const QString standard = defaultHostOnlySubnet();
    check(standard == QStringLiteral("192.168.10.0/24"),
          "hostonly default suggestion is 192.168.10.0/24");
    check(pickHostOnlySubnet({}) == standard, "hostonly: no host cidrs -> standard");
    check(pickHostOnlySubnet({QStringLiteral("10.0.0.0/8")}) == standard,
          "hostonly: unrelated host -> standard");
    check(pickHostOnlySubnet({QStringLiteral("192.168.10.0/24")})
              == legacyHostOnlySubnet(),
          "hostonly: conflict -> legacy candidate");
    check(pickHostOnlySubnet({QStringLiteral("192.168.10.0/24"),
                              QStringLiteral("192.168.150.0/24")})
              == QStringLiteral("10.0.150.0/24"),
          "hostonly: two conflicts -> 10.0.150.0/24");
    check(pickHostOnlySubnet(hostOnlySubnetCandidates()) == QStringLiteral("10.0.150.0/24"),
          "hostonly: all conflict -> fallback");
    check(hostOnlySubnetCandidates().size() == 5, "hostonly: five candidates");
}

static void testHostOnlyNetworkXml()
{
    using namespace netlogic;
    const QString xml =
        hostOnlyNetworkXml(QStringLiteral("hostonly0"), QStringLiteral("192.168.150.0/24"));
    check(xml.contains(QStringLiteral("<name>hostonly0</name>")), "hostonly xml name");
    check(xml.contains(QStringLiteral("<forward mode='none'/>")), "hostonly xml isolated forward");
    check(!xml.contains(QStringLiteral("mode='nat'")), "hostonly xml has no nat");
    check(xml.contains(QStringLiteral("address='192.168.150.1'")), "hostonly xml gateway .1");
    check(xml.contains(QStringLiteral("start='192.168.150.2'")), "hostonly xml dhcp start .2");
    check(xml.contains(QStringLiteral("end='192.168.150.254'")), "hostonly xml dhcp end .254");
    check(xml.contains(QStringLiteral("netmask='255.255.255.0'")), "hostonly xml netmask");
    check(!xml.contains(QStringLiteral("<bridge ")), "hostonly xml leaves bridge to libvirt");
}

static void testNetworkEditorHelpers()
{
    using namespace netlogic;
    // 通用 XML：/16 的掩码、网关、DHCP 池按前缀计算
    const QString xml = networkXml(QStringLiteral("lab"), QStringLiteral("172.16.5.0/16"),
                                   QStringLiteral("private"));
    check(xml.contains(QStringLiteral("<name>lab</name>")), "generic xml name");
    check(xml.contains(QStringLiteral("address='172.16.0.1'")), "generic xml /16 gateway");
    check(xml.contains(QStringLiteral("netmask='255.255.0.0'")), "generic xml /16 netmask");
    check(xml.contains(QStringLiteral("start='172.16.0.2'")), "generic xml /16 dhcp start");
    check(xml.contains(QStringLiteral("end='172.16.255.254'")), "generic xml /16 dhcp end");
    check(xml.contains(QStringLiteral("<forward mode='none'/>")), "generic xml isolated forward");
    check(!xml.contains(QStringLiteral("<bridge ")), "generic xml leaves bridge to libvirt");
    check(networkXml(QStringLiteral("bad"), QStringLiteral("garbage"),
                     QStringLiteral("private")).isEmpty(),
          "generic xml rejects invalid cidr");

    const QString privateXml = isolatedNetworkXml(QStringLiteral("lab"), QStringLiteral("192.168.20.0/24"));
    check(privateXml.contains(QStringLiteral("<forward mode='none'/>")), "isolated xml forward none");
    check(!privateXml.contains(QStringLiteral("mode='nat'")), "isolated xml has no nat");

    // 网络类型识别
    check(networkKindFromXml(QStringLiteral("default"),
                             QStringLiteral("<network><forward mode='nat'/></network>"))
              == QStringLiteral("nat"), "kind default is nat");
    check(networkKindFromXml(QStringLiteral("hostonly0"),
                             QStringLiteral("<network><forward mode='none'/></network>"))
              == QStringLiteral("hostonly"), "kind hostonly0 is hostonly");
    check(networkKindFromXml(QStringLiteral("lab"), privateXml) == QStringLiteral("private"),
          "kind isolated network is private");
    check(networkKindFromXml(QStringLiteral("ext"),
                             QStringLiteral("<network><forward mode='route'/></network>"))
              == QStringLiteral("other"), "kind routed network is other");

    // 名称校验
    check(isValidNetworkName(QStringLiteral("lab-net_1.0")), "valid network name");
    check(!isValidNetworkName(QString()), "empty network name rejected");
    check(!isValidNetworkName(QStringLiteral("-bad")), "leading dash rejected");
    check(!isValidNetworkName(QStringLiteral("bad name")), "space rejected");
    check(!isValidNetworkName(QStringLiteral("bad/name")), "slash rejected");
    check(!isValidNetworkName(QStringLiteral("a<b")), "xml char rejected");

    // 网段校验
    check(normalizeCidr(QStringLiteral("192.168.10.5/24")) == QStringLiteral("192.168.10.0/24"),
          "normalize masks host bits");
    check(normalizeCidr(QStringLiteral("bad")).isEmpty(), "normalize rejects garbage");
    check(isValidSubnetCidr(QStringLiteral("192.168.10.0/24")), "valid /24");
    check(!isValidSubnetCidr(QStringLiteral("10.0.0.0/8")), "prefix /8 rejected");
    check(!isValidSubnetCidr(QStringLiteral("127.0.0.0/24")), "loopback rejected");
    check(!isValidSubnetCidr(QStringLiteral("169.254.1.0/24")), "link local rejected");
    check(!isValidSubnetCidr(QStringLiteral("224.0.0.0/24")), "multicast rejected");
    check(subnetValidationError(QStringLiteral("192.168.10.0/24"), {}, {}).isEmpty(),
          "no conflict -> valid");
    check(!subnetValidationError(QStringLiteral("192.168.10.0/24"),
                                 {QStringLiteral("192.168.10.0/24")}, {}).isEmpty(),
          "host conflict rejected");
    check(!subnetValidationError(QStringLiteral("192.168.10.0/24"), {},
                                 {QStringLiteral("192.168.10.128/25")}).isEmpty(),
          "network conflict rejected");
    check(!subnetValidationError(QStringLiteral("bad"), {}, {}).isEmpty(),
          "malformed cidr rejected");

    check(pickSubnetAvoiding(natSubnetCandidates(), {QStringLiteral("192.168.1.0/24")},
                             QStringLiteral("fallback")) == QStringLiteral("10.0.122.0/24"),
          "pickSubnetAvoiding skips conflicting candidate");
    check(pickSubnetAvoiding({}, {}, QStringLiteral("fallback")) == QStringLiteral("fallback"),
          "pickSubnetAvoiding returns fallback when no candidate");

    // 私有网络建议网段
    check(pickPrivateSubnet({}) == QStringLiteral("192.168.20.0/24"), "private default suggestion");
    check(pickPrivateSubnet({QStringLiteral("192.168.20.0/24")})
              == QStringLiteral("192.168.21.0/24"), "private conflict -> next candidate");
    check(pickPrivateSubnet(privateSubnetCandidates()) == QStringLiteral("192.168.20.0/24"),
          "private all conflict -> fallback");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testIpConversion();
    testParseCidr();
    testOverlap();
    testPickSubnet();
    testCidrParsing();
    testNetworkXml();
    testPickHostOnlySubnet();
    testHostOnlyNetworkXml();
    testNetworkEditorHelpers();
    std::printf("%s: netlogic %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
