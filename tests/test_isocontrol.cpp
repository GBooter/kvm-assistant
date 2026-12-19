// 阶段 4：ISO 候选纯逻辑单测（不依赖 spice / libvirt / QWidget）。
// 覆盖：光驱判定、候选合并去重、搜索过滤与排序、展示文案、换介质门控。
#include "console/isocontrol.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QString>
#include <QTimeZone>
#include <QVector>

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

isolibrary::IsoEntry entry(const QString &name, const QString &path, const QString &source,
                           qint64 secs)
{
    isolibrary::IsoEntry e;
    e.fileName = name;
    e.path = path;
    e.source = source;
    e.modified = QDateTime::fromSecsSinceEpoch(secs, QTimeZone::UTC);
    return e;
}

libvirtdata::PoolVolumeInfo volume(const QString &name, const QString &path)
{
    libvirtdata::PoolVolumeInfo v;
    v.name = name;
    v.path = path;
    v.format = QStringLiteral("raw");
    return v;
}

libvirtdata::DiskInfo disk(const QString &device, const QString &path)
{
    libvirtdata::DiskInfo d;
    d.device = device;
    d.path = path;
    return d;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    // ---- 光驱判定与当前挂载 ----
    QVector<libvirtdata::DiskInfo> disks{
        disk(QStringLiteral("disk"), QStringLiteral("/var/lib/libvirt/images/vda.qcow2")),
    };
    check(!console::domainHasCdrom(disks), "no cdrom when only system disk");
    check(console::mountedIsoPath(disks).isEmpty(), "no mounted iso without cdrom");
    disks.append(disk(QStringLiteral("cdrom"), QStringLiteral("/isos/ubuntu.iso")));
    check(console::domainHasCdrom(disks), "cdrom detected");
    check(console::mountedIsoPath(disks) == QStringLiteral("/isos/ubuntu.iso"),
          "mounted iso path from cdrom source");
    QVector<libvirtdata::DiskInfo> emptyCdrom{disk(QStringLiteral("cdrom"), QString())};
    check(console::mountedIsoPath(emptyCdrom).isEmpty(), "empty cdrom source -> no mounted iso");

    // ---- 候选合并：目录扫描 + 活动池卷，按路径去重 ----
    QVector<isolibrary::IsoEntry> scanned{
        entry(QStringLiteral("deepin.iso"), QStringLiteral("/isos/deepin.iso"),
              QStringLiteral("下载目录"), 200),
        entry(QStringLiteral("ubuntu.iso"), QStringLiteral("/isos/ubuntu.iso"),
              QStringLiteral("最近使用"), 100),
        entry(QStringLiteral("deepin.iso"), QStringLiteral("/isos/deepin.iso"),
              QStringLiteral("重复项"), 300), // 同路径重复，应被去重（保留先出现的）
    };
    libvirtdata::PoolDetail pool;
    pool.name = QStringLiteral("iso-pool");
    pool.active = true;
    pool.volumes.append(volume(QStringLiteral("win11.iso"), QStringLiteral("/pool/win11.iso")));
    pool.volumes.append(volume(QStringLiteral("notes.txt"), QStringLiteral("/pool/notes.txt")));
    pool.volumes.append(volume(QStringLiteral("dup.iso"), QStringLiteral("/isos/deepin.iso")));
    libvirtdata::PoolDetail inactivePool;
    inactivePool.name = QStringLiteral("off");
    inactivePool.active = false;
    inactivePool.volumes.append(volume(QStringLiteral("off.iso"), QStringLiteral("/pool/off.iso")));

    const auto candidates = console::collectIsoCandidates(
        scanned, QVector<libvirtdata::PoolDetail>{pool, inactivePool});
    check(candidates.size() == 3, "collect: 2 scanned + 1 pool volume after dedup");
    check(candidates.at(0).fileName == QStringLiteral("deepin.iso"), "collect: scanned order kept");
    check(candidates.at(0).source == QStringLiteral("下载目录"), "collect: first source wins");
    check(candidates.at(2).source == QStringLiteral("池内 · iso-pool"), "collect: pool source label");
    check(candidates.at(2).modified.isValid() == false, "collect: pool volume has no mtime");

    // ---- 搜索过滤：文件名/路径/来源，大小写不敏感 ----
    check(console::filterIsoCandidates(candidates, QString()).size() == 3,
          "filter: empty query returns all");
    check(console::filterIsoCandidates(candidates, QStringLiteral("  ")).size() == 3,
          "filter: whitespace query returns all");
    check(console::filterIsoCandidates(candidates, QStringLiteral("UBUNTU")).size() == 1,
          "filter: case-insensitive filename");
    check(console::filterIsoCandidates(candidates, QStringLiteral("/pool")).size() == 1,
          "filter: path substring");
    check(console::filterIsoCandidates(candidates, QStringLiteral("池内")).size() == 1,
          "filter: source substring");
    check(console::filterIsoCandidates(candidates, QStringLiteral("不存在")).isEmpty(),
          "filter: no match returns empty");

    // ---- 排序：有效修改时间新者在前，无效时间（池内卷）在后 ----
    const auto sorted = console::filterIsoCandidates(candidates, QString());
    check(sorted.at(0).fileName == QStringLiteral("deepin.iso"), "sort: newest mtime first");
    check(sorted.at(1).fileName == QStringLiteral("ubuntu.iso"), "sort: older mtime second");
    check(!sorted.at(2).modified.isValid(), "sort: pool volume without mtime last");

    // ---- 展示文案 ----
    check(console::candidateLabel(candidates.at(0)).contains(QStringLiteral("deepin.iso")),
          "label contains file name");
    check(console::candidateLabel(candidates.at(0)).contains(QStringLiteral("下载目录")),
          "label contains source");

    // ---- 换介质门控 ----
    check(console::canChangeMedia(true, vmstate::PowerState::Running), "running + cdrom allowed");
    check(console::canChangeMedia(true, vmstate::PowerState::Shutoff), "shutoff + cdrom allowed");
    check(console::canChangeMedia(true, vmstate::PowerState::Paused), "paused + cdrom allowed");
    check(!console::canChangeMedia(false, vmstate::PowerState::Running), "no cdrom disallowed");
    check(!console::canChangeMedia(true, vmstate::PowerState::Unknown), "unknown state disallowed");

    std::printf("isocontrol pure-logic: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
