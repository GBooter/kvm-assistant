# M2-⑤ XML 模板（XmlBuilder）影响分析

- 日期：2026-11-23
- 任务：M2 第一增量——域 XML 模板生成器（纯逻辑，不调用 libvirt）
- 方案依据：《KVM助手-详细开发指导方案.md》§2.3.1 域 XML 模板策略、§4.2 libvirt 集成
- 验收项：T-06（BIOS+virtio 创建，生成侧）、T-07（UEFI+TPM+SATA/e1000e，生成侧）、T-27（模板设备在位）、T-36（容量式磁盘参数）
- 风险等级：**P1**（新增基础模块；不改既有行为，不执行任何系统写操作）

## 1. 为什么先做

LibvirtService 能连上 libvirt，但没有域 XML 就建不了域；向导第 4 步、生命周期创建、M3a 克隆/快照回滚都要消费它。XmlBuilder 是纯字符串生成，可 100% 断言覆盖，不依赖 root/测试 VM，是本阶段能创造的最大单点价值。

## 2. 改动文件

| 文件 | 动作 |
|---|---|
| `src/base/xmlbuilder.h` | 新增：数据结构、校验与生成接口 |
| `src/base/xmlbuilder.cpp` | 新增：QXmlStreamWriter 生成 + 输入校验 |
| `src/CMakeLists.txt` | 加入构建源（无需新增链接库） |
| `tests/test_xmlbuilder.cpp` | 新增：断言式单测 |
| `tests/CMakeLists.txt` | 新增第 6 个测试目标 |
| `evidence/M2/M2-⑤_xmlbuilder_unit.log` | 实施后补：测试证据 |

## 3. 波及模块

- 基础层：新增 `xmlbuilder`，无既有模块改动。
- 后续消费者：M2-③ 生命周期、M2-④ 向导、M3a 克隆/快照（读-改-写）——本次只提供"新建域"生成，不实现读改写。
- 不触碰 UI、LibvirtService、PackageKit、helper。

## 4. 范围

### 做

- Linux（SeaBIOS）与 Windows 10/11（UEFI）两套新建安装模板；Win11 自动带 swtpm TPM 2.0。
- §2.3.1 "所有模板必含"的设备：ACPI/APIC、q35、host-passthrough、磁盘 `discard=unmap`、声卡+SPICE 音频、USB tablet、virtio-serial + spicevmc、qemu-ga 通道、virtio-rng、SPICE 仅监听 127.0.0.1。
- 磁盘／网卡／显卡按 OS 的默认模板（Linux virtio/virtio/qxl；Windows SATA/e1000e/vga），且允许调用方覆盖。
- 输入校验与 XML 转义；Win11 资源下限（4 GiB / 2 vCPU / 64 GiB）校验。
- `defaultsFor(OsFamily)` 提供模板默认值，供向导直接复用。

### 不做（明确留给后续）

- 不调用 `virDomainDefineXML`、不建卷、不导入 ISO、不做 libosinfo 识别。
- 不生成"导入已有磁盘"模板（M2-④ 向导实现时在同一模块小增量补）。
- 不做 XML 读-改-写（克隆/快照扩容属 M3a，需 C11 写前重读）。
- 不硬编码固件路径：OVMF 路径作为参数，默认取 P0 已验证的 `/usr/share/OVMF/OVMF_CODE_4M.fd` 与 `VARS_4M.fd`。

## 5. 数据结构（草案）

```cpp
namespace xmlbuilder {

enum class OsFamily { Linux, Windows10, Windows11 };
enum class Firmware { Bios, Uefi };
enum class DiskBus { Virtio, Sata };
enum class NicModel { Virtio, E1000e };
enum class VideoModel { Qxl, Vga, Virtio };

struct DomainSpec {
    QString name;
    QString uuid;                 // 空 = 交给 libvirt 生成
    QString description;
    int memoryMiB = 2048;
    int vcpu = 2;
    OsFamily os = OsFamily::Linux;
    Firmware firmware = Firmware::Bios;
    QString diskPath;
    QString diskFormat = QStringLiteral("qcow2");
    qint64 diskSizeGiB = 30;      // 仅用于下限校验，不写进 XML
    DiskBus diskBus = DiskBus::Virtio;
    QString isoPath;
    QString network = QStringLiteral("default");
    NicModel nic = NicModel::Virtio;
    VideoModel video = VideoModel::Qxl;
    QString mac;                  // 空 = 交给 libvirt 生成
    bool tpm = false;
    QString ovmfCodePath = QStringLiteral("/usr/share/OVMF/OVMF_CODE_4M.fd");
    QString ovmfVarsPath = QStringLiteral("/usr/share/OVMF/OVMF_VARS_4M.fd");
    QString nvramPath;            // 空 = 由域名推导
    QString spiceListen = QStringLiteral("127.0.0.1");
};

struct BuildResult {
    bool ok = false;
    QString xml;
    QStringList errors;
};

DomainSpec defaultsFor(OsFamily os);
BuildResult build(const DomainSpec &spec);

} // namespace xmlbuilder
```

