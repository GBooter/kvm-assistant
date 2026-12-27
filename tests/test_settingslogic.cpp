#include "base/settingslogic.h"

#include <QDir>

#include <cstdio>

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char *what)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

int main()
{
    // 规范化：去空白、去空项、折叠 ..
    check(settingslogic::normalizedDir(QStringLiteral("  /a/b/../c  "))
              == QLatin1String("/a/c"),
          "normalizedDir cleans path");
    check(settingslogic::normalizedDir(QStringLiteral("   ")).isEmpty(),
          "normalizedDir drops blank");

    // 合并：默认 → 配置 → 遗留，去重且保序
    const QStringList merged = settingslogic::mergeScanDirs(
        {QStringLiteral("/home/u/Downloads"), QStringLiteral("/home/u/桌面")},
        {QStringLiteral("/home/u/Downloads"), QStringLiteral("/data/iso")},
        {QStringLiteral("/data/iso"), QStringLiteral("/legacy")});
    check(merged.size() == 4, "mergeScanDirs dedupes");
    check(merged.at(0) == QLatin1String("/home/u/Downloads"), "merge keeps default first");
    check(merged.at(2) == QLatin1String("/data/iso"), "merge keeps configured order");
    check(merged.at(3) == QLatin1String("/legacy"), "merge appends legacy");

    // ISO 起始目录：存在用配置，不存在回退
    const QString existing = QDir::tempPath();
    const QString fallback = QDir::homePath();
    check(settingslogic::isoStartDir(existing, fallback) == existing,
          "isoStartDir uses existing configured dir");
    check(settingslogic::isoStartDir(QStringLiteral("/nonexistent-kvm-assistant"),
                                     fallback)
              == fallback,
          "isoStartDir falls back when missing");
    check(settingslogic::isoStartDir(QString(), fallback) == fallback,
          "isoStartDir falls back when empty");

    // 默认池：配置可用 → 配置；否则 default；再否则首项
    const QStringList pools{QStringLiteral("default"), QStringLiteral("data")};
    check(settingslogic::resolveDefaultPool(QStringLiteral("data"), pools)
              == QLatin1String("data"),
          "resolveDefaultPool prefers configured");
    check(settingslogic::resolveDefaultPool(QStringLiteral("missing"), pools)
              == QLatin1String("default"),
          "resolveDefaultPool falls back to default");
    check(settingslogic::resolveDefaultPool(QStringLiteral("missing"),
                                            {QStringLiteral("pool-a")})
              == QLatin1String("pool-a"),
          "resolveDefaultPool falls back to first");
    check(settingslogic::resolveDefaultPool(QString(), QStringList()).isEmpty(),
          "resolveDefaultPool empty when no pool");

    // 设置页文本解析：每行一个，空行与重复忽略
    const QStringList parsed = settingslogic::parseScanDirs(
        QStringLiteral("/data/iso\n\n  /data/iso  \n/legacy\n"));
    check(parsed.size() == 2, "parseScanDirs drops blanks and duplicates");
    check(parsed.at(0) == QLatin1String("/data/iso"), "parseScanDirs keeps order");
    check(parsed.at(1) == QLatin1String("/legacy"), "parseScanDirs keeps second");

    // 规范化扫描目录：去空、cleanPath、去重、保序
    const QStringList normalized = settingslogic::normalizeScanDirs(
        {QStringLiteral("  /data/iso/  "), QString(), QStringLiteral("/data/iso"),
         QStringLiteral("/data/a/../b")});
    check(normalized.size() == 2, "normalizeScanDirs drops blanks/duplicates");
    check(normalized.at(0) == QLatin1String("/data/iso"), "normalizeScanDirs cleans path");
    check(normalized.at(1) == QLatin1String("/data/b"), "normalizeScanDirs collapses ..");

    // 生效扫描目录（唯一来源）：配置非空优先，不再隐式追加默认目录
    const QStringList defaults{QStringLiteral("/home/u/Downloads"), QStringLiteral("/home/u/桌面")};
    const QStringList legacy{QStringLiteral("/legacy/iso")};
    const QStringList configured{QStringLiteral("/data/iso")};
    check(settingslogic::effectiveScanDirs(configured, legacy, defaults, false)
              == configured,
          "effectiveScanDirs uses configured first without defaults");
    check(settingslogic::effectiveScanDirs(configured, legacy, defaults, true)
              == configured,
          "effectiveScanDirs configured wins even after initialization");
    // 已显式保存（含删空）：空列表不再回退默认
    check(settingslogic::effectiveScanDirs({}, legacy, defaults, true).isEmpty(),
          "effectiveScanDirs explicit empty stays empty");
    // 尚未初始化：旧版遗留目录优先，其次首次默认目录（可见行）
    check(settingslogic::effectiveScanDirs({}, legacy, defaults, false)
              == QStringList{QStringLiteral("/legacy/iso")},
          "effectiveScanDirs migrates legacy dirs before initialization");
    check(settingslogic::effectiveScanDirs({}, {}, defaults, false) == defaults,
          "effectiveScanDirs falls back to defaults on first run");

    std::fprintf(stderr, "%s: settingslogic %d checks, %d failures\n",
                 failures == 0 ? "PASS" : "FAIL", checks, failures);
    return failures == 0 ? 0 : 1;
}
