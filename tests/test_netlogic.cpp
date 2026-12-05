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
    const QString standard = QStringLiteral("192.168.122.0/24");
    check(pickNatSubnet({}) == standard, "no host cidrs -> standard");
    check(pickNatSubnet({QStringLiteral("10.0.0.0/8")}) == standard, "unrelated host -> standard");
    // 主机已占用 192.168.122.0/24 → 退到第一个备用网段
    check(pickNatSubnet({QStringLiteral("192.168.122.0/24")}) == QStringLiteral("10.0.122.0/24"),
          "conflict -> first fallback");
    // 连续冲突继续后退
    check(pickNatSubnet({QStringLiteral("192.168.122.0/24"), QStringLiteral("10.0.122.0/24")})
              == QStringLiteral("10.0.123.0/24"), "double conflict -> second fallback");
    // 全部冲突：仍回退到 10.0.122.0/24 并由调用方提示
    check(pickNatSubnet(natSubnetCandidates()) == QStringLiteral("10.0.122.0/24"),
          "all conflict -> fallback");
    check(natSubnetCandidates().size() == 4, "four candidates");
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
    const QString standard = QStringLiteral("192.168.150.0/24");
    check(pickHostOnlySubnet({}) == standard, "hostonly: no host cidrs -> standard");
    check(pickHostOnlySubnet({QStringLiteral("10.0.0.0/8")}) == standard,
          "hostonly: unrelated host -> standard");
    check(pickHostOnlySubnet({QStringLiteral("192.168.150.0/24")})
              == QStringLiteral("10.0.150.0/24"),
          "hostonly: conflict -> first fallback");
    check(pickHostOnlySubnet(hostOnlySubnetCandidates()) == QStringLiteral("10.0.150.0/24"),
          "hostonly: all conflict -> fallback");
    check(hostOnlySubnetCandidates().size() == 4, "hostonly: four candidates");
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

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testIpConversion();
    testParseCidr();
    testOverlap();
    testPickSubnet();
    testNetworkXml();
    testPickHostOnlySubnet();
    testHostOnlyNetworkXml();
    std::printf("%s: netlogic %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
