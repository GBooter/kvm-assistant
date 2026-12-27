#include "base/mirrorlogic.h"

#include <QCoreApplication>

#include <cstdio>

// 断言式单元测试：镜像择优纯逻辑（不触网、不读写系统文件）。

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

static void testCandidates()
{
    const QVector<mirrorlogic::MirrorInfo> mirrors = mirrorlogic::candidateMirrors();
    check(mirrors.size() == 4, "four candidate mirrors");
    check(mirrors.size() == 4
              && mirrors.at(0).id == QStringLiteral("official")
              && mirrors.at(1).id == QStringLiteral("ustc")
              && mirrors.at(2).id == QStringLiteral("huawei")
              && mirrors.at(3).id == QStringLiteral("tuna"),
          "candidate order official/ustc/huawei/tuna");
    check(mirrors.size() == 4
              && mirrors.at(0).baseUrl
                     == QStringLiteral("https://community-packages.deepin.com/beige")
              && mirrors.at(1).baseUrl
                     == QStringLiteral("https://mirrors.ustc.edu.cn/deepin/beige")
              && mirrors.at(2).baseUrl
                     == QStringLiteral("https://repo.huaweicloud.com/deepin/beige")
              && mirrors.at(3).baseUrl
                     == QStringLiteral("https://mirrors.tuna.tsinghua.edu.cn/deepin/beige"),
          "candidate base urls fixed");
}

static void testAllowedBase()
{
    for (const mirrorlogic::MirrorInfo &mirror : mirrorlogic::candidateMirrors())
        check(mirrorlogic::isAllowedMirrorBase(mirror.baseUrl), "candidate base allowed");

    check(!mirrorlogic::isAllowedMirrorBase(QStringLiteral("http://community-packages.deepin.com/beige")),
          "http rejected");
    check(!mirrorlogic::isAllowedMirrorBase(
              QStringLiteral("https://community-packages.deepin.com/beige ")),
          "trailing space rejected");
    check(!mirrorlogic::isAllowedMirrorBase(
              QStringLiteral(" https://community-packages.deepin.com/beige")),
          "leading space rejected");
    check(!mirrorlogic::isAllowedMirrorBase(QStringLiteral("https://mirrors.aliyun.com/deepin/beige")),
          "unknown host rejected");
    check(!mirrorlogic::isAllowedMirrorBase(
              QStringLiteral("https://community-packages.deepin.com/beige/")),
          "trailing slash rejected");
    check(!mirrorlogic::isAllowedMirrorBase(
              QStringLiteral("https://community-packages.deepin.com/beige?x=1")),
          "query string rejected");
    check(!mirrorlogic::isAllowedMirrorBase(QString()), "empty base rejected");
}

static void testUrls()
{
    const QString base = QStringLiteral("https://mirrors.ustc.edu.cn/deepin/beige");
    check(mirrorlogic::inReleaseUrl(base)
              == QStringLiteral("https://mirrors.ustc.edu.cn/deepin/beige/dists/crimson/InRelease"),
          "InRelease url");
    check(mirrorlogic::packagesIndexUrl(base)
              == QStringLiteral("https://mirrors.ustc.edu.cn/deepin/beige"
                                "/dists/crimson/main/binary-amd64/Packages.gz"),
          "Packages.gz url");
}

static void testRewrite()
{
    const QString base = QStringLiteral("https://mirrors.ustc.edu.cn/deepin/beige");
    const QString input =
        QStringLiteral("# deepin sources\n"
                       "deb https://community-packages.deepin.com/beige crimson main contrib non-free\n"
                       "deb-src https://community-packages.deepin.com/beige crimson main\n"
                       "deb https://example.com/debian bookworm main\n"
                       "# deb https://old.example/beige crimson main\n"
                       "\n");
    const QString expected =
        QStringLiteral("# deepin sources\n"
                       "deb https://mirrors.ustc.edu.cn/deepin/beige/ crimson main contrib non-free\n"
                       "deb-src https://mirrors.ustc.edu.cn/deepin/beige/ crimson main\n"
                       "deb https://example.com/debian bookworm main\n"
                       "# deb https://old.example/beige crimson main\n"
                       "\n");
    check(mirrorlogic::rewriteSourcesList(input, base) == expected,
          "rewrite keeps suite/components/comments and trailing newline");

    // 缩进保留。
    const QString indented = QStringLiteral("  deb https://community-packages.deepin.com/beige crimson main");
    check(mirrorlogic::rewriteSourcesList(indented, base)
              == QStringLiteral("  deb https://mirrors.ustc.edu.cn/deepin/beige/ crimson main"),
          "rewrite preserves indentation");

    // 非白名单 base 一律拒绝（返回空串），避免任意 URL 写入 sources.list。
    check(mirrorlogic::rewriteSourcesList(input, QStringLiteral("https://evil.example/beige")).isEmpty(),
          "rewrite rejects non-whitelisted base");
    check(mirrorlogic::rewriteSourcesList(input, QStringLiteral("http://mirrors.ustc.edu.cn/deepin/beige"))
              .isEmpty(),
          "rewrite rejects http base");

    // 没有任何 crimson 行时必须返回空串，避免 helper 原样写回并报告“切换成功”。
    const QString noCrimson =
        QStringLiteral("deb https://example.com/debian bookworm main\n");
    check(mirrorlogic::rewriteSourcesList(noCrimson, base).isEmpty(),
          "rewrite returns empty when sources.list has no crimson source");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testCandidates();
    testAllowedBase();
    testUrls();
    testRewrite();
    std::printf("%s: mirrorlogic %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
