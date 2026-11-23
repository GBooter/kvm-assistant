#include "base/osidentity.h"

#include <QCoreApplication>

#include <cstdio>

using namespace osidentity;
using xmlbuilder::OsFamily;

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

static bool hasLabel(const QString &label)
{
    for (const OsOption &option : curated()) {
        if (option.label == label)
            return true;
    }
    return false;
}

static void testCurated()
{
    const QVector<OsOption> options = curated();
    check(options.size() == 7, "curated has 7 options");
    check(hasLabel(QStringLiteral("deepin / UOS")), "curated deepin");
    check(hasLabel(QStringLiteral("Ubuntu")), "curated ubuntu");
    check(hasLabel(QStringLiteral("Windows 10")), "curated win10");
    check(hasLabel(QStringLiteral("Windows 11")), "curated win11");
    check(hasLabel(QStringLiteral("其他 Linux")), "curated other linux");
}

static void testHeuristics()
{
    check(detectFromIso(QStringLiteral("/tmp/win11.iso")).family == OsFamily::Windows11,
          "filename win11 -> Windows11");
    check(detectFromIso(QStringLiteral("/tmp/Windows 11 23H2.iso")).family == OsFamily::Windows11,
          "filename 'Windows 11' -> Windows11");
    check(detectFromIso(QStringLiteral("/tmp/win10.iso")).family == OsFamily::Windows10,
          "filename win10 -> Windows10");
    check(detectFromIso(QStringLiteral("/tmp/deepin-25.3.iso")).family == OsFamily::Linux,
          "filename deepin -> Linux");
    check(detectFromIso(QStringLiteral("/tmp/ubuntu-26.04.iso")).family == OsFamily::Linux,
          "filename ubuntu -> Linux");
    const OsOption unknown = detectFromIso(QStringLiteral("/tmp/unknown.iso"));
    check(unknown.family == OsFamily::Linux && unknown.label == QStringLiteral("其他 Linux"),
          "unknown -> other linux fallback");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testCurated();
    testHeuristics();
    std::printf("%s: osidentity %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
