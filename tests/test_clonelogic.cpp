#include "base/clonelogic.h"

#include <cstdio>

using namespace clonelogic;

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

int main()
{
    check(supportedBackingFormat(QStringLiteral("qcow2")), "qcow2 backing supported");
    check(supportedBackingFormat(QStringLiteral("raw")), "raw backing supported");
    check(!supportedBackingFormat(QStringLiteral("vmdk")), "vmdk backing rejected");
    check(formatError(QStringLiteral("qcow2")).isEmpty(), "qcow2 format error empty");
    check(!formatError(QStringLiteral("vmdk")).isEmpty(), "vmdk format error reported");

    constexpr qint64 capacity = 3LL * 1024 * 1024 * 1024;
    const QString xml = linkedVolumeXml(QStringLiteral("clone-disk1.qcow2"), capacity,
                                        QStringLiteral("/var/lib/libvirt/images/base.qcow2"),
                                        QStringLiteral("qcow2"));
    check(xml.contains(QStringLiteral("<name>clone-disk1.qcow2</name>")),
          "volume name in xml");
    check(xml.contains(QStringLiteral("<capacity unit='bytes'>3221225472</capacity>")),
          "capacity in xml");
    check(xml.contains(QStringLiteral("<target><format type='qcow2'/></target>")),
          "target format qcow2");
    check(xml.contains(QStringLiteral("<backingStore><path>/var/lib/libvirt/images/base.qcow2"
                                      "</path><format type='qcow2'/></backingStore>")),
          "backing store path and format");
    check(xml.contains(QStringLiteral("<mode>0660</mode>")), "permissions retained");

    const QString escaped =
        linkedVolumeXml(QStringLiteral("a&b"), 1024, QStringLiteral("/p<a>&"), QStringLiteral("raw"));
    check(escaped.contains(QStringLiteral("<name>a&amp;b</name>")), "name xml escaped");
    check(escaped.contains(QStringLiteral("<path>/p&lt;a&gt;&amp;</path>")),
          "backing path xml escaped");
    check(escaped.contains(QStringLiteral("<format type='raw'/></backingStore>")),
          "raw backing format");

    const QString note = dependencyNote(QStringLiteral("win11"));
    check(note.contains(QStringLiteral("win11")), "dependency note names source");
    check(note.contains(QStringLiteral("请勿删除")), "dependency note warns about deletion");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
