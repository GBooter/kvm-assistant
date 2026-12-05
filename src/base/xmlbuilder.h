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
    Windows10,
    Windows11,
};

enum class Firmware {
    Bios,
    Uefi,
};

enum class DiskBus {
    Virtio,
    Sata,
};

enum class NicModel {
    Virtio,
    E1000e,
};

enum class VideoModel {
    Qxl,
    Vga,
    Virtio,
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
    QString isoPath;                   // 可空；安装介质
    QString extraIsoPath;              // 可空；第二光驱（Windows 的 virtio-win 驱动盘）
    QString network = QStringLiteral("default");
    NicModel nic = NicModel::Virtio;
    VideoModel video = VideoModel::Qxl;
    QString mac;                       // 空 = 交给 libvirt 生成
    bool tpm = false;                  // Win11 必须为 true
    bool smm = false;                  // Win11：Secure Boot 固件（secboot OVMF）要求 SMM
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

// Linux=BIOS/virtio/virtio/qxl；Windows10=UEFI/SATA/e1000e/vga（无 TPM）；
// Windows11 在 Windows10 基础上强制 TPM 2.0，并带 4 GiB/2 vCPU/64 GiB 下限。
DomainSpec defaultsFor(OsFamily os);

// 域名校验：空返回空串；非法返回中文原因。向导与 XmlBuilder 共用同一口径。
QString nameError(const QString &name);

// 校验并生成域 XML。任何校验失败 → ok=false、xml 为空、errors 列出全部原因。
BuildResult build(const DomainSpec &spec);

} // namespace xmlbuilder

#endif // XMLBUILDER_H
