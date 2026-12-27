#include "base/xmlbuilder.h"

#include <QCoreApplication>
#include <QXmlStreamReader>

#include <cstdio>

using namespace xmlbuilder;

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

struct Element {
    QString name;
    QXmlStreamAttributes attrs;
    QString text;
};

static QVector<Element> elements(const QString &xml)
{
    QVector<Element> out;
    QXmlStreamReader r(xml);
    while (!r.atEnd()) {
        switch (r.readNext()) {
        case QXmlStreamReader::StartElement:
            out.append({r.name().toString(), r.attributes(), QString()});
            break;
        case QXmlStreamReader::Characters:
            if (!r.isWhitespace() && !out.isEmpty())
                out.last().text += r.text().toString();
            break;
        default:
            break;
        }
    }
    if (r.hasError())
        out.clear();
    return out;
}

static bool wellFormed(const QString &xml)
{
    QXmlStreamReader r(xml);
    while (!r.atEnd())
        r.readNext();
    return !r.hasError();
}

static bool has(const QVector<Element> &els, const QString &name)
{
    for (const Element &e : els) {
        if (e.name == name)
            return true;
    }
    return false;
}

static bool hasAttrValue(const QVector<Element> &els, const QString &name,
                         const QString &key, const QString &value)
{
    for (const Element &e : els) {
        if (e.name == name && e.attrs.value(key).toString() == value)
            return true;
    }
    return false;
}

static bool hasText(const QVector<Element> &els, const QString &name, const QString &text)
{
    for (const Element &e : els) {
        if (e.name == name && e.text == text)
            return true;
    }
    return false;
}

static QString textOf(const QVector<Element> &els, const QString &name)
{
    for (const Element &e : els) {
        if (e.name == name)
            return e.text;
    }
    return QString();
}

static QString attrOf(const QVector<Element> &els, const QString &name, const QString &key)
{
    for (const Element &e : els) {
        if (e.name == name)
            return e.attrs.value(key).toString();
    }
    return QString();
}

static bool errorsContain(const BuildResult &r, const QString &needle)
{
    return r.errors.join(QLatin1Char('|')).contains(needle);
}

static DomainSpec linuxSpec()
{
    DomainSpec s = defaultsFor(OsFamily::Linux);
    s.name = QStringLiteral("m2-test-linux");
    s.diskPath = QStringLiteral("/tmp/m2-test-linux.qcow2");
    s.isoPath = QStringLiteral("/tmp/安装 镜像/deepin 25.iso");
    return s;
}

static DomainSpec windowsSpec(OsFamily os)
{
    DomainSpec s = defaultsFor(os);
    s.name = os == OsFamily::Windows11 ? QStringLiteral("m2-test-win11")
                                       : QStringLiteral("m2-test-win10");
    s.diskPath = QStringLiteral("/tmp/%1.qcow2").arg(s.name);
    s.isoPath = QStringLiteral("/tmp/windows.iso");
    return s;
}

static void testDefaults()
{
    const DomainSpec linux = defaultsFor(OsFamily::Linux);
    check(linux.firmware == Firmware::Bios && linux.diskBus == DiskBus::Virtio
          && linux.nic == NicModel::Virtio && linux.video == VideoModel::Qxl
          && !linux.tpm, "linux defaults: BIOS/virtio/virtio/qxl/no tpm");
    check(linux.memoryMiB == 4096 && linux.diskSizeGiB == 64, "linux defaults: 4 GiB / 64 GiB");

    const DomainSpec win10 = defaultsFor(OsFamily::Windows10);
    check(win10.firmware == Firmware::Uefi && win10.diskBus == DiskBus::Sata
          && win10.nic == NicModel::E1000e && win10.video == VideoModel::Vga
          && !win10.tpm, "win10 defaults: UEFI/SATA/e1000e/vga/no tpm");
    check(!win10.smm
          && win10.ovmfCodePath == QLatin1String("/usr/share/OVMF/OVMF_CODE_4M.fd"),
          "win10 defaults: no SMM, plain OVMF");

    const DomainSpec win11 = defaultsFor(OsFamily::Windows11);
    check(win11.firmware == Firmware::Uefi && win11.tpm
          && win11.diskSizeGiB == 64, "win11 defaults: UEFI + TPM + 64 GiB");
    check(win11.smm
          && win11.ovmfCodePath == QLatin1String("/usr/share/OVMF/OVMF_CODE_4M.secboot.fd"),
          "win11 defaults: SMM + secboot OVMF");
}