## 6. 校验规则

| 输入 | 规则 |
|---|---|
| name | 非空，仅 `[A-Za-z0-9._-]`，拒绝空格/中文/斜杠 |
| uuid | 可空；非空须符合 8-4-4-4-12 十六进制 |
| memoryMiB / vcpu | > 0；Win11 ≥ 4096 MiB、≥ 2 |
| diskSizeGiB | > 0；Win11 ≥ 64 |
| diskPath | 非空；XML 转义 |
| isoPath | 可空；保留中文/空格，仅转义 |
| mac | 可空；非空须为 6 段十六进制 |
| Windows | 必须 UEFI；Win11 必须 tpm=true |
| UEFI | ovmfCodePath/ovmfVarsPath 非空 |

## 7. 断言清单（预计 ~28 条）

1. Linux 默认：BIOS + virtio 磁盘 + virtio 网卡 + qxl。
2. Windows 10 默认：UEFI + SATA + e1000e + vga，无 TPM。
3. Windows 11 默认：UEFI + TPM 2.0 + SATA + e1000e。
4. XML 可被 QXmlStreamReader 完整解析（well-formed）。
5. 通用设备在位：acpi/apic、q35、host-passthrough、discard=unmap、ich9 声卡、SPICE 音频、USB tablet、virtio-serial、spicevmc、qemu-ga、virtio-rng；Linux memballoon=virtio，Windows=none。
6. UEFI：loader pflash 路径、nvram 路径存在。
7. Win11：`tpm-crb` + `emulator version=2.0`。
8. 转义：description/diskPath/isoPath 含 `& < "` 时仍 well-formed 且值保留。
9. 中文/空格 ISO 路径（T-06 子项）原样保留。
10. 校验：空名、非法字符、Win11 配 BIOS、Win11 2 GiB/1 vCPU/32 GiB、非法 UUID/MAC → 各自报错；合法 Win11 → ok。
11. uuid/mac 为空时不生成对应元素。

## 8. 回归与环境

- 回归：`ctest` 全量 6/6；既有 5 个目标零改动。
- 环境依赖：无 root、无 D-Bus、无测试 VM；仅 Qt6::Core（QXmlStreamWriter/QXmlStreamReader）。
- 真实 `virDomainDefineXML` 与开机验证留 M2 集成阶段（需单独授权写操作，且禁止触碰宿主 `linux2022`）。

## 9. 回退点

`HEAD = a631e50`（fix(m1): 事务信号隔离）。新增文件为主，回退即删除新文件与两处 CMake 增量。

## 10. 未决与边界

- **B17 显卡定稿**：Windows 默认 vga（VGA 兼容回落），提供 `video` 覆盖；T-07 实测后定稿，不阻塞本期生成。
- **UEFI 固件路径**：默认用 P0 已验证路径；后续接入 domcapabilities 枚举时由调用方覆盖。
- **导入磁盘模板**：随 M2-④ 向导补，不在本期声称覆盖。
- 本期只宣称"生成侧子项"通过，不宣称 T-06/T-07 端到端通过。

## 授权请求

【授权请求】任务：M2-⑤ XmlBuilder 域 XML 模板
方案依据：§2.3.1 / §4.2，验收 T-06、T-07、T-27、T-36（生成侧子项）
改动摘要：新增 XmlBuilder（Linux/Windows10/11 模板 + 校验 + 转义）与 ~28 条单元断言，加入 CMake，不改既有模块。
风险等级：P1　回归范围：ctest 6/6（既有 5 目标零改动）
回退点：a631e50
请在确认后回复「授权执行」；如需调整范围请先告知。
