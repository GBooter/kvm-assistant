#include "base/prefetchlogic.h"

#include <QCoreApplication>
#include <QStringList>
#include <QVector>

#include <cstdio>

// 断言式单元测试：安装前 deb 预取纯逻辑（不触网、不启动 aria2c/apt）。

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

static void testParseNormal()
{
    const QString stdoutText = QStringLiteral(
        "Reading package lists...\n"
        "Need to get 1,234 kB of archives.\n"
        "'https://mirrors.ustc.edu.cn/deepin/beige/pool/main/q/qemu/qemu-system-x86_64_8.2.deb' "
        "qemu-system-x86_64_8.2.deb 123456 SHA256:0f1e2d\n"
        "'http://example.com/libvirt-clients.deb' libvirt-clients.deb 2048 MD5Sum:abcd\n");
    const QVector<prefetchlogic::PrefetchItem> items = prefetchlogic::parsePrintUris(stdoutText);
    check(items.size() == 2, "two valid uri lines parsed");
    check(items.size() == 2
              && items.at(0).uri
                     == QStringLiteral(
                         "https://mirrors.ustc.edu.cn/deepin/beige/pool/main/q/qemu/"
                         "qemu-system-x86_64_8.2.deb"),
          "https uri kept");
    check(items.size() == 2 && items.at(0).fileName == QStringLiteral("qemu-system-x86_64_8.2.deb"),
          "file name parsed");
    check(items.size() == 2 && items.at(0).size == 123456, "size parsed");
    check(items.size() == 2 && items.at(0).hash == QStringLiteral("SHA256:0f1e2d"), "sha256 hash");
    check(items.size() == 2 && items.at(1).hash == QStringLiteral("MD5Sum:abcd"), "md5 hash");
    check(items.size() == 2 && items.at(1).uri == QStringLiteral("http://example.com/libvirt-clients.deb"),
          "http uri kept");
}

static void testParseNoHash()
{
    const QVector<prefetchlogic::PrefetchItem> items =
        prefetchlogic::parsePrintUris(QStringLiteral("'https://example.com/x.deb' x.deb 42\n"));
    check(items.size() == 1, "line without hash parsed");
    check(items.size() == 1 && items.at(0).size == 42, "size without hash");
    check(items.size() == 1 && items.at(0).hash.isEmpty(), "hash empty when absent");
}

static void testParseBadSize()
{
    const QVector<prefetchlogic::PrefetchItem> items = prefetchlogic::parsePrintUris(
        QStringLiteral("'https://example.com/y.deb' y.deb notanumber SHA512:beef\n"
                       "'https://example.com/z.deb' z.deb 1.2MB\n"));
    check(items.size() == 2, "non numeric size still parsed");
    check(items.size() == 2 && items.at(0).size == 0, "non numeric size becomes 0");
    check(items.size() == 2 && items.at(0).hash == QStringLiteral("SHA512:beef"), "sha512 hash");
    check(items.size() == 2 && items.at(1).size == 0, "size with unit becomes 0");
}

static void testParseFiltering()
{
    check(prefetchlogic::parsePrintUris(QString()).isEmpty(), "empty stdout yields no item");

    const QString stdoutText = QStringLiteral(
        "'file:///var/cache/apt/archives/z.deb' z.deb 10 SHA256:aa\n"
        "'ftp://example.com/f.deb' f.deb 10 SHA256:bb\n"
        "'https://example.com/a.deb' sub/a.deb 10 SHA256:cc\n"
        "'https://example.com/b.deb' .. 10 SHA256:dd\n"
        "'https://example.com/c.deb'\n"
        "'https://example.com/d.deb' d.deb 10 SHA256:ee\n");
    const QVector<prefetchlogic::PrefetchItem> items = prefetchlogic::parsePrintUris(stdoutText);
    check(items.size() == 1, "only one usable entry survives filtering");
    check(items.size() == 1 && items.at(0).fileName == QStringLiteral("d.deb"),
          "surviving entry is the plain https one");
}

static void testShouldSkip()
{
    check(prefetchlogic::shouldSkip(QStringLiteral("a.deb"), 100, true),
          "cached with known size skips");
    check(prefetchlogic::shouldSkip(QStringLiteral("a.deb"), 0, true),
          "cached with unknown size skips");
    check(!prefetchlogic::shouldSkip(QStringLiteral("a.deb"), 100, false),
          "absent from cache does not skip");
    check(prefetchlogic::shouldSkip(QString(), 100, true), "empty file name skips");
}