static void testLinuxXml()
{
    const BuildResult r = build(linuxSpec());
    check(r.ok, "linux build ok");
    check(wellFormed(r.xml), "linux xml well-formed");
    const auto els = elements(r.xml);
    check(!els.isEmpty(), "linux xml has elements");

    check(hasAttrValue(els, QStringLiteral("model"), QStringLiteral("type"), QStringLiteral("qxl")),
          "linux default video model qxl");

    // vmvga：VMware SVGA 模型应输出为 <model type='vmvga'/>，并保持 XML 合法。
    DomainSpec vmSpec = linuxSpec();
    vmSpec.video = VideoModel::Vmware;
    const BuildResult vmResult = build(vmSpec);
    check(vmResult.ok, "vmvga build ok");
    check(wellFormed(vmResult.xml), "vmvga xml well-formed");
    check(hasAttrValue(elements(vmResult.xml), QStringLiteral("model"), QStringLiteral("type"),
                       QStringLiteral("vmvga")),
          "vmvga video model emitted");

    check(attrOf(els, QStringLiteral("domain"), QStringLiteral("type")) == QLatin1String("kvm"),
          "domain type kvm");
    check(textOf(els, QStringLiteral("name")) == QLatin1String("m2-test-linux"), "name");
    check(textOf(els, QStringLiteral("memory")) == QLatin1String("4096"), "memory 4096 MiB");
    check(textOf(els, QStringLiteral("vcpu")) == QLatin1String("2"), "vcpu 2");
    check(attrOf(els, QStringLiteral("type"), QStringLiteral("machine")) == QLatin1String("q35"),
          "machine q35");
    check(has(els, QStringLiteral("acpi")) && has(els, QStringLiteral("apic")),
          "acpi + apic present");
    check(attrOf(els, QStringLiteral("cpu"), QStringLiteral("mode")) == QLatin1String("host-passthrough"),
          "cpu host-passthrough");

    check(attrOf(els, QStringLiteral("driver"), QStringLiteral("discard")) == QLatin1String("unmap"),
          "disk discard=unmap");
    check(hasAttrValue(els, QStringLiteral("target"), QStringLiteral("dev"), QStringLiteral("vda"))
          && hasAttrValue(els, QStringLiteral("target"), QStringLiteral("bus"), QStringLiteral("virtio")),
          "system disk vda/virtio");
    check(hasAttrValue(els, QStringLiteral("target"), QStringLiteral("dev"), QStringLiteral("sda"))
          && hasAttrValue(els, QStringLiteral("target"), QStringLiteral("bus"), QStringLiteral("sata")),
          "cdrom sda/sata");
    check(hasAttrValue(els, QStringLiteral("source"), QStringLiteral("file"),
                       QStringLiteral("/tmp/安装 镜像/deepin 25.iso")),
          "chinese+space iso path preserved");

    check(hasAttrValue(els, QStringLiteral("source"), QStringLiteral("network"),
                       QStringLiteral("default")), "default network");
    check(hasAttrValue(els, QStringLiteral("model"), QStringLiteral("type"), QStringLiteral("virtio")),
          "nic virtio");
    check(hasAttrValue(els, QStringLiteral("model"), QStringLiteral("type"), QStringLiteral("qxl")),
          "video qxl");
    check(attrOf(els, QStringLiteral("graphics"), QStringLiteral("listen")) == QLatin1String("127.0.0.1"),
          "spice listen 127.0.0.1");
    check(attrOf(els, QStringLiteral("sound"), QStringLiteral("model")) == QLatin1String("ich9"),
          "sound ich9");
    check(hasAttrValue(els, QStringLiteral("audio"), QStringLiteral("type"), QStringLiteral("spice")),
          "spice audio backend");
    check(hasAttrValue(els, QStringLiteral("input"), QStringLiteral("type"), QStringLiteral("tablet")),
          "usb tablet pointer");
    check(hasAttrValue(els, QStringLiteral("target"), QStringLiteral("name"),
                       QStringLiteral("com.redhat.spice.0")), "spicevmc channel");
    check(hasAttrValue(els, QStringLiteral("target"), QStringLiteral("name"),
                       QStringLiteral("org.qemu.guest_agent.0")), "qemu-ga channel");
    check(attrOf(els, QStringLiteral("rng"), QStringLiteral("model")) == QLatin1String("virtio"),
          "virtio-rng");
    check(attrOf(els, QStringLiteral("memballoon"), QStringLiteral("model")) == QLatin1String("virtio"),
          "linux memballoon virtio");
    check(!has(els, QStringLiteral("loader")) && !has(els, QStringLiteral("tpm")),
          "linux has no loader/tpm");
    check(!has(els, QStringLiteral("uuid")) && !has(els, QStringLiteral("mac")),
          "optional uuid/mac omitted");

    // 启动顺序：硬盘优先，其次光驱（安装完成后重启不再进入 ISO）
    int firstBoot = -1;
    int secondBoot = -1;
    int bootIndex = 0;
    for (const Element &e : els) {
        if (e.name != QLatin1String("boot"))
            continue;
        const QString dev = e.attrs.value(QStringLiteral("dev")).toString();
        if (bootIndex == 0)
            firstBoot = dev == QLatin1String("hd") ? 0 : 1;
        if (bootIndex == 1)
            secondBoot = dev == QLatin1String("cdrom") ? 0 : 1;
        ++bootIndex;
    }
    check(firstBoot == 0 && secondBoot == 0, "boot order hd -> cdrom");
}

