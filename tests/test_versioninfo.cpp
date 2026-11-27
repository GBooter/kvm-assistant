#include "base/versioninfo.h"

#include <QCoreApplication>
#include <QMap>
#include <QStringList>
#include <QVector>

#include <cstdio>

// 断言式单测：M1-⑨ 版本解析 / 候选过滤 / 文案 / 仓库判定。
// 不执行提权、不安装/升级、不访问网络；dpkg/apt I/O 函数不在单测内调用。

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

static const char *kDpkgOutput =
    "qemu-system-x86 1:7.2+dfsg-7 install ok installed\n"
    "qemu-utils 1:7.2+dfsg-7 install ok installed\n"
    "libvirt-daemon-system 9.0.0-1 install ok installed\n"
    "libvirt-clients 9.0.0-1 install ok installed\n"
    "ovmf 2023.11-1 install ok installed\n"
    "swtpm 0.8.0-1 deinstall ok config-files\n"
    "bash 5.2 install ok installed\n";

static void testParseInstalled()
{
    const QMap<QString, QString> installed =
        versioninfo::parseInstalled(QString::fromLatin1(kDpkgOutput));
    check(installed.size() == 5, "only installed whitelist packages kept");
    check(installed.value(QStringLiteral("qemu-system-x86")) == QStringLiteral("1:7.2+dfsg-7"),
          "qemu version parsed");
    check(!installed.contains(QStringLiteral("swtpm")), "rc (config-files) treated as not installed");
    check(!installed.contains(QStringLiteral("bash")), "non-whitelist package filtered");
    check(versioninfo::parseInstalled(QString()).isEmpty(), "empty dpkg output -> empty map");

    const QString line = versioninfo::versionLine(installed);
    check(line.contains(QStringLiteral("QEMU 1:7.2+dfsg-7")), "version line has QEMU");
    check(line.contains(QStringLiteral("libvirt 9.0.0-1")), "version line has libvirt");
    check(line.contains(QStringLiteral("OVMF 2023.11-1")), "version line has OVMF");
    check(line.contains(QStringLiteral("deepin")), "version line notes official repo");
    check(!line.contains(QStringLiteral("swtpm")), "version line omits missing package");

    const QString detail = versioninfo::installedDetail(installed);
    check(detail.contains(QStringLiteral("qemu-utils 1:7.2+dfsg-7")), "detail has qemu-utils");
    check(detail.contains(QStringLiteral("swtpm：未安装")), "detail marks missing package");
}

static void testPackageIdAndUpdates()
{
    QString name;
    QString version;
    check(versioninfo::parsePackageId(QStringLiteral("qemu-system-x86;1:7.2;amd64;installed"),
                                      &name, &version)
              && name == QStringLiteral("qemu-system-x86")
              && version == QStringLiteral("1:7.2"),
          "package id parsed");
    check(!versioninfo::parsePackageId(QStringLiteral("qemu-system-x86"), &name, &version),
          "package id without version rejected");
    check(!versioninfo::parsePackageId(QString(), &name, &version), "empty package id rejected");

    check(versioninfo::hasUpdate(QStringLiteral("1.0"), QStringLiteral("1.1")), "update detected");
    check(!versioninfo::hasUpdate(QStringLiteral("1.0"), QStringLiteral("1.0")), "same version no update");
    check(!versioninfo::hasUpdate(QString(), QStringLiteral("1.0")), "missing installed no update");

    const QMap<QString, QString> installed =
        versioninfo::parseInstalled(QString::fromLatin1(kDpkgOutput));
    QStringList ids;
    ids << QStringLiteral("qemu-system-x86;1:7.2+dfsg-8;amd64;repo")
        << QStringLiteral("bash;5.3;amd64;repo")
        << QStringLiteral("qemu-system-x86;1:7.2+dfsg-9;amd64;repo")
        << QStringLiteral("ovmf;2023.11-1;amd64;repo");
    QMap<QString, quint64> sizes;
    sizes.insert(QStringLiteral("qemu-system-x86"), 45ULL * 1024 * 1024);

    const QVector<versioninfo::UpdateItem> updates =
        versioninfo::buildUpdates(ids, installed, QStringList(), sizes);
    check(updates.size() == 1, "only whitelisted installed package with new version");
    check(updates.at(0).name == QStringLiteral("qemu-system-x86"), "update name");
    check(updates.at(0).candidate == QStringLiteral("1:7.2+dfsg-8"), "first candidate kept (dedup)");
    check(updates.at(0).sizeBytes == 45ULL * 1024 * 1024, "size attached by name");

    const QString text = versioninfo::updatesText(updates);
    check(text.contains(QStringLiteral("1:7.2+dfsg-7 → 1:7.2+dfsg-8")), "update line current -> candidate");
    check(text.contains(QStringLiteral("45.0 MiB")), "update line human size");
}