static void testRenderAria2Input()
{
    QVector<prefetchlogic::PrefetchItem> items;
    prefetchlogic::PrefetchItem first;
    first.uri = QStringLiteral("https://example.com/a.deb");
    first.fileName = QStringLiteral("a.deb");
    first.size = 10;
    prefetchlogic::PrefetchItem second;
    second.uri = QStringLiteral("https://example.com/b.deb");
    second.fileName = QStringLiteral("b.deb");
    second.size = 20;
    items << first << second;

    const QString expected =
        QStringLiteral("https://example.com/a.deb\n  out=a.deb\n\n"
                       "https://example.com/b.deb\n  out=b.deb\n");
    check(prefetchlogic::renderAria2Input(items, QStringLiteral("/var/cache/apt/archives"))
              == expected,
          "aria2 input two entries with blank line");
    check(prefetchlogic::renderAria2Input(QVector<prefetchlogic::PrefetchItem>(),
                                          QStringLiteral("/var/cache/apt/archives"))
              .isEmpty(),
          "aria2 input empty for no items");

    QVector<prefetchlogic::PrefetchItem> one;
    one << first;
    check(prefetchlogic::renderAria2Input(one, QStringLiteral("/var/cache/apt/archives"))
              == QStringLiteral("https://example.com/a.deb\n  out=a.deb\n"),
          "aria2 input single entry");
}

static void testBuildPrefetchArgs()
{
    const QStringList args =
        prefetchlogic::buildPrefetchArgs(QStringLiteral("/var/cache/apt/archives"),
                                         QStringLiteral("/tmp/aria2-input.txt"));
    const QStringList expected{
        QStringLiteral("--no-conf=true"),
        QStringLiteral("--dir=/var/cache/apt/archives"),
        QStringLiteral("-i"),
        QStringLiteral("/tmp/aria2-input.txt"),
        QStringLiteral("--split=5"),
        QStringLiteral("--max-connection-per-server=5"),
        QStringLiteral("--min-split-size=1M"),
        QStringLiteral("--max-concurrent-downloads=5"),
        QStringLiteral("--file-allocation=none"),
        QStringLiteral("--auto-file-renaming=false"),
        QStringLiteral("--allow-overwrite=false"),
        QStringLiteral("--continue=true"),
        QStringLiteral("--summary-interval=0"),
        QStringLiteral("--console-log-level=warn"),
    };
    check(args == expected, "aria2 args exact");
    check(args.contains(QStringLiteral("--no-conf=true")), "aria2 no-conf present");
    check(args.contains(QStringLiteral("--dir=/var/cache/apt/archives")), "aria2 dir present");
    check(args.contains(QStringLiteral("-i"))
              && args.at(args.indexOf(QStringLiteral("-i")) + 1)
                     == QStringLiteral("/tmp/aria2-input.txt"),
          "aria2 -i followed by input file");
    check(args.contains(QStringLiteral("--allow-overwrite=false")), "aria2 no overwrite");
    check(args.contains(QStringLiteral("--continue=true")), "aria2 continue");
}

static void testPackageListArg()
{
    check(prefetchlogic::packageListArg({QStringLiteral("qemu-system-x86"),
                                         QStringLiteral("libvirt-clients")})
              == QStringLiteral("qemu-system-x86 libvirt-clients"),
          "space separated package list");
    check(prefetchlogic::packageListArg(QStringList()).isEmpty(), "empty list rejected");
    check(prefetchlogic::packageListArg({QStringLiteral("Qemu")}).isEmpty(),
          "uppercase rejected");
    check(prefetchlogic::packageListArg({QStringLiteral("qemu system")}).isEmpty(),
          "embedded space rejected");
    check(prefetchlogic::packageListArg({QStringLiteral("..")}).isEmpty(), "dot-dot rejected");
    check(prefetchlogic::packageListArg({QStringLiteral("a/b")}).isEmpty(), "slash rejected");
    check(prefetchlogic::packageListArg({QStringLiteral("-x")}).isEmpty(),
          "leading dash rejected");
    check(prefetchlogic::packageListArg({QString()}).isEmpty(), "empty element rejected");
    check(prefetchlogic::packageListArg({QStringLiteral("qemu-utils"), QStringLiteral("ovmf")})
              == QStringLiteral("qemu-utils ovmf"),
          "dash names accepted");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testParseNormal();
    testParseNoHash();
    testParseBadSize();
    testParseFiltering();
    testShouldSkip();
    testRenderAria2Input();
    testBuildPrefetchArgs();
    testPackageListArg();
    std::printf("%s: prefetchlogic %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