static void testWindowsXml()
{
    const BuildResult win11 = build(windowsSpec(OsFamily::Windows11));
    check(win11.ok, "win11 build ok");
    check(wellFormed(win11.xml), "win11 xml well-formed");
    const auto els = elements(win11.xml);

    check(textOf(els, QStringLiteral("loader"))
          == QLatin1String("/usr/share/OVMF/OVMF_CODE_4M.secboot.fd"),
          "win11 secboot OVMF code path");
    check(hasAttrValue(els, QStringLiteral("smm"), QStringLiteral("state"), QStringLiteral("on")),
          "win11 SMM enabled for Secure Boot");
    check(textOf(els, QStringLiteral("nvram"))
          == QLatin1String("/var/lib/libvirt/qemu/nvram/m2-test-win11_VARS.fd"),
          "win11 nvram path derived from name");
    check(attrOf(els, QStringLiteral("nvram"), QStringLiteral("template"))
          == QLatin1String("/usr/share/OVMF/OVMF_VARS_4M.fd"), "win11 nvram template");
    check(attrOf(els, QStringLiteral("tpm"), QStringLiteral("model")) == QLatin1String("tpm-crb"),
          "win11 tpm-crb");
    check(hasAttrValue(els, QStringLiteral("backend"), QStringLiteral("version"), QStringLiteral("2.0")),
          "win11 TPM 2.0 emulator");
    check(hasAttrValue(els, QStringLiteral("target"), QStringLiteral("dev"), QStringLiteral("sda"))
          && hasAttrValue(els, QStringLiteral("target"), QStringLiteral("bus"), QStringLiteral("sata")),
          "win11 system disk sda/sata");
    check(hasAttrValue(els, QStringLiteral("model"), QStringLiteral("type"), QStringLiteral("e1000e")),
          "win11 nic e1000e");
    check(hasAttrValue(els, QStringLiteral("model"), QStringLiteral("type"), QStringLiteral("vga")),
          "win11 video vga (B17)");
    check(attrOf(els, QStringLiteral("memballoon"), QStringLiteral("model")) == QLatin1String("none"),
          "win11 memballoon none");

    const BuildResult win10 = build(windowsSpec(OsFamily::Windows10));
    check(win10.ok, "win10 build ok");
    const auto win10Els = elements(win10.xml);
    check(has(win10Els, QStringLiteral("loader")), "win10 UEFI loader");
    check(textOf(win10Els, QStringLiteral("loader"))
          == QLatin1String("/usr/share/OVMF/OVMF_CODE_4M.fd"), "win10 plain OVMF code path");
    check(!has(win10Els, QStringLiteral("smm")), "win10 has no SMM");
    check(!has(win10Els, QStringLiteral("tpm")), "win10 has no TPM");

    // C12：第二光驱（virtio-win 驱动 ISO）
    DomainSpec extra = windowsSpec(OsFamily::Windows11);
    extra.extraIsoPath = QStringLiteral("/tmp/virtio-win.iso");
    const BuildResult extraResult = build(extra);
    check(extraResult.ok, "win11 with second cdrom build ok");
    const auto extraEls = elements(extraResult.xml);
    check(hasAttrValue(extraEls, QStringLiteral("source"), QStringLiteral("file"),
                       QStringLiteral("/tmp/virtio-win.iso")), "second cdrom source");
    check(hasAttrValue(extraEls, QStringLiteral("target"), QStringLiteral("dev"), QStringLiteral("sdc")),
          "second cdrom target sdc");
}

