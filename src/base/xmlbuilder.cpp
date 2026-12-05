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
    return model == NicModel::E1000e ? "e1000e" : "virtio";
}

const char *videoModelName(VideoModel model)
{
    switch (model) {
    case VideoModel::Vga:    return "vga";
    case VideoModel::Virtio: return "virtio";
    case VideoModel::Qxl:
    default:                 return "qxl";
    }
}

} // namespace

DomainSpec defaultsFor(OsFamily os)
{
    DomainSpec spec;
    spec.os = os;
    switch (os) {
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
        spec.memoryMiB = 2048;
        spec.diskSizeGiB = 30;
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
            return QStringLiteral("名称只能包含字母、数字、点、下划线和连字符");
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
            result.errors << QStringLiteral("Windows 必须使用 UEFI 固件");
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
    w.writeAttribute(QStringLiteral("machine"), QStringLiteral("q35"));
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

    if (!spec.isoPath.isEmpty()) {
        w.writeStartElement(QStringLiteral("boot"));
        w.writeAttribute(QStringLiteral("dev"), QStringLiteral("cdrom"));
        w.writeEndElement();
    }
    w.writeStartElement(QStringLiteral("boot"));
    w.writeAttribute(QStringLiteral("dev"), QStringLiteral("hd"));
    w.writeEndElement();
    w.writeEndElement(); // os

    // ---- 通用特性（E6：UEFI 缺 ACPI 会直接 define 失败）----
    w.writeStartElement(QStringLiteral("features"));
    w.writeEmptyElement(QStringLiteral("acpi"));
    w.writeEmptyElement(QStringLiteral("apic"));
    if (spec.smm) {
        w.writeStartElement(QStringLiteral("smm"));
        w.writeAttribute(QStringLiteral("state"), QStringLiteral("on"));
        w.writeEndElement();
    }
    w.writeEndElement();

    w.writeStartElement(QStringLiteral("cpu"));
    w.writeAttribute(QStringLiteral("mode"), QStringLiteral("host-passthrough"));
    w.writeEndElement();

    // ---- 设备 ----
    w.writeStartElement(QStringLiteral("devices"));

    const bool sataDisk = spec.diskBus == DiskBus::Sata;
    if (sataDisk || !spec.isoPath.isEmpty()) {
        w.writeStartElement(QStringLiteral("controller"));
        w.writeAttribute(QStringLiteral("type"), QStringLiteral("sata"));
        w.writeAttribute(QStringLiteral("index"), QStringLiteral("0"));
        w.writeEndElement();
    }

    w.writeStartElement(QStringLiteral("controller"));
    w.writeAttribute(QStringLiteral("type"), QStringLiteral("usb"));
    w.writeAttribute(QStringLiteral("index"), QStringLiteral("0"));
    w.writeAttribute(QStringLiteral("model"), QStringLiteral("qemu-xhci"));
    w.writeEndElement();

    w.writeStartElement(QStringLiteral("controller"));
    w.writeAttribute(QStringLiteral("type"), QStringLiteral("virtio-serial"));
    w.writeAttribute(QStringLiteral("index"), QStringLiteral("0"));
    w.writeEndElement();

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
    w.writeAttribute(QStringLiteral("dev"), sataDisk ? QStringLiteral("sda")
                                                     : QStringLiteral("vda"));
    w.writeAttribute(QStringLiteral("bus"), sataDisk ? QStringLiteral("sata")
                                                     : QStringLiteral("virtio"));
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
        w.writeAttribute(QStringLiteral("dev"), sataDisk ? QStringLiteral("sdb")
                                                         : QStringLiteral("sda"));
        w.writeAttribute(QStringLiteral("bus"), QStringLiteral("sata"));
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
        w.writeAttribute(QStringLiteral("dev"), sataDisk ? QStringLiteral("sdc")
                                                         : QStringLiteral("sdb"));
        w.writeAttribute(QStringLiteral("bus"), QStringLiteral("sata"));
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

    // 声音（q35 用 ich9 HDA）+ SPICE 音频后端
    w.writeStartElement(QStringLiteral("audio"));
    w.writeAttribute(QStringLiteral("id"), QStringLiteral("1"));
    w.writeAttribute(QStringLiteral("type"), QStringLiteral("spice"));
    w.writeEndElement();

    w.writeStartElement(QStringLiteral("sound"));
    w.writeAttribute(QStringLiteral("model"), QStringLiteral("ich9"));
    w.writeStartElement(QStringLiteral("audio"));
    w.writeAttribute(QStringLiteral("id"), QStringLiteral("1"));
    w.writeEndElement();
    w.writeEndElement();

    // 绝对指针
    w.writeStartElement(QStringLiteral("input"));
    w.writeAttribute(QStringLiteral("type"), QStringLiteral("tablet"));
    w.writeAttribute(QStringLiteral("bus"), QStringLiteral("usb"));
    w.writeEndElement();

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

    w.writeEndElement(); // devices
    w.writeEndElement(); // domain
    w.writeEndDocument();

    result.ok = true;
    return result;
}

} // namespace xmlbuilder
