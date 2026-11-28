#include "base/downloadlogic.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>

#include <cstdio>

// 断言式单元测试：ISO 库 URL 下载纯逻辑（不触网、不启动 aria2c）。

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

static void testIsSupportedUrl()
{
    check(downloadlogic::isSupportedUrl(QStringLiteral("https://example.com/a.iso")),
          "https accepted");
    check(downloadlogic::isSupportedUrl(QStringLiteral("http://example.com/a.iso")),
          "http accepted");
    check(downloadlogic::isSupportedUrl(QStringLiteral("HTTPS://example.com/a.iso")),
          "uppercase https accepted");
    check(!downloadlogic::isSupportedUrl(QString()), "empty rejected");
    check(!downloadlogic::isSupportedUrl(QStringLiteral("file:///tmp/a.iso")),
          "file scheme rejected");
    check(!downloadlogic::isSupportedUrl(QStringLiteral("ftp://example.com/a.iso")),
          "ftp scheme rejected");
    check(!downloadlogic::isSupportedUrl(QStringLiteral("https://example.com/a b.iso")),
          "space rejected");
    check(!downloadlogic::isSupportedUrl(QStringLiteral("https://example.com/a\nb.iso")),
          "newline rejected");
    check(!downloadlogic::isSupportedUrl(QStringLiteral(" https://example.com/a.iso")),
          "leading space rejected");
}

static void testSuggestedFileName()
{
    check(downloadlogic::suggestedFileName(
              QStringLiteral("https://example.com/iso/ubuntu-24.04.iso"))
              == QStringLiteral("ubuntu-24.04.iso"),
          "last path segment used");
    check(downloadlogic::suggestedFileName(
              QStringLiteral("https://example.com/iso/My%20Disk.iso"))
              == QStringLiteral("My Disk.iso"),
          "percent decoding");
    check(downloadlogic::suggestedFileName(
              QStringLiteral("https://example.com/iso/x.iso?token=abc"))
              == QStringLiteral("x.iso"),
          "query string stripped");
    check(downloadlogic::suggestedFileName(QStringLiteral("https://example.com/dir/"))
              == QStringLiteral("download.iso"),
          "trailing slash fallback");
    check(downloadlogic::suggestedFileName(QStringLiteral("https://example.com"))
              == QStringLiteral("download.iso"),
          "no path fallback");
    check(downloadlogic::suggestedFileName(QString()) == QStringLiteral("download.iso"),
          "empty url fallback");
    check(downloadlogic::suggestedFileName(
              QStringLiteral("https://example.com/..%2Fevil.iso"))
              == QStringLiteral("download.iso"),
          "decoded slash rejected");
    check(downloadlogic::suggestedFileName(QStringLiteral("https://example.com/a..b.iso"))
              == QStringLiteral("download.iso"),
          "dot dot rejected");
}

static void testBuildAria2Args()
{
    downloadlogic::DownloadOptions options;
    options.dir = QStringLiteral("/tmp/kvm-assistant-dl/test");
    options.rpcPort = 6810;
    options.rpcSecret = QStringLiteral("abc123");

    const QStringList base = downloadlogic::buildAria2Args(options);
    check(!base.isEmpty(), "base args non-empty");
    const QStringList required{
        QStringLiteral("--no-conf=true"),
        QStringLiteral("--enable-rpc=true"),
        QStringLiteral("--rpc-listen-all=false"),
        QStringLiteral("--rpc-allow-origin-all=false"),
        QStringLiteral("--rpc-listen-port=6810"),
        QStringLiteral("--rpc-secret=abc123"),
        QStringLiteral("--dir=/tmp/kvm-assistant-dl/test"),
        QStringLiteral("--continue=true"),
        QStringLiteral("--split=5"),
        QStringLiteral("--max-connection-per-server=5"),
        QStringLiteral("--min-split-size=1M"),
        QStringLiteral("--max-concurrent-downloads=1"),
        QStringLiteral("--file-allocation=none"),
        QStringLiteral("--allow-overwrite=false"),
        QStringLiteral("--auto-file-renaming=false"),
        QStringLiteral("--remote-time=true"),
        QStringLiteral("--summary-interval=0"),
        QStringLiteral("--console-log-level=warn"),
    };
    for (const QString &arg : required)
        check(base.contains(arg), "required aria2 arg present");

    bool hasChecksum = false;
    for (const QString &arg : base) {
        if (arg.startsWith(QStringLiteral("--checksum="))
            || arg == QLatin1String("--check-integrity=true"))
            hasChecksum = true;
    }
    check(!hasChecksum, "no checksum args without sha256");

    const QString validSha =
        QStringLiteral("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef");
    options.checksumSha256 = validSha;
    const QStringList checked = downloadlogic::buildAria2Args(options);
    check(checked.contains(QStringLiteral("--checksum=sha-256=") + validSha),
          "checksum arg appended");
    check(checked.contains(QStringLiteral("--check-integrity=true")),
          "integrity check enabled with checksum");

    options.checksumSha256 = QStringLiteral("abc");
    check(downloadlogic::buildAria2Args(options).isEmpty(), "short checksum rejected");
    options.checksumSha256 = validSha.left(63);
    check(downloadlogic::buildAria2Args(options).isEmpty(), "63 hex rejected");
    options.checksumSha256 = validSha + QLatin1Char('a');
    check(downloadlogic::buildAria2Args(options).isEmpty(), "65 hex rejected");
    options.checksumSha256 = QString(64, QLatin1Char('g'));
    check(downloadlogic::buildAria2Args(options).isEmpty(), "non hex rejected");
}

