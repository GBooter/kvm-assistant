// B5 存储/ISO 视图改版的源码级断言测试。
// 这两个页面依赖 isodownloader 等较重组件，未纳入 ui-matrix 链接；本测试以
// "代码级 review 自动化"方式锁定 B5 的关键约束：搜索/排序/收藏控件存在、
// 收藏持久化键、以及过滤排序后按 UserRole 找回选中项（不再用行号直接索引）。

#include <QFile>
#include <QString>

#include <cstdio>

namespace {

int checks = 0;
int failures = 0;

void check(bool ok, const char *what)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what);
    }
}

QString readSource(const char *rel)
{
    QFile file(QString::fromUtf8(KVM_ASSISTANT_SOURCE_DIR) + QString::fromUtf8(rel));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return QString();
    return QString::fromUtf8(file.readAll());
}

} // namespace

int main(int, char **)
{
    const QString storage = readSource("/src/ui/storagepage.cpp");
    const QString iso = readSource("/src/ui/isolibrarypage.cpp");
    check(!storage.isEmpty(), "storagepage.cpp readable");
    check(!iso.isEmpty(), "isolibrarypage.cpp readable");

    // 存储页：搜索 / 排序 / 收藏控件 + 主从布局仍在。
    check(storage.contains(QStringLiteral("poolSearch")), "storage search box");
    check(storage.contains(QStringLiteral("poolSort")), "storage sort combo");
    check(storage.contains(QStringLiteral("poolFavorite")), "storage favorite button");
    check(storage.contains(QStringLiteral("applyPoolView")), "storage view rebuild on filter/sort");
    check(storage.contains(QStringLiteral("storage/favoritePools")), "storage favorites persisted");
    check(storage.contains(QStringLiteral("QSplitter")) || storage.contains(QStringLiteral("splitter")),
          "storage master-detail layout retained");
    // selectedPool 以 UserRole(name) 找回，而非 m_pools.at(row)。
    check(storage.contains(QStringLiteral("data(Qt::UserRole).toString()")),
          "storage selectedPool resolves by name, not row index");

    // ISO 页：左侧来源/池主列表 + 右侧搜索/排序/收藏（1.3.4 主从改造）。
    check(iso.contains(QStringLiteral("isoSearch")), "iso search box");
    check(iso.contains(QStringLiteral("isoSourceList")), "iso source/pool master list");
    check(iso.contains(QStringLiteral("isoSplitter")), "iso master-detail splitter");
    check(iso.contains(QStringLiteral("rebuildSourceList")), "iso source list rebuilt from entries");
    check(iso.contains(QStringLiteral("pool:")) && iso.contains(QStringLiteral("favorite"))
              && iso.contains(QStringLiteral("recent")),
          "iso source groups cover pool/favorite/recent");
    check(iso.contains(QStringLiteral("isoSort")), "iso sort combo");
    check(iso.contains(QStringLiteral("isoFavorite")), "iso favorite button");
    check(iso.contains(QStringLiteral("applyEntryView")), "iso view rebuild on filter/sort");
    check(iso.contains(QStringLiteral("iso/favorites")), "iso favorites persisted");
    // selectedEntry 以 UserRole(index) 找回，而非 m_entries.at(row)。
    check(iso.contains(QStringLiteral("data(Qt::UserRole).toInt()")),
          "iso selectedEntry resolves by stored index, not row index");

    std::printf("%s: storage-iso-view %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
