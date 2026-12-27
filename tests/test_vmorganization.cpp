#include "base/vmorganization.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

#include <cstdio>

using namespace vmorg;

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

static void testRoundTrip()
{
    Data data;
    data.folders << Folder{QStringLiteral("开发环境"), QStringLiteral("#0d9488")}
                 << Folder{QStringLiteral("测试机"), QString()};
    data.assignments.insert(QStringLiteral("vm-a"), QStringLiteral("开发环境"));
    data.assignments.insert(QStringLiteral("vm-b"), QStringLiteral("测试机"));
    data.order << QStringLiteral("vm-b") << QStringLiteral("vm-a") << QStringLiteral("vm-c");
    data.favorites << QStringLiteral("vm-a") << QStringLiteral("vm-c");

    const QJsonObject root = toJson(data);
    check(root.value(QStringLiteral("version")).toInt() == 1, "version written");
    check(root.value(QStringLiteral("folders")).toArray().size() == 2, "folders written");
    check(root.value(QStringLiteral("order")).toArray().size() == 3, "order written");
    check(root.value(QStringLiteral("favorites")).toArray().size() == 2, "favorites written");

    Data back;
    check(fromJson(root, &back), "fromJson ok");
    check(back.folders.size() == 2, "folders count roundtrip");
    check(back.folders.at(0).name == QStringLiteral("开发环境"), "folder name roundtrip");
    check(back.folders.at(0).color == QLatin1String("#0d9488"), "folder color roundtrip");
    check(back.assignments.value(QStringLiteral("vm-a")) == QStringLiteral("开发环境"),
          "assignment roundtrip");
    check(back.order == data.order, "order roundtrip");
    check(back.favorites == data.favorites, "favorites roundtrip");

    // 同级重名校验：不同父级下允许同名；同一父级下拒绝；旧版 parent 名称可迁移为 id。
    Data siblings;
    Folder rootA;
    rootA.name = QStringLiteral("A");
    rootA.id = QStringLiteral("A");
    Folder childA;
    childA.name = QStringLiteral("X");
    childA.id = QStringLiteral("X");
    childA.parent = QStringLiteral("A");
    Folder rootB;
    rootB.name = QStringLiteral("B");
    rootB.id = QStringLiteral("B");
    siblings.folders << rootA << childA << rootB;
    check(validateFolderName(QStringLiteral("X"), siblings.folders).isEmpty(),
          "same name under another parent allowed");
    check(!validateFolderName(QStringLiteral("X"), siblings.folders, QStringLiteral("A")).isEmpty(),
          "duplicate sibling under same parent rejected");
    {
        QJsonObject legacy;
        legacy.insert(QStringLiteral("version"), 1);
        QJsonArray fs;
        QJsonObject p;
        p.insert(QStringLiteral("name"), QStringLiteral("父"));
        p.insert(QStringLiteral("color"), QString());
        QJsonObject c;
        c.insert(QStringLiteral("name"), QStringLiteral("子"));
        c.insert(QStringLiteral("color"), QString());
        c.insert(QStringLiteral("parent"), QStringLiteral("父"));
        fs.append(p);
        fs.append(c);
        legacy.insert(QStringLiteral("folders"), fs);
        Data legacyBack;
        check(fromJson(legacy, &legacyBack), "legacy parent name json ok");
        check(legacyBack.folders.size() == 2, "legacy folders count");
        check(legacyBack.folders.at(0).id == QStringLiteral("父"), "legacy id fallback name");
        check(legacyBack.folders.at(1).parent == QStringLiteral("父"),
              "legacy parent name normalized to id");
    }

    // 嵌套文件夹 parent 字段往返；旧数据缺 parent 时回退顶层。
    Data nested;
    Folder top;
    top.name = QStringLiteral("父级");
    Folder child;
    child.name = QStringLiteral("子级");
    child.parent = QStringLiteral("父级");
    nested.folders << top << child;
    Data nestedBack;
    check(fromJson(toJson(nested), &nestedBack), "nested json ok");
    check(nestedBack.folders.size() == 2, "nested folders count");
    check(nestedBack.folders.at(0).parent.isEmpty(), "top folder parent empty");
    check(nestedBack.folders.at(1).parent == QStringLiteral("父级"), "subfolder parent roundtrip");

    // 空字符串不应落盘。
    Data withEmpty;
    withEmpty.order << QString() << QStringLiteral("vm-x");
    const QJsonArray cleanOrder = toJson(withEmpty).value(QStringLiteral("order")).toArray();
    check(cleanOrder.size() == 1, "empty name skipped in order");
}