static void testEscapingAndOptionalIds()
{
    DomainSpec s = linuxSpec();
    s.name = QStringLiteral("m2-test-escape");
    s.isoPath.clear();
    s.diskPath = QStringLiteral("/tmp/a&b<c>.qcow2");
    s.description = QStringLiteral("A & B <test>");
    s.uuid = QStringLiteral("12345678-1234-1234-1234-123456789abc");
    s.mac = QStringLiteral("52:54:00:aa:bb:cc");

    const BuildResult r = build(s);
    check(r.ok, "escape build ok");
    check(wellFormed(r.xml), "escape xml well-formed");
    const auto els = elements(r.xml);
    check(hasAttrValue(els, QStringLiteral("source"), QStringLiteral("file"),
                       QStringLiteral("/tmp/a&b<c>.qcow2")), "disk path escaped & restored");
    check(hasText(els, QStringLiteral("description"), QStringLiteral("A & B <test>")),
          "description escaped & restored");
    check(textOf(els, QStringLiteral("uuid"))
          == QLatin1String("12345678-1234-1234-1234-123456789abc"), "uuid emitted");
    check(hasAttrValue(els, QStringLiteral("mac"), QStringLiteral("address"),
                       QStringLiteral("52:54:00:aa:bb:cc")), "mac emitted");
    check(hasAttrValue(els, QStringLiteral("boot"), QStringLiteral("dev"), QStringLiteral("hd"))
          && !hasAttrValue(els, QStringLiteral("boot"), QStringLiteral("dev"), QStringLiteral("cdrom")),
          "without iso only hd boot remains");
}

