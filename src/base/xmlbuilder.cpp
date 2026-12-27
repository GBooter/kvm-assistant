#include "xmlbuilder.h"

#include <QDir>
#include <QRegularExpression>
#include <QXmlStreamWriter>

namespace xmlbuilder {

namespace {

bool validUuid(const QString &value)
{
    static const QRegularExpression re(
        QStringLiteral("^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-"
                       "[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$"));
    return re.match(value).hasMatch();
}

bool validMac(const QString &value)
{
    static const QRegularExpression re(
        QStringLiteral("^[0-9a-fA-F]{2}(:[0-9a-fA-F]{2}){5}$"));
    return re.match(value).hasMatch();
}

const char *nicModelName(NicModel model)
{
    switch (model) {
    case NicModel::E1000e:  return "e1000e";
    case NicModel::E1000:   return "e1000";
    case NicModel::Rtl8139: return "rtl8139";
    case NicModel::Ne2k:    return "ne2k_pci";
    case NicModel::Virtio:
    default:                return "virtio";
    }
}

const char *videoModelName(VideoModel model)
{
    switch (model) {
    case VideoModel::Vga:    return "vga";
    case VideoModel::Virtio: return "virtio";
    case VideoModel::Cirrus: return "cirrus";
    case VideoModel::Vmware: return "vmvga";
    case VideoModel::Qxl:
    default:                 return "qxl";
    }
}

const char *soundModelName(SoundModel model)
{
    switch (model) {
    case SoundModel::Ac97: return "ac97";
    case SoundModel::Sb16: return "sb16";
    case SoundModel::Ich9:
    default:               return "ich9";
    }
}

const char *usbModelName(UsbModel model)
{
    return model == UsbModel::Uhci ? "piix3-uhci" : "qemu-xhci";
}

const char *machineName(MachineType machine)
{
    return machine == MachineType::Pc ? "pc" : "q35";
}

bool isLegacyWindows(OsFamily os)
{
    return os == OsFamily::Windows98 || os == OsFamily::WindowsXp
           || os == OsFamily::Windows7;
}

const char *diskDeviceName(DiskBus bus)
{
    switch (bus) {
    case DiskBus::Ide:  return "hda";
    case DiskBus::Sata: return "sda";
    case DiskBus::Virtio:
    default:            return "vda";
    }
}

const char *diskBusName(DiskBus bus)
{
    switch (bus) {
    case DiskBus::Ide:  return "ide";
    case DiskBus::Sata: return "sata";
    case DiskBus::Virtio:
    default:            return "virtio";
    }
}

const char *cdromBusName(DiskBus bus)
{
    // 光驱不支持 virtio 总线：IDE 系统用 IDE，其余（virtio/SATA 系统盘）统一走 SATA。
    return bus == DiskBus::Ide ? "ide" : "sata";
}

const char *cdromDeviceName(DiskBus bus)
{
    switch (bus) {
    case DiskBus::Ide:  return "hdb";
    case DiskBus::Sata: return "sdb";
    case DiskBus::Virtio:
    default:            return "sda";
    }
}

const char *extraCdromDeviceName(DiskBus bus)
{
    switch (bus) {
    case DiskBus::Ide:  return "hdc";
    case DiskBus::Sata: return "sdc";
    case DiskBus::Virtio:
    default:            return "sdb";
    }
}

} // namespace

DomainSpec defaultsFor(OsFamily os)
{
    DomainSpec spec;
    spec.os = os;
    switch (os) {
    case OsFamily::Windows98:
        // 98/Me 系列：必须 i440fx + BIOS + IDE，且关闭 ACPI/APIC。
        // 显卡用 Cirrus（98 自带驱动）、声卡 SB16、网卡 NE2000、USB 1.1。
        spec.memoryMiB = 512;
        spec.vcpu = 1;
        spec.diskSizeGiB = 8;
        spec.firmware = Firmware::Bios;
        spec.machine = MachineType::Pc;
        spec.diskBus = DiskBus::Ide;
        spec.nic = NicModel::Ne2k;
        spec.video = VideoModel::Cirrus;
        spec.sound = SoundModel::Sb16;
        spec.usb = UsbModel::Uhci;
        spec.acpi = false;
        spec.apic = false;
        spec.tablet = false;
        spec.virtioChannels = false;
        spec.cpuModel = QStringLiteral("pentium3");
        spec.tpm = false;
        break;
    case OsFamily::WindowsXp:
        spec.memoryMiB = 1024;
        spec.vcpu = 1;
        spec.diskSizeGiB = 20;
        spec.firmware = Firmware::Bios;
        spec.machine = MachineType::Pc;
        spec.diskBus = DiskBus::Ide;
        spec.nic = NicModel::E1000;
        spec.video = VideoModel::Vga;
        spec.sound = SoundModel::Ac97;
        spec.usb = UsbModel::Uhci;
        spec.tpm = false;
        break;
    case OsFamily::Windows7:
        spec.memoryMiB = 2048;
        spec.vcpu = 2;
        spec.diskSizeGiB = 40;
        spec.firmware = Firmware::Bios;
        spec.machine = MachineType::Pc;
        spec.diskBus = DiskBus::Ide;
        spec.nic = NicModel::E1000;
        spec.video = VideoModel::Vga;
        spec.sound = SoundModel::Ich9;
        spec.usb = UsbModel::Uhci;
        spec.tpm = false;
        break;
    case OsFamily::Windows10:
        spec.memoryMiB = 4096;
        spec.diskSizeGiB = 64;
        spec.firmware = Firmware::Uefi;
        spec.diskBus = DiskBus::Sata;
        spec.nic = NicModel::E1000e;
        spec.video = VideoModel::Vga;   // B17：实测定稿 VGA（安装器无 QXL 驱动依赖）
        spec.tpm = false;
        break;
    case OsFamily::Windows11:
        spec.memoryMiB = 4096;
        spec.diskSizeGiB = 64;
        spec.firmware = Firmware::Uefi;
        spec.diskBus = DiskBus::Sata;
        spec.nic = NicModel::E1000e;
        spec.video = VideoModel::Vga;   // B17：实测定稿 VGA（安装器无 QXL 驱动依赖）
        spec.tpm = true;
        // Win11 安装器要求 Secure Boot：使用 secboot OVMF 并启用 SMM（实测非 secboot 会报
        // “这台电脑当前不满足 Windows 11 系统要求：该电脑必须支持安全启动”）。
        spec.ovmfCodePath = QStringLiteral("/usr/share/OVMF/OVMF_CODE_4M.secboot.fd");
        spec.smm = true;
        break;
    case OsFamily::Linux:
    default:
        // deepin 25 等现代桌面发行版在 2 GiB 内存 / 30 GiB 磁盘下安装器会黑屏或失败；
        // 默认给 4 GiB 内存 / 64 GiB 磁盘，向导仍按宿主资源自动裁剪。
        spec.memoryMiB = 4096;
        spec.diskSizeGiB = 64;
        spec.firmware = Firmware::Bios;
        spec.diskBus = DiskBus::Virtio;
        spec.nic = NicModel::Virtio;
        spec.video = VideoModel::Qxl;
        spec.tpm = false;
        break;
    }
    return spec;
}

QString nameError(const QString &name)
{
    if (name.isEmpty())
        return QStringLiteral("名称不能为空");
    if (name == QLatin1String(".") || name == QLatin1String(".."))
        return QStringLiteral("名称不能为 . 或 ..");
    for (const QChar c : name) {
        const ushort u = c.unicode();
        const bool asciiAlnum = (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z')
                                || (u >= '0' && u <= '9');
        if (!asciiAlnum && c != QLatin1Char('.') && c != QLatin1Char('_')
            && c != QLatin1Char('-'))
            return QStringLiteral("名称只能包含英文字母、数字、点、下划线和连字符（不支持中文）");
    }
    return QString();
}

BuildResult build(const DomainSpec &spec)
{
    BuildResult result;

    const QString nameProblem = nameError(spec.name);
    if (!nameProblem.isEmpty())
        result.errors << nameProblem;
    if (spec.memoryMiB <= 0)
        result.errors << QStringLiteral("内存必须大于 0");
    if (spec.vcpu <= 0)
        result.errors << QStringLiteral("CPU 核数必须大于 0");
    if (spec.diskPath.isEmpty())
        result.errors << QStringLiteral("磁盘路径不能为空");
    else if (!QDir::isAbsolutePath(spec.diskPath))
        result.errors << QStringLiteral("磁盘路径必须是绝对路径");
    if (!spec.isoPath.isEmpty() && !QDir::isAbsolutePath(spec.isoPath))
        result.errors << QStringLiteral("ISO 路径必须是绝对路径");
    if (!spec.extraIsoPath.isEmpty() && !QDir::isAbsolutePath(spec.extraIsoPath))
        result.errors << QStringLiteral("第二 ISO 路径必须是绝对路径");
    if (!spec.uuid.isEmpty() && !validUuid(spec.uuid))
        result.errors << QStringLiteral("UUID 格式不正确");
    if (!spec.mac.isEmpty() && !validMac(spec.mac))
        result.errors << QStringLiteral("MAC 地址格式不正确");
    if (spec.diskFormat.isEmpty())
        result.errors << QStringLiteral("磁盘格式不能为空");
    if (spec.network.isEmpty())
        result.errors << QStringLiteral("网络名称不能为空");
    if (spec.spiceListen.isEmpty())
        result.errors << QStringLiteral("SPICE 监听地址不能为空");

    if (spec.os == OsFamily::Windows10 || spec.os == OsFamily::Windows11) {
        if (spec.firmware != Firmware::Uefi)
            result.errors << QStringLiteral("Windows 10/11 必须使用 UEFI 固件");
    }
    if (isLegacyWindows(spec.os)) {
        if (spec.firmware != Firmware::Bios)
            result.errors << QStringLiteral("Windows 98/XP/7 必须使用 BIOS 固件");
        if (spec.diskBus != DiskBus::Ide)
            result.errors << QStringLiteral("Windows 98/XP/7 必须使用 IDE 磁盘");
    }
    if (spec.os == OsFamily::Windows98) {
        if (spec.vcpu > 1)
            result.errors << QStringLiteral("Windows 98 只支持 1 个 CPU");
        if (spec.memoryMiB > 1024)
            result.errors << QStringLiteral("Windows 98 内存不得超过 1 GiB");
        if (spec.diskSizeGiB > 128)
            result.errors << QStringLiteral("Windows 98 磁盘不得超过 128 GiB");
    }
    if (spec.os == OsFamily::WindowsXp) {
        if (spec.vcpu > 2)
            result.errors << QStringLiteral("Windows XP 最多支持 2 个 CPU");
        if (spec.memoryMiB > 4096)
            result.errors << QStringLiteral("Windows XP 内存不得超过 4 GiB");
    }
    if (spec.os == OsFamily::Windows11) {
        if (!spec.tpm)
            result.errors << QStringLiteral("Windows 11 必须启用 TPM 2.0");
        if (!spec.smm)
            result.errors << QStringLiteral("Windows 11 必须启用安全启动（SMM）");
        if (spec.memoryMiB < 4096)
            result.errors << QStringLiteral("Windows 11 内存不得低于 4 GiB");
        if (spec.vcpu < 2)
            result.errors << QStringLiteral("Windows 11 CPU 不得少于 2 核");
        if (spec.diskSizeGiB < 64)
            result.errors << QStringLiteral("Windows 11 磁盘不得小于 64 GiB");
    }
    if (spec.firmware == Firmware::Uefi
        && (spec.ovmfCodePath.isEmpty() || spec.ovmfVarsPath.isEmpty())) {
        result.errors << QStringLiteral("UEFI 固件路径不能为空");
    }

    if (!result.errors.isEmpty())
        return result;

    QXmlStreamWriter w(&result.xml);
    w.setAutoFormatting(true);
    w.writeStartDocument();

    w.writeStartElement(QStringLiteral("domain"));
    w.writeAttribute(QStringLiteral("type"), QStringLiteral("kvm"));

    w.writeTextElement(QStringLiteral("name"), spec.name);
    if (!spec.uuid.isEmpty())
        w.writeTextElement(QStringLiteral("uuid"), spec.uuid);
    if (!spec.description.isEmpty())
        w.writeTextElement(QStringLiteral("description"), spec.description);

    w.writeStartElement(QStringLiteral("memory"));
    w.writeAttribute(QStringLiteral("unit"), QStringLiteral("MiB"));
    w.writeCharacters(QString::number(spec.memoryMiB));
    w.writeEndElement();
    w.writeTextElement(QStringLiteral("vcpu"), QString::number(spec.vcpu));

    // ---- OS / 固件 ----
    w.writeStartElement(QStringLiteral("os"));
    w.writeStartElement(QStringLiteral("type"));
    w.writeAttribute(QStringLiteral("arch"), QStringLiteral("x86_64"));
    w.writeAttribute(QStringLiteral("machine"), QLatin1String(machineName(spec.machine)));
    w.writeCharacters(QStringLiteral("hvm"));
    w.writeEndElement();

    if (spec.firmware == Firmware::Uefi) {
        w.writeStartElement(QStringLiteral("loader"));
        w.writeAttribute(QStringLiteral("readonly"), QStringLiteral("yes"));
        w.writeAttribute(QStringLiteral("type"), QStringLiteral("pflash"));
        w.writeCharacters(spec.ovmfCodePath);
        w.writeEndElement();

        const QString nvram = spec.nvramPath.isEmpty()
            ? QStringLiteral("/var/lib/libvirt/qemu/nvram/%1_VARS.fd").arg(spec.name)
            : spec.nvramPath;
        w.writeStartElement(QStringLiteral("nvram"));
        w.writeAttribute(QStringLiteral("template"), spec.ovmfVarsPath);
        w.writeCharacters(nvram);
        w.writeEndElement();
    }

    // 硬盘优先：空盘或未完成安装时 BIOS/UEFI 会自动回落到下一项光盘启动；
    // 系统安装完成后重启将直接从硬盘引导，避免再次进入 ISO 安装器。
    w.writeStartElement(QStringLiteral("boot"));
    w.writeAttribute(QStringLiteral("dev"), QStringLiteral("hd"));
    w.writeEndElement();
    if (!spec.isoPath.isEmpty()) {
        w.writeStartElement(QStringLiteral("boot"));
        w.writeAttribute(QStringLiteral("dev"), QStringLiteral("cdrom"));
        w.writeEndElement();
    }
    w.writeEndElement(); // os

    // ---- 通用特性（E6：UEFI 缺 ACPI 会直接 define 失败）----
    if (spec.acpi || spec.apic || spec.smm) {
        w.writeStartElement(QStringLiteral("features"));
        if (spec.acpi)
            w.writeEmptyElement(QStringLiteral("acpi"));
        if (spec.apic)
            w.writeEmptyElement(QStringLiteral("apic"));
        if (spec.smm) {
            w.writeStartElement(QStringLiteral("smm"));
            w.writeAttribute(QStringLiteral("state"), QStringLiteral("on"));
            w.writeEndElement();
        }
        w.writeEndElement();
    }

    if (spec.cpuModel.isEmpty()) {
        w.writeStartElement(QStringLiteral("cpu"));
        w.writeAttribute(QStringLiteral("mode"), QStringLiteral("host-passthrough"));
        w.writeEndElement();
    } else {
        // 旧系统（如 Windows 98）无法处理现代 CPU 的部分特性，使用固定模型。
        w.writeStartElement(QStringLiteral("cpu"));
        w.writeAttribute(QStringLiteral("mode"), QStringLiteral("custom"));
        w.writeAttribute(QStringLiteral("match"), QStringLiteral("exact"));
        w.writeAttribute(QStringLiteral("check"), QStringLiteral("none"));
        w.writeStartElement(QStringLiteral("model"));
        w.writeAttribute(QStringLiteral("fallback"), QStringLiteral("allow"));
        w.writeCharacters(spec.cpuModel);
        w.writeEndElement();
        w.writeEndElement();
    }

    // ---- 设备 ----
    w.writeStartElement(QStringLiteral("devices"));

    if (spec.diskBus == DiskBus::Ide) {
        w.writeStartElement(QStringLiteral("controller"));
        w.writeAttribute(QStringLiteral("type"), QStringLiteral("ide"));
        w.writeAttribute(QStringLiteral("index"), QStringLiteral("0"));
        w.writeEndElement();
    } else if (spec.diskBus == DiskBus::Sata
               || (spec.diskBus == DiskBus::Virtio && !spec.isoPath.isEmpty())) {
        w.writeStartElement(QStringLiteral("controller"));
        w.writeAttribute(QStringLiteral("type"), QStringLiteral("sata"));
        w.writeAttribute(QStringLiteral("index"), QStringLiteral("0"));
        w.writeEndElement();
    }

    w.writeStartElement(QStringLiteral("controller"));
    w.writeAttribute(QStringLiteral("type"), QStringLiteral("usb"));
    w.writeAttribute(QStringLiteral("index"), QStringLiteral("0"));
    w.writeAttribute(QStringLiteral("model"), QLatin1String(usbModelName(spec.usb)));
    w.writeEndElement();

    if (spec.virtioChannels) {
        w.writeStartElement(QStringLiteral("controller"));
        w.writeAttribute(QStringLiteral("type"), QStringLiteral("virtio-serial"));
        w.writeAttribute(QStringLiteral("index"), QStringLiteral("0"));
        w.writeEndElement();
    }

    // 系统盘
    w.writeStartElement(QStringLiteral("disk"));
    w.writeAttribute(QStringLiteral("type"), QStringLiteral("file"));
    w.writeAttribute(QStringLiteral("device"), QStringLiteral("disk"));
    w.writeStartElement(QStringLiteral("driver"));
    w.writeAttribute(QStringLiteral("name"), QStringLiteral("qemu"));
    w.writeAttribute(QStringLiteral("type"), spec.diskFormat);
    if (spec.diskFormat == QLatin1String("qcow2"))
        w.writeAttribute(QStringLiteral("discard"), QStringLiteral("unmap"));
    w.writeEndElement();
    w.writeStartElement(QStringLiteral("source"));
    w.writeAttribute(QStringLiteral("file"), spec.diskPath);
    w.writeEndElement();
    w.writeStartElement(QStringLiteral("target"));
    w.writeAttribute(QStringLiteral("dev"), QLatin1String(diskDeviceName(spec.diskBus)));
    w.writeAttribute(QStringLiteral("bus"), QLatin1String(diskBusName(spec.diskBus)));
    w.writeEndElement();
    w.writeEndElement();

    // 安装介质
    if (!spec.isoPath.isEmpty()) {
        w.writeStartElement(QStringLiteral("disk"));
        w.writeAttribute(QStringLiteral("type"), QStringLiteral("file"));
        w.writeAttribute(QStringLiteral("device"), QStringLiteral("cdrom"));
        w.writeStartElement(QStringLiteral("driver"));
        w.writeAttribute(QStringLiteral("name"), QStringLiteral("qemu"));
        w.writeAttribute(QStringLiteral("type"), QStringLiteral("raw"));
        w.writeEndElement();
        w.writeStartElement(QStringLiteral("source"));
        w.writeAttribute(QStringLiteral("file"), spec.isoPath);
        w.writeEndElement();
        w.writeStartElement(QStringLiteral("target"));
        w.writeAttribute(QStringLiteral("dev"), QLatin1String(cdromDeviceName(spec.diskBus)));
        w.writeAttribute(QStringLiteral("bus"), QLatin1String(cdromBusName(spec.diskBus)));
        w.writeEndElement();
        w.writeEmptyElement(QStringLiteral("readonly"));
        w.writeEndElement();
    }

    // 第二光驱：Windows 可选 virtio-win 驱动盘（用户自备，不内置）
    if (!spec.extraIsoPath.isEmpty()) {
        w.writeStartElement(QStringLiteral("disk"));
        w.writeAttribute(QStringLiteral("type"), QStringLiteral("file"));
        w.writeAttribute(QStringLiteral("device"), QStringLiteral("cdrom"));
        w.writeStartElement(QStringLiteral("driver"));
        w.writeAttribute(QStringLiteral("name"), QStringLiteral("qemu"));
        w.writeAttribute(QStringLiteral("type"), QStringLiteral("raw"));
        w.writeEndElement();
        w.writeStartElement(QStringLiteral("source"));
        w.writeAttribute(QStringLiteral("file"), spec.extraIsoPath);
        w.writeEndElement();
        w.writeStartElement(QStringLiteral("target"));
        w.writeAttribute(QStringLiteral("dev"), QLatin1String(extraCdromDeviceName(spec.diskBus)));
        w.writeAttribute(QStringLiteral("bus"), QLatin1String(cdromBusName(spec.diskBus)));
        w.writeEndElement();
        w.writeEmptyElement(QStringLiteral("readonly"));
        w.writeEndElement();
    }

    // 网卡
    w.writeStartElement(QStringLiteral("interface"));
    w.writeAttribute(QStringLiteral("type"), QStringLiteral("network"));
    w.writeStartElement(QStringLiteral("source"));
    w.writeAttribute(QStringLiteral("network"), spec.network);
    w.writeEndElement();
    w.writeStartElement(QStringLiteral("model"));
    w.writeAttribute(QStringLiteral("type"), QLatin1String(nicModelName(spec.nic)));
    w.writeEndElement();
    if (!spec.mac.isEmpty()) {
        w.writeStartElement(QStringLiteral("mac"));
        w.writeAttribute(QStringLiteral("address"), spec.mac);
        w.writeEndElement();
    }
    w.writeEndElement();

    // 显示
    w.writeStartElement(QStringLiteral("graphics"));
    w.writeAttribute(QStringLiteral("type"), QStringLiteral("spice"));
    w.writeAttribute(QStringLiteral("autoport"), QStringLiteral("yes"));
    w.writeAttribute(QStringLiteral("listen"), spec.spiceListen);
    w.writeEndElement();

    w.writeStartElement(QStringLiteral("video"));
    w.writeStartElement(QStringLiteral("model"));
    w.writeAttribute(QStringLiteral("type"), QLatin1String(videoModelName(spec.video)));
    w.writeEndElement();
    w.writeEndElement();

    // 声音 + SPICE 音频后端
    w.writeStartElement(QStringLiteral("audio"));
    w.writeAttribute(QStringLiteral("id"), QStringLiteral("1"));
    w.writeAttribute(QStringLiteral("type"), QStringLiteral("spice"));
    w.writeEndElement();

    w.writeStartElement(QStringLiteral("sound"));
    w.writeAttribute(QStringLiteral("model"), QLatin1String(soundModelName(spec.sound)));
    w.writeStartElement(QStringLiteral("audio"));
    w.writeAttribute(QStringLiteral("id"), QStringLiteral("1"));
    w.writeEndElement();
    w.writeEndElement();

    // 绝对指针（Windows 98 使用 PS/2 相对指针）
    if (spec.tablet) {
        w.writeStartElement(QStringLiteral("input"));
        w.writeAttribute(QStringLiteral("type"), QStringLiteral("tablet"));
        w.writeAttribute(QStringLiteral("bus"), QStringLiteral("usb"));
        w.writeEndElement();
    }

    if (spec.virtioChannels) {
        // 剪贴板/自动分辨率（宿主侧通道）
        w.writeStartElement(QStringLiteral("channel"));
        w.writeAttribute(QStringLiteral("type"), QStringLiteral("spicevmc"));
        w.writeStartElement(QStringLiteral("target"));
        w.writeAttribute(QStringLiteral("type"), QStringLiteral("virtio"));
        w.writeAttribute(QStringLiteral("name"), QStringLiteral("com.redhat.spice.0"));
        w.writeEndElement();
        w.writeEndElement();

        // qemu-guest-agent
        w.writeStartElement(QStringLiteral("channel"));
        w.writeAttribute(QStringLiteral("type"), QStringLiteral("unix"));
        w.writeStartElement(QStringLiteral("target"));
        w.writeAttribute(QStringLiteral("type"), QStringLiteral("virtio"));
        w.writeAttribute(QStringLiteral("name"), QStringLiteral("org.qemu.guest_agent.0"));
        w.writeEndElement();
        w.writeEndElement();

        // 熵源
        w.writeStartElement(QStringLiteral("rng"));
        w.writeAttribute(QStringLiteral("model"), QStringLiteral("virtio"));
        w.writeStartElement(QStringLiteral("backend"));
        w.writeAttribute(QStringLiteral("model"), QStringLiteral("random"));
        w.writeCharacters(QStringLiteral("/dev/urandom"));
        w.writeEndElement();
        w.writeEndElement();
    }

    if (spec.tpm) {
        w.writeStartElement(QStringLiteral("tpm"));
        w.writeAttribute(QStringLiteral("model"), QStringLiteral("tpm-crb"));
        w.writeStartElement(QStringLiteral("backend"));
        w.writeAttribute(QStringLiteral("type"), QStringLiteral("emulator"));
        w.writeAttribute(QStringLiteral("version"), QStringLiteral("2.0"));
        w.writeEndElement();
        w.writeEndElement();
    }

    // Windows 免驱阶段关闭 balloon，避免未知设备（方案 §2.3.1）
    w.writeStartElement(QStringLiteral("memballoon"));
    w.writeAttribute(QStringLiteral("model"),
                     spec.os == OsFamily::Linux ? QStringLiteral("virtio")
                                                : QStringLiteral("none"));
    w.writeEndElement();

    // 串口控制台：独立于客户机图形栈，系统升级/Xorg 重启时仍能看到文本日志。
    w.writeStartElement(QStringLiteral("serial"));
    w.writeAttribute(QStringLiteral("type"), QStringLiteral("pty"));
    w.writeStartElement(QStringLiteral("target"));
    w.writeAttribute(QStringLiteral("port"), QStringLiteral("0"));
    w.writeEndElement();
    w.writeEndElement();
    w.writeStartElement(QStringLiteral("console"));
    w.writeAttribute(QStringLiteral("type"), QStringLiteral("pty"));
    w.writeStartElement(QStringLiteral("target"));
    w.writeAttribute(QStringLiteral("type"), QStringLiteral("serial"));
    w.writeAttribute(QStringLiteral("port"), QStringLiteral("0"));
    w.writeEndElement();
    w.writeEndElement();

    w.writeEndElement(); // devices
    w.writeEndElement(); // domain
    w.writeEndDocument();

    result.ok = true;
    return result;
}

} // namespace xmlbuilder
