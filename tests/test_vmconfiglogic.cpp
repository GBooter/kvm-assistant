#include "base/vmconfiglogic.h"

#include <QCoreApplication>

#include <cstdio>

using namespace vmconfiglogic;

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

    check(nicModels().contains(QStringLiteral("virtio")), "virtio model listed");
    check(nicModels().contains(QStringLiteral("e1000e")), "e1000e model listed");
    check(bootDevices().contains(QStringLiteral("hd")), "hd boot device listed");
    check(videoModels().contains(QStringLiteral("qxl")), "qxl video model listed");
    check(videoModelError(QStringLiteral("virtio")).isEmpty(), "valid video model");
    check(!videoModelError(QStringLiteral("bogus")).isEmpty(), "bad video model rejected");
    check(videoModels().contains(QStringLiteral("vmvga")), "vmvga video model listed");
    check(videoModelError(QStringLiteral("vmvga")).isEmpty(), "vmvga valid");
    {
        const QVariantList options = videoModelOptions();
        bool allHaveText = options.size() == videoModels().size();
        for (const QVariant &entry : options) {
            const QVariantMap map = entry.toMap();
            if (map.value(QStringLiteral("label")).toString().isEmpty()
                || map.value(QStringLiteral("description")).toString().isEmpty()
                || !videoModels().contains(map.value(QStringLiteral("value")).toString()))
                allHaveText = false;
        }
        check(allHaveText, "every video model has label and description");
    }

    check(nextDiskTarget({}) == QLatin1String("vda"), "first disk target vda");
    check(nextDiskTarget({QStringLiteral("vda")}) == QLatin1String("vdb"),
          "next disk target vdb");
    check(nextDiskTarget({QStringLiteral("vda"), QStringLiteral("vdb")})
              == QLatin1String("vdc"),
          "next disk target vdc");
    check(diskVolumeName(QStringLiteral("vm"), {}) == QLatin1String("vm-disk1.qcow2"),
          "first disk volume name");
    check(diskVolumeName(QStringLiteral("vm"), {QStringLiteral("vm-disk1.qcow2")})
              == QLatin1String("vm-disk2.qcow2"),
          "next disk volume name");

    check(computeError(2, 1024, 8, 16000).isEmpty(), "valid compute config");
    check(!computeError(0, 1024, 8, 16000).isEmpty(), "vcpu zero rejected");
    check(!computeError(9, 1024, 8, 16000).isEmpty(), "vcpu above host rejected");
    check(!computeError(2, 128, 8, 16000).isEmpty(), "memory below 256 rejected");
    check(!computeError(2, 20000, 8, 16000).isEmpty(), "memory above host rejected");

    check(nicError(0, QStringLiteral("virtio"), QString()).isEmpty(), "valid nic");
    check(!nicError(8, QStringLiteral("virtio"), QString()).isEmpty(), "nic count cap");
    check(!nicError(0, QStringLiteral("bogus"), QString()).isEmpty(), "bad model rejected");
    check(!nicError(0, QStringLiteral("virtio"), QStringLiteral("bad-mac")).isEmpty(),
          "bad mac rejected");

    QString error;
    const QString xml = nicXml(QStringLiteral("virtio"), QStringLiteral("52:54:00:11:22:33"),
                               QStringLiteral("default"), &error);
    check(error.isEmpty(), "nic xml without error");
    check(xml.contains(QStringLiteral("<interface type='network'>")), "nic xml type");
    check(xml.contains(QStringLiteral("address='52:54:00:11:22:33'")), "nic xml mac");
    check(xml.contains(QStringLiteral("<source network='default'/>")), "nic xml network");
    check(xml.contains(QStringLiteral("<model type='virtio'/>")), "nic xml model");

    const QString autoMac =
        nicXml(QStringLiteral("e1000e"), QString(), QStringLiteral("default"), &error);
    check(!autoMac.contains(QStringLiteral("<mac")), "empty mac omitted");

    check(nicXml(QStringLiteral("virtio"), QString(), QString(), &error).isEmpty(),
          "empty network rejected");
    check(!error.isEmpty(), "empty network error message");
    check(nicXml(QStringLiteral("bad"), QString(), QStringLiteral("default"), &error).isEmpty(),
          "bad model rejected in xml");

    check(bootOrderError({QStringLiteral("hd"), QStringLiteral("cdrom")}).isEmpty(),
          "valid boot order");
    check(!bootOrderError({}).isEmpty(), "empty boot order rejected");
    check(!bootOrderError({QStringLiteral("usb")}).isEmpty(), "bad boot device rejected");
    check(!bootOrderError({QStringLiteral("hd"), QStringLiteral("hd")}).isEmpty(),
          "duplicate boot device rejected");

    std::printf("%s: vmconfiglogic %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