static void testValidation()
{
    DomainSpec s = linuxSpec();

    s.name.clear();
    check(!build(s).ok && errorsContain(build(s), QStringLiteral("名称")), "empty name rejected");

    s = linuxSpec();
    s.name = QStringLiteral("bad name");
    check(errorsContain(build(s), QStringLiteral("名称")), "space in name rejected");

    s = linuxSpec();
    s.name = QStringLiteral("中文名");
    check(errorsContain(build(s), QStringLiteral("名称")), "chinese name rejected");

    s = linuxSpec();
    s.uuid = QStringLiteral("not-a-uuid");
    check(errorsContain(build(s), QStringLiteral("UUID")), "bad uuid rejected");

    s = linuxSpec();
    s.mac = QStringLiteral("zz:54:00:aa:bb:cc");
    check(errorsContain(build(s), QStringLiteral("MAC")), "bad mac rejected");

    s = linuxSpec();
    s.diskPath.clear();
    check(errorsContain(build(s), QStringLiteral("磁盘路径")), "empty disk path rejected");

    s = linuxSpec();
    s.diskPath = QStringLiteral("relative.qcow2");
    check(errorsContain(build(s), QStringLiteral("绝对路径")), "relative disk path rejected");

    s = windowsSpec(OsFamily::Windows11);
    s.firmware = Firmware::Bios;
    check(errorsContain(build(s), QStringLiteral("UEFI")), "win11 without UEFI rejected");

    s = windowsSpec(OsFamily::Windows11);
    s.tpm = false;
    check(errorsContain(build(s), QStringLiteral("TPM")), "win11 without TPM rejected");

    s = windowsSpec(OsFamily::Windows11);
    s.smm = false;
    check(errorsContain(build(s), QStringLiteral("安全启动")), "win11 without SMM rejected");

    s = windowsSpec(OsFamily::Windows11);
    s.memoryMiB = 2048;
    check(errorsContain(build(s), QStringLiteral("4 GiB")), "win11 2 GiB rejected");

    s = windowsSpec(OsFamily::Windows11);
    s.vcpu = 1;
    check(errorsContain(build(s), QStringLiteral("2 核")), "win11 1 vcpu rejected");

    s = windowsSpec(OsFamily::Windows11);
    s.diskSizeGiB = 32;
    check(errorsContain(build(s), QStringLiteral("64 GiB")), "win11 32 GiB rejected");

    s = windowsSpec(OsFamily::Windows11);
    s.ovmfCodePath.clear();
    check(errorsContain(build(s), QStringLiteral("固件路径")), "empty OVMF path rejected");

    check(build(windowsSpec(OsFamily::Windows11)).ok, "valid win11 accepted");
}

