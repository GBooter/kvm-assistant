#include "view/configtransaction.h"

#include <QCoreApplication>

#include <cstdio>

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

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    ConfigTransaction tx;
    check(!tx.isDirty(), "empty transaction is clean");
    check(tx.previewText() == QStringLiteral("无未应用修改"), "empty preview");

    tx.setApplied(QStringLiteral("vcpu"), QStringLiteral("CPU 核心数"), QStringLiteral("2"));
    tx.setApplied(QStringLiteral("memory"), QStringLiteral("内存"), QStringLiteral("4096"));
    check(!tx.isDirty(), "applied values are clean");
    check(tx.appliedValue(QStringLiteral("vcpu")) == QLatin1String("2"), "applied value");

    tx.setPending(QStringLiteral("vcpu"), QStringLiteral("2"));
    check(!tx.isDirty(), "same pending value is not dirty");

    tx.setPending(QStringLiteral("vcpu"), QStringLiteral("4"));
    check(tx.isDirty(), "changed pending value is dirty");
    check(tx.dirtyKeys() == QStringList{QStringLiteral("vcpu")}, "dirty key list");
    check(tx.pendingValue(QStringLiteral("vcpu")) == QLatin1String("4"), "pending value");
    check(tx.previewText().contains(QStringLiteral("CPU 核心数：2 → 4")), "preview text");

    tx.revert();
    check(!tx.isDirty(), "revert clears dirty");
    check(tx.pendingValue(QStringLiteral("vcpu")) == QLatin1String("2"), "revert restores value");

    tx.setPending(QStringLiteral("memory"), QStringLiteral("8192"));
    tx.setPending(QStringLiteral("unknown"), QStringLiteral("x"));
    check(tx.dirtyKeys().size() == 2, "two dirty keys");
    check(tx.previewText().contains(QStringLiteral("unknown")), "unknown key label fallback");
    tx.markApplied();
    check(!tx.isDirty(), "markApplied clears dirty");
    check(tx.appliedValue(QStringLiteral("memory")) == QLatin1String("8192"),
          "markApplied commits value");

    tx.clear();
    check(!tx.hasKey(QStringLiteral("vcpu")), "clear removes entries");

    std::printf("%s: configtransaction %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
