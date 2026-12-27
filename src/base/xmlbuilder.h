#ifndef XMLBUILDER_H
#define XMLBUILDER_H

// M2-⑤ 域 XML 模板生成（方案 §2.3.1 / §4.2）。
// 纯逻辑：只产出字符串，不调用 libvirt、不建卷、不写文件，便于断言式单测。
// 生成结果由 LibvirtService 交给 virDomainDefineXML；本模块不执行任何系统写操作。

#include <QString>
#include <QStringList>

namespace xmlbuilder {

enum class OsFamily {
    Linux,
    Windows98,
    WindowsXp,
    Windows7,
    Windows10,
    Windows11,
};

enum class Firmware {
    Bios,
    Uefi,
};

enum class MachineType {
    Q35,
    Pc,
};

enum class DiskBus {
    Virtio,
    Sata,
    Ide,
};

enum class NicModel {
    Virtio,
    E1000e,
    E1000,
    Rtl8139,
    Ne2k,
};

enum class VideoModel {
    Qxl,
    Vga,
    Virtio,
    Cirrus,
    Vmware,
};

enum class SoundModel {
    Ich9,
    Ac97,
    Sb16,
};

enum class UsbModel {
    Xhci,
    Uhci,
};

struct DomainSpec {
    QString name;                      // libvirt 域名，仅 [A-Za-z0-9._-]
    QString uuid;                      // 空 = 交给 libvirt 生成
    QString description;               // 可空
    int memoryMiB = 2048;
    int vcpu = 2;
    OsFamily os = OsFamily::Linux;
    Firmware firmware = Firmware::Bios;
    QString diskPath;                  // 系统盘卷路径（绝对路径）
    QString diskFormat = QStringLiteral("qcow2");
    qint64 diskSizeGiB = 30;           // 仅用于下限校验，不写入 XML
    DiskBus diskBus = DiskBus::Virtio;
    MachineType machine = MachineType::Q35;
    QString isoPath;                   // 可空；安装介质
    QString extraIsoPath;              // 可空；第二光驱（Windows 的 virtio-win 驱动盘）
    QString network = QStringLiteral("default");
    NicModel nic = NicModel::Virtio;
    VideoModel video = VideoModel::Qxl;
    SoundModel sound = SoundModel::Ich9;
    UsbModel usb = UsbModel::Xhci;
    QString mac;                       // 空 = 交给 libvirt 生成
    bool tpm = false;                  // Win11 必须为 true
    bool smm = false;                  // Win11：Secure Boot 固件（secboot OVMF）要求 SMM
    bool acpi = true;                  // Win98 关闭（避免 ACPI HAL 兼容问题）
    bool apic = true;
    bool tablet = true;                // Win98 使用 PS/2 相对指针
    bool virtioChannels = true;        // virtio-serial / spicevmc / qemu-ga / rng；Win98 无驱动
    QString cpuModel;                  // 非空 = 自定义 CPU 模型（如 Win98 的 pentium3）
    QString ovmfCodePath = QStringLiteral("/usr/share/OVMF/OVMF_CODE_4M.fd");
    QString ovmfVarsPath = QStringLiteral("/usr/share/OVMF/OVMF_VARS_4M.fd");
    QString nvramPath;                 // 空 = 由域名推导
    QString spiceListen = QStringLiteral("127.0.0.1");
};

struct BuildResult {
    bool ok = false;
    QString xml;
    QStringList errors;
};

// Linux=BIOS/virtio/virtio/qxl；
// Windows 98/XP/7=BIOS/i440fx/IDE + 免驱网卡/显卡/声卡（旧系统兼容）；
// Windows10=UEFI/SATA/e1000e/vga（无 TPM）；Windows11 在 Windows10 基础上强制 TPM 2.0。
DomainSpec defaultsFor(OsFamily os);

// 域名校验：空返回空串；非法返回中文原因。向导与 XmlBuilder 共用同一口径。
QString nameError(const QString &name);

// 校验并生成域 XML。任何校验失败 → ok=false、xml 为空、errors 列出全部原因。
BuildResult build(const DomainSpec &spec);

} // namespace xmlbuilder

#endif // XMLBUILDER_H