static void testAptSimulation()
{
    const QMap<QString, QString> installed =
        versioninfo::parseInstalled(QString::fromLatin1(kDpkgOutput));
    const QString output = QStringLiteral(
        "Inst qemu-system-x86 [1:7.2+dfsg-7] (1:7.2+dfsg-8 Debian:12.6/stable [amd64])\n"
        "Inst bash [5.2] (5.3 Debian:12.6/stable [amd64])\n"
        "Conf bash (5.3 Debian:12.6/stable [amd64])\n"
        "Inst ovmf [2023.11-1] (2023.11-1 Debian:12.6/stable [amd64])\n");
    const QVector<versioninfo::UpdateItem> updates = versioninfo::parseAptSimulation(output, installed);
    check(updates.size() == 1, "apt simulation only whitelisted real upgrades");
    check(updates.at(0).name == QStringLiteral("qemu-system-x86"), "apt simulation package name");
    check(updates.at(0).current == QStringLiteral("1:7.2+dfsg-7"), "apt simulation current version");
    check(updates.at(0).candidate == QStringLiteral("1:7.2+dfsg-8"), "apt simulation candidate version");
    check(versioninfo::parseAptSimulation(QStringLiteral("0 upgraded, 0 newly installed"),
                                          installed).isEmpty(),
          "apt simulation no Inst lines -> empty");
}

static void testFormattingAndMessages()
{
    check(versioninfo::humanSize(0) == QStringLiteral("未知"), "size 0 unknown");
    check(versioninfo::humanSize(512) == QStringLiteral("512 B"), "size bytes");
    check(versioninfo::humanSize(1536) == QStringLiteral("1.5 KiB"), "size KiB");
    check(versioninfo::humanSize(45ULL * 1024 * 1024) == QStringLiteral("45.0 MiB"), "size MiB");

    const QString updates = versioninfo::checkMessage(versioninfo::CheckOutcome::Updates, 2);
    const QString none = versioninfo::checkMessage(versioninfo::CheckOutcome::NoUpdates);
    const QString noRepo = versioninfo::checkMessage(versioninfo::CheckOutcome::NoRepository);
    const QString noPk = versioninfo::checkMessage(versioninfo::CheckOutcome::PackageKitUnavailable);
    check(updates.contains(QStringLiteral("2")), "updates message has count");
    check(none != noRepo && noRepo != noPk && none != noPk, "three outcomes have distinct texts");
    check(noRepo.contains(QStringLiteral("软件源")), "no-repo message mentions source");
    check(noPk.contains(QStringLiteral("PackageKit")), "packagekit message mentions packagekit");
}

static void testRepositoryChecks()
{
    check(!versioninfo::sourceTextHasEntry(QString()), "empty source text");
    check(!versioninfo::sourceTextHasEntry(QStringLiteral("# deb http://example.org/debian bookworm main\n")),
          "commented source ignored");
    check(versioninfo::sourceTextHasEntry(QStringLiteral("deb http://example.org/debian bookworm main\n")),
          "deb entry detected");
    check(versioninfo::sourceTextHasEntry(QStringLiteral("deb-src http://example.org/debian bookworm main\n")),
          "deb-src entry detected");
    check(versioninfo::sourceTextHasEntry(QStringLiteral("Types: deb\nURIs: http://example.org\n")),
          "deb822 source detected");

    check(!versioninfo::hasPackageIndex({QStringLiteral("lock"), QStringLiteral("partial")}),
          "lists without Packages index");
    check(versioninfo::hasPackageIndex({QStringLiteral("deb.debian.org_debian_dists_bookworm_main_binary-amd64_Packages")}),
          "Packages index detected");
    check(versioninfo::hasPackageIndex({QStringLiteral("deepin_dists_apricot_main_binary-amd64_Packages.lz4")}),
          "compressed Packages index detected");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testParseInstalled();
    testPackageIdAndUpdates();
    testAptSimulation();
    testFormattingAndMessages();
    testRepositoryChecks();
    std::printf("%s: versioninfo %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
