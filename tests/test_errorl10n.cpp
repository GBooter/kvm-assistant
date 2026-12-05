#include "base/errorl10n.h"

#include <QCoreApplication>

#include <cstdio>

using namespace errorl10n;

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

static bool mappedContains(const QString &raw, const QString &needle)
{
    const Result result = translate(raw);
    return result.mapped && result.message.contains(needle);
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    check(mappedContains(QStringLiteral("Permission denied"), QStringLiteral("权限")),
          "permission mapped");
    check(mappedContains(QStringLiteral("无法访问存储文件 '/var/lib/libvirt/images/m3-missing.qcow2'"
                                        "（以 uid:64055、gid:64055身份）: 没有那个文件或目录"),
                         QStringLiteral("磁盘文件")),
          "storage file zh mapped");
    check(mappedContains(QStringLiteral("Cannot access storage file '/x.qcow2' (as uid:1, gid:1): "
                                        "No such file or directory"),
                         QStringLiteral("磁盘文件")),
          "storage file en mapped");
    check(mappedContains(QStringLiteral("Failed to connect socket: Connection refused"),
                         QStringLiteral("无法连接")),
          "connection mapped");
    check(mappedContains(QStringLiteral("no space left on device"), QStringLiteral("空间不足")),
          "space mapped");
    check(mappedContains(QStringLiteral("domain already exists"), QStringLiteral("已存在")),
          "duplicate mapped");
    check(mappedContains(QStringLiteral("Storage pool not found"), QStringLiteral("存储池")),
          "pool not found mapped");
    check(mappedContains(QStringLiteral("volume not found"), QStringLiteral("存储卷")),
          "volume not found mapped");
    check(mappedContains(QStringLiteral("Domain not found"), QStringLiteral("虚拟机不存在")),
          "domain not found mapped");
    check(mappedContains(QStringLiteral("domain is not running"), QStringLiteral("未运行")),
          "domain not running mapped");
    check(mappedContains(QStringLiteral("XML error: invalid"), QStringLiteral("配置无效")),
          "xml error mapped");
    check(mappedContains(QStringLiteral("Operation canceled"), QStringLiteral("已取消")),
          "cancel mapped");
    check(mappedContains(QStringLiteral("internal snapshots of a VM with pflash based firmware"),
                         QStringLiteral("关机")),
          "pflash snapshot mapped");
    check(mappedContains(QStringLiteral("Can't resize a v2 image which has snapshots"),
                         QStringLiteral("快照")),
          "resize snapshot mapped");

    const QString busy = QStringLiteral("Could not get lock /var/lib/dpkg/lock-frontend");
    check(isBusyPackageError(busy), "busy lock recognized");
    check(translate(busy).message.contains(QStringLiteral("稍后重试")), "busy mapped text");
    check(!isBusyPackageError(QStringLiteral("package installed")), "normal package not busy");

    const Result unknown = translate(QStringLiteral("some weird failure"));
    check(!unknown.mapped, "unknown not mapped");
    check(unknown.message == QStringLiteral("some weird failure"), "unknown keeps original");
    check(unknown.detail == QStringLiteral("some weird failure"), "unknown keeps detail");

    const Result empty = translate(QString());
    check(!empty.mapped && empty.message == QStringLiteral("操作失败"), "empty message fallback");

    const Result mapped = translate(QStringLiteral("Permission denied"));
    check(mapped.detail == QStringLiteral("Permission denied"), "mapped keeps raw detail");
    check(mapped.message != mapped.detail, "mapped message differs from raw");

    std::printf("%s: errorl10n %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