static void testParseTellStatus()
{
    const QByteArray active =
        R"({"id":"x","jsonrpc":"2.0","result":{"completedLength":"524288",)"
        R"("totalLength":"1048576","downloadSpeed":"2048","status":"active"}})";
    const downloadlogic::DownloadProgress progress = downloadlogic::parseTellStatus(active);
    check(progress.completed == 524288, "completed parsed");
    check(progress.total == 1048576, "total parsed");
    check(progress.percent == 50, "percent computed");
    check(progress.status == QStringLiteral("active"), "status parsed");
    check(progress.speed.contains(QStringLiteral("KiB/s")), "speed formatted");

    const QByteArray bare =
        R"({"completedLength":"2","totalLength":"3","downloadSpeed":"0","status":"active"})";
    check(downloadlogic::parseTellStatus(bare).percent == 67, "percent rounded");

    const downloadlogic::DownloadProgress missing =
        downloadlogic::parseTellStatus(R"({"result":{"status":"paused"}})");
    check(missing.completed == 0 && missing.total == 0, "missing lengths zero");
    check(missing.percent == 0, "missing lengths percent zero");
    check(missing.status == QStringLiteral("paused"), "status still parsed");

    const downloadlogic::DownloadProgress invalid = downloadlogic::parseTellStatus(
        R"({"result":{"completedLength":"abc","totalLength":"x","downloadSpeed":null,)"
        R"("status":"error"}})");
    check(invalid.completed == 0 && invalid.total == 0, "invalid numbers zero");
    check(invalid.percent == 0, "invalid numbers percent zero");

    const downloadlogic::DownloadProgress zeroTotal = downloadlogic::parseTellStatus(
        R"({"result":{"completedLength":"100","totalLength":"0","status":"active"}})");
    check(zeroTotal.percent == 0, "zero total no div by zero");

    const downloadlogic::DownloadProgress overflow = downloadlogic::parseTellStatus(
        R"({"result":{"completedLength":"200","totalLength":"100","status":"active"}})");
    check(overflow.percent == 100, "percent clamped to 100");

    check(downloadlogic::parseTellStatus(QByteArray("not json")).percent == 0,
          "non json tolerated");
}

static void testMapDownloadError()
{
    check(downloadlogic::mapDownloadError(QStringLiteral("3"), QString())
              .contains(QStringLiteral("404")),
          "code 3 hints 404");
    check(downloadlogic::mapDownloadError(QStringLiteral("9"), QString())
              .contains(QStringLiteral("磁盘")),
          "code 9 hints disk");
    check(downloadlogic::mapDownloadError(QStringLiteral("13"), QString())
              .contains(QStringLiteral("已存在")),
          "code 13 hints exists");
    check(downloadlogic::mapDownloadError(QStringLiteral("19"), QString())
              .contains(QStringLiteral("解析")),
          "code 19 hints dns");
    check(downloadlogic::mapDownloadError(QStringLiteral("22"), QString())
              .contains(QStringLiteral("响应")),
          "code 22 hints response");
    check(downloadlogic::mapDownloadError(QStringLiteral("24"), QString())
              .contains(QStringLiteral("鉴权")),
          "code 24 hints auth");

    check(downloadlogic::mapDownloadError(QStringLiteral("42"), QStringLiteral("boom"))
              == QStringLiteral("下载失败：boom"),
          "unknown code falls back with message");
    check(downloadlogic::mapDownloadError(QStringLiteral("42"), QString())
              == QStringLiteral("下载失败：未知错误"),
          "unknown code empty message fallback");
}

static void testAddUriParams()
{
    const QJsonArray params =
        downloadlogic::addUriParams(QStringLiteral("https://example.com/a.iso"),
                                    QStringLiteral("a.iso"));
    check(params.size() == 2, "addUri params size");
    check(params.at(0).isArray(), "uris is array (aria2 requires array)");
    check(params.at(0).toArray().size() == 1
              && params.at(0).toArray().at(0).toString()
                     == QStringLiteral("https://example.com/a.iso"),
          "uris carries url");
    check(params.at(1).toObject().value(QStringLiteral("out")).toString()
              == QStringLiteral("a.iso"),
          "out option carries file name");

    const QJsonArray noName =
        downloadlogic::addUriParams(QStringLiteral("https://example.com/b.iso"), QString());
    check(noName.size() == 2 && noName.at(1).toObject().isEmpty(),
          "empty file name yields empty options");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testIsSupportedUrl();
    testSuggestedFileName();
    testBuildAria2Args();
    testAddUriParams();
    testParseTellStatus();
    testMapDownloadError();
    std::printf("%s: downloadlogic %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
