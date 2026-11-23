#include "base/snapshotlogic.h"

#include <QCoreApplication>
#include <QDateTime>

#include <cstdio>

using namespace snapshotlogic;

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

static libvirtdata::SnapshotInfo info(const QString &name, const QString &parent,
                                      bool current = false)
{
    libvirtdata::SnapshotInfo value;
    value.name = name;
    value.parent = parent;
    value.current = current;
    value.createdAt = QDateTime::fromSecsSinceEpoch(1700000000);
    return value;
}

static void testBuildTree()
{
    const QVector<libvirtdata::SnapshotInfo> flat{
        info(QStringLiteral("s1"), QString(), true),
        info(QStringLiteral("s2"), QStringLiteral("s1")),
        info(QStringLiteral("s3"), QStringLiteral("s1")),
    };
    const QVector<Node> tree = buildTree(flat);
    check(tree.size() == 1, "one root");
    check(tree.first().info.name == QLatin1String("s1"), "root is s1");
    check(tree.first().children.size() == 2, "s1 has two children");
    check(tree.first().children.at(0).info.name == QLatin1String("s2"), "first child s2");
    check(tree.first().children.at(1).info.name == QLatin1String("s3"), "second child s3");

    QStringList orphans;
    const QVector<libvirtdata::SnapshotInfo> broken{
        info(QStringLiteral("x"), QStringLiteral("missing")),
    };
    const QVector<Node> brokenTree = buildTree(broken, &orphans);
    check(brokenTree.size() == 1, "orphan promoted to root");
    check(orphans == QStringList{QStringLiteral("x")}, "orphan recorded");
}

static void testSnapshotXml()
{
    const QString xml = snapshotXml(QStringLiteral("s1"), QStringLiteral("a<b&c"), false);
    check(xml.contains(QStringLiteral("<name>s1</name>")), "name in xml");
    check(xml.contains(QStringLiteral("a&lt;b&amp;c")), "description escaped");
    check(!xml.contains(QStringLiteral("memory")), "no memory element by default");

    const QString withMemory = snapshotXml(QStringLiteral("s2"), QString(), true);
    check(withMemory.contains(QStringLiteral("<memory snapshot='internal'/>")),
          "memory element present");
    check(!withMemory.contains(QStringLiteral("<description>")), "empty description omitted");
}

static void testNameError()
{
    const QStringList existing{QStringLiteral("s1")};
    check(nameError(QStringLiteral("ok-name"), existing).isEmpty(), "valid name accepted");
    check(!nameError(QString(), existing).isEmpty(), "empty rejected");
    check(!nameError(QString(129, QLatin1Char('a')), existing).isEmpty(), "too long rejected");
    check(!nameError(QStringLiteral("a/b"), existing).isEmpty(), "slash rejected");
    check(!nameError(QStringLiteral("s1"), existing).isEmpty(), "duplicate rejected");
    check(nameError(QStringLiteral("  s1  "), existing).contains(QStringLiteral("已存在")),
          "trimmed duplicate rejected");
}

static void testWarnings()
{
    libvirtdata::SnapshotInfo value = info(QStringLiteral("s1"), QString(), true);
    check(deleteWarning(value, 0).contains(QStringLiteral("当前快照")),
          "current deletion warns fallback");
    check(deleteWarning(value, 2).contains(QStringLiteral("提升挂接")),
          "child deletion explains lift");
    check(deleteWarning(value, 2).contains(QStringLiteral("2")), "child count in warning");

    check(revertWarning(false, true).contains(QStringLiteral("关机")),
          "disk-only revert warns shutdown");
    check(revertWarning(true, true).contains(QStringLiteral("运行状态")),
          "memory revert restores running state");
    check(revertWarning(false, false).contains(QStringLiteral("覆盖")),
          "shutoff revert warns overwrite");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testBuildTree();
    testSnapshotXml();
    testNameError();
    testWarnings();
    std::printf("%s: snapshotlogic %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