static void testLegacyWindowsXml()
{
    const BuildResult win98 = build(windowsSpec(OsFamily::Windows98));
    check(win98.ok, "win98 build ok");
    check(wellFormed(win98.xml), "win98 xml well-formed");
    const auto els98 = elements(win98.xml);
    check(attrOf(els98, QStringLiteral("type"), QStringLiteral("machine")) == QLatin1String("pc"),
          "win98 machine pc (i440fx)");
    check(!has(els98, QStringLiteral("loader")), "win98 BIOS has no UEFI loader");
    check(hasAttrValue(els98, QStringLiteral("target"), QStringLiteral("dev"), QStringLiteral("hda"))
          && hasAttrValue(els98, QStringLiteral("target"), QStringLiteral("bus"), QStringLiteral("ide")),
          "win98 system disk hda/ide");
    check(hasAttrValue(els98, QStringLiteral("target"), QStringLiteral("dev"), QStringLiteral("hdb"))
          && hasAttrValue(els98, QStringLiteral("target"), QStringLiteral("bus"), QStringLiteral("ide")),
          "win98 cdrom hdb/ide");
    check(hasAttrValue(els98, QStringLiteral("model"), QStringLiteral("type"), QStringLiteral("ne2k_pci")),
          "win98 nic ne2k_pci");
    check(hasAttrValue(els98, QStringLiteral("model"), QStringLiteral("type"), QStringLiteral("cirrus")),
          "win98 video cirrus");
    check(attrOf(els98, QStringLiteral("sound"), QStringLiteral("model")) == QLatin1String("sb16"),
          "win98 sound sb16");
    check(hasAttrValue(els98, QStringLiteral("controller"), QStringLiteral("model"),
                       QStringLiteral("piix3-uhci")), "win98 usb uhci");
    check(!has(els98, QStringLiteral("acpi")) && !has(els98, QStringLiteral("apic")),
          "win98 acpi/apic disabled");
    check(!hasAttrValue(els98, QStringLiteral("input"), QStringLiteral("type"),
                        QStringLiteral("tablet")), "win98 no usb tablet");
    check(!hasAttrValue(els98, QStringLiteral("target"), QStringLiteral("name"),
                        QStringLiteral("com.redhat.spice.0")), "win98 no spice channel");
    check(!has(els98, QStringLiteral("rng")), "win98 no virtio rng");
    check(attrOf(els98, QStringLiteral("cpu"), QStringLiteral("mode")) == QLatin1String("custom")
          && textOf(els98, QStringLiteral("model")) == QLatin1String("pentium3"),
          "win98 cpu pentium3");

    const BuildResult winxp = build(windowsSpec(OsFamily::WindowsXp));
    check(winxp.ok, "winxp build ok");
    const auto elsXp = elements(winxp.xml);
    check(attrOf(elsXp, QStringLiteral("type"), QStringLiteral("machine")) == QLatin1String("pc"),
          "winxp machine pc");
    check(hasAttrValue(elsXp, QStringLiteral("target"), QStringLiteral("bus"), QStringLiteral("ide")),
          "winxp ide disk");
    check(hasAttrValue(elsXp, QStringLiteral("model"), QStringLiteral("type"), QStringLiteral("e1000")),
          "winxp nic e1000");
    check(attrOf(elsXp, QStringLiteral("sound"), QStringLiteral("model")) == QLatin1String("ac97"),
          "winxp sound ac97");
    check(has(elsXp, QStringLiteral("acpi")) && has(elsXp, QStringLiteral("apic")),
          "winxp acpi/apic enabled");
    check(hasAttrValue(elsXp, QStringLiteral("input"), QStringLiteral("type"), QStringLiteral("tablet")),
          "winxp usb tablet");
    check(hasAttrValue(elsXp, QStringLiteral("target"), QStringLiteral("name"),
                       QStringLiteral("com.redhat.spice.0")), "winxp spice channel");

    const BuildResult win7 = build(windowsSpec(OsFamily::Windows7));
    check(win7.ok, "win7 build ok");
    const auto els7 = elements(win7.xml);
    check(attrOf(els7, QStringLiteral("type"), QStringLiteral("machine")) == QLatin1String("pc"),
          "win7 machine pc");
    check(hasAttrValue(els7, QStringLiteral("model"), QStringLiteral("type"), QStringLiteral("e1000")),
          "win7 nic e1000");
    check(attrOf(els7, QStringLiteral("sound"), QStringLiteral("model")) == QLatin1String("ich9"),
          "win7 sound ich9");
}

static void testLegacyValidation()
{
    DomainSpec s = windowsSpec(OsFamily::Windows98);
    s.memoryMiB = 2048;
    check(errorsContain(build(s), QStringLiteral("1 GiB")), "win98 2 GiB rejected");

    s = windowsSpec(OsFamily::Windows98);
    s.vcpu = 2;
    check(errorsContain(build(s), QStringLiteral("1 个 CPU")), "win98 2 vcpu rejected");

    s = windowsSpec(OsFamily::Windows98);
    s.diskSizeGiB = 200;
    check(errorsContain(build(s), QStringLiteral("128 GiB")), "win98 200 GiB rejected");

    s = windowsSpec(OsFamily::Windows98);
    s.firmware = Firmware::Uefi;
    check(errorsContain(build(s), QStringLiteral("BIOS")), "win98 UEFI rejected");

    s = windowsSpec(OsFamily::WindowsXp);
    s.vcpu = 3;
    check(errorsContain(build(s), QStringLiteral("2 个 CPU")), "winxp 3 vcpu rejected");

    check(build(windowsSpec(OsFamily::Windows98)).ok, "valid win98 accepted");
    check(build(windowsSpec(OsFamily::WindowsXp)).ok, "valid winxp accepted");
    check(build(windowsSpec(OsFamily::Windows7)).ok, "valid win7 accepted");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    testDefaults();
    testLinuxXml();
    testWindowsXml();
    testLegacyWindowsXml();
    testEscapingAndOptionalIds();
    testValidation();
    testLegacyValidation();
    std::printf("%s: xmlbuilder %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