static void testValidation()
{
    QVector<Folder> existing;
    existing << Folder{QStringLiteral("开发环境"), QString()};
    check(validateFolderName(QString(), existing).isEmpty() == false, "empty name rejected");
    check(validateFolderName(QStringLiteral("   "), existing).isEmpty() == false,
          "blank name rejected");
    check(validateFolderName(QStringLiteral("未分类"), existing).isEmpty() == false,
          "reserved name rejected");
    check(validateFolderName(QStringLiteral("开发环境"), existing).isEmpty() == false,
          "duplicate name rejected");
    check(validateFolderName(QStringLiteral("新文件夹"), existing).isEmpty(),
          "valid name accepted");
}

static void testStore()
{
    QTemporaryDir dir;
    check(dir.isValid(), "temp dir ok");
    const QString path = dir.path() + QStringLiteral("/org.json");
    Store store(path);

    Data loaded = store.load();
    check(loaded.folders.isEmpty() && loaded.order.isEmpty(), "missing file -> empty data");

    Data data;
    data.folders << Folder{QStringLiteral("演示"), QStringLiteral("#f59e0b")};
    data.order << QStringLiteral("vm-1") << QStringLiteral("vm-2");
    check(store.save(data), "save ok");

    loaded = store.load();
    check(loaded.folders.size() == 1, "load folder count");
    check(loaded.order.size() == 2 && loaded.order.first() == QLatin1String("vm-1"),
          "load order");

    // 非法 JSON 不应崩溃，返回空数据。
    QFile bad(path);
    check(bad.open(QIODevice::WriteOnly | QIODevice::Truncate), "open bad file");
    bad.write("not-json");
    bad.close();
    loaded = store.load();
    check(loaded.folders.isEmpty(), "invalid json -> empty data");
}

// B6：旧版 JSON 无 favorites 字段，加载应成功且常用为空（向后兼容）。
static void testFavoritesBackwardCompat()
{
    const QByteArray legacy = R"({"version":1,
        "folders":[{"name":"生产环境","color":"#0d9488"}],
        "assignments":{"vm-a":"生产环境"},
        "order":["vm-a","vm-b"]})";
    const QJsonObject root = QJsonDocument::fromJson(legacy).object();
    Data out;
    check(fromJson(root, &out), "legacy json (no favorites) loads");
    check(out.folders.size() == 1, "legacy folders preserved");
    check(out.favorites.isEmpty(), "legacy json -> empty favorites");

    // favorites 中重复/空项应被去重与忽略。
    const QJsonObject dup = QJsonDocument::fromJson(
        R"({"favorites":["vm-a","vm-a","",  "vm-b"]})").object();
    Data dedup;
    check(fromJson(dup, &dedup), "dup favorites json loads");
    check(dedup.favorites.size() == 2, "favorites dedup + empty skipped");
}

static void testRenameMigration()
{
    Data data;
    data.folders << Folder{QStringLiteral("生产"), QString()};
    data.assignments.insert(QStringLiteral("vm-old"), QStringLiteral("生产"));
    data.order << QStringLiteral("vm-other") << QStringLiteral("vm-old");
    data.favorites << QStringLiteral("vm-old");

    renameDomain(&data, QStringLiteral("vm-old"), QStringLiteral("vm-new"));
    check(data.assignments.value(QStringLiteral("vm-new")) == QStringLiteral("生产"),
          "rename keeps folder assignment");
    check(!data.assignments.contains(QStringLiteral("vm-old")), "rename drops old key");
    check(data.order.indexOf(QStringLiteral("vm-new")) == 1, "rename keeps order slot");
    check(data.favorites.contains(QStringLiteral("vm-new"))
              && !data.favorites.contains(QStringLiteral("vm-old")),
          "rename migrates favorites");

    // 未归类/未在顺序表中的虚拟机改名不应凭空产生条目。
    Data untouched;
    renameDomain(&untouched, QStringLiteral("vm-x"), QStringLiteral("vm-y"));
    check(untouched.assignments.isEmpty() && untouched.order.isEmpty(),
          "rename of unknown vm is a no-op");

    // 空值保护。
    Data guard = data;
    renameDomain(&guard, QString(), QStringLiteral("vm-z"));
    renameDomain(&guard, QStringLiteral("vm-new"), QString());
    check(guard.order.size() == 2, "empty rename args ignored");
}

int main(int argc, char *argv[])
{
    Q_UNUSED(argc)
    Q_UNUSED(argv)
    testRoundTrip();
    testValidation();
    testStore();
    testFavoritesBackwardCompat();
    testRenameMigration();
    std::printf("%s: vmorganization %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
