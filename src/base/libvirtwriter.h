#ifndef LIBVIRTWRITER_H
#define LIBVIRTWRITER_H

// M2-C1~C5 写操作封装（方案 §2.2 / §2.3）。
// 设计：读连接保持只读；每个写操作临时打开 qemu:///system RW 连接，执行后立即关闭。
// 所有写操作只由 LibvirtWorker 在专属线程调用；UI 不直接触碰 libvirt。

#include "base/xmlbuilder.h"

#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace libvirtwrite {

constexpr char RW_URI[] = "qemu:///system";

// ---- 纯函数（可单测）----
// "Ctrl+Alt+Del" → Linux input-event-codes；未知键或空串返回空并写 error。
QVector<uint> keyCodesFor(const QString &combo, QString *error);
inline bool isUefiXml(const QString &xml)
{
    return xml.contains(QStringLiteral("type=\"pflash\""))
           || xml.contains(QStringLiteral("type='pflash'"))
           || xml.contains(QStringLiteral("firmware=\"efi\""))
           || xml.contains(QStringLiteral("firmware='efi'"));
}
// 仅返回 device='disk' 且 type='file' 的 source file，跳过光驱与网络盘。
QStringList diskPathsFromXml(const QString &xml);
bool canRename(bool uefi, bool active, QString *reason);

// ---- 写操作（短连接 RW）----
bool startDomain(const QString &name, QString *error);
bool shutdownDomain(const QString &name, QString *error);
bool forceOffDomain(const QString &name, QString *error);
// 强制重启：等价于先 forceOff（destroy）再 start（create），供系统卡死时使用。
bool forceRebootDomain(const QString &name, QString *error);
bool pauseDomain(const QString &name, QString *error);
bool resumeDomain(const QString &name, QString *error);
bool rebootDomain(const QString &name, QString *error);

bool saveState(const QString &name, QString *error);
bool restoreState(const QString &name, QString *error);
bool discardSavedState(const QString &name, QString *error);
bool hasManagedSave(const QString &name, bool *has, QString *error);

bool renameDomain(const QString &oldName, const QString &newName, QString *error);
bool setNote(const QString &name, const QString &note, QString *error);
bool removeDomain(const QString &name, bool removeDisks, QString *error);

bool sendKey(const QString &name, const QString &combo, QString *error);
bool changeMedia(const QString &name, const QString &isoPath, QString *error);

// ---- M3a 配置中心写操作 ----
// 快照：创建（includeMemory 用于运行中的 BIOS 域）、回滚、删除。
// 删除默认保留子快照（不传 CHILDREN），由 libvirt 处理挂接。
bool createSnapshot(const QString &domainName, const QString &snapshotName,
                    const QString &description, bool includeMemory, QString *error);
bool revertSnapshot(const QString &domainName, const QString &snapshotName, QString *error);
bool deleteSnapshot(const QString &domainName, const QString &snapshotName,
                    bool deleteChildren, QString *error);

// 存储池：新建目录池、删除池（可选连带删卷；引用检查由调用方先做）。
bool defineDirectoryPool(const QString &poolName, const QString &path, QString *error);
bool deletePool(const QString &poolName, bool deleteVolumes, QString *error);
// 启动存储池（若尚未活动）并开启开机自启；用于存储池详情的“启动/设为开机自启”。
bool ensurePoolRunningAutostart(const QString &poolName, QString *error);

// 磁盘扩容（T-09）：仅增长；含内部快照时拒绝。运行中走 virDomainBlockResize，
// 关机态直接扩卷（qcow2），下次启动生效。
bool resizeDisk(const QString &domainName, const QString &diskTarget,
                qint64 newCapacityBytes, QString *error);

using ProgressCallback = std::function<void(int percent, const QString &message)>;

// ---- 克隆 / 迁移（M3a-D4 / T-10、T-13）----
// 字节级卷复制，保留 qcow2 内部快照；要求源域关机。
using CancelCheck = std::function<bool()>;

// 迁移全部本地磁盘到目标池；成功后更新域 XML；deleteOld 时删除旧卷。
bool migrateDisks(const QString &domainName, const QString &targetPoolName, bool deleteOld,
                  const ProgressCallback &progress, const CancelCheck &cancelled,
                  QString *error);

// 克隆为独立域：新名称/UUID/MAC/磁盘路径/nvram；不启动新域。
bool cloneDomain(const QString &sourceName, const QString &newName,
                 const QString &targetPoolName, const ProgressCallback &progress,
                 const CancelCheck &cancelled, QString *error);

// ---- 链接克隆（M3a-⑫，二期项经用户决策纳入）----
// 为每个本地磁盘创建 qcow2 叠加卷（backingStore 指向源卷），不复制数据；
// 新域使用新名称/UUID/MAC/nvram/磁盘路径。源域须关机，源磁盘须保留。
bool cloneDomainLinked(const QString &sourceName, const QString &newName,
                       const QString &targetPoolName, const ProgressCallback &progress,
                       const CancelCheck &cancelled, QString *error);

// ---- 计算 / 网络 / 引导（M3a-D5 / T-14、T-15）----
bool applyComputeConfig(const QString &domainName, int vcpu, int memoryMiB, bool rebootNow,
                        QString *error, bool *restartPending = nullptr);
// 异步重启阶段：运行中 VM 修改计算配置并请求重启时，由 worker 周期调用；
// 域已关机则重新开机（*stillRunning=false），仍运行则返回 true 等待下一次轮询。
bool checkComputeRestart(const QString &domainName, bool *stillRunning, QString *error);
bool setAutostart(const QString &domainName, bool enabled, QString *error);
bool setBootOrder(const QString &domainName, const QStringList &devices, QString *error);
bool addNic(const QString &domainName, const QString &model, const QString &mac,
            const QString &network, QString *error, QString *note = nullptr);
bool removeNic(const QString &domainName, const QString &mac, QString *error);

// ---- ISO 库（M3a-D6 / T-29、T-37）----
// 导入到指定池（重名自动追加后缀）；只删池内卷，不碰原始文件。
bool importIsoToPool(const QString &poolName, const QString &sourcePath,
                     const ProgressCallback &progress, const CancelCheck &cancelled,
                     QString *importedPath, QString *error);
bool deleteIsoVolume(const QString &poolName, const QString &volumeName, QString *error);

// ---- 备份导出（M3a-⑩）----
// 关机态把全部本地磁盘卷下载到 destDir，附 domain.xml 与 README.txt；
// 取消/失败删除本次已写文件。目标目录须已存在。
bool exportDomainDisks(const QString &domainName, const QString &destDir,
                       const ProgressCallback &progress, const CancelCheck &cancelled,
                       QString *error);

// ---- 导入恢复（M3a-⑪）----
// 从 M3a-⑩ 备份目录恢复为新建虚拟机：磁盘复制到目标池，重写名称/UUID/MAC/
// nvram/磁盘路径后 define（不启动）。取消/失败删除本次创建的池卷。
bool importDomainBackup(const QString &backupDir, const QString &newName,
                        const QString &targetPoolName, const ProgressCallback &progress,
                        const CancelCheck &cancelled, QString *error);

// ---- 显示 / 磁盘增删（M3a-D8）----
bool setVideoModel(const QString &domainName, const QString &model, QString *error);
bool addDisk(const QString &domainName, const QString &poolName, int sizeGiB, QString *error);
bool removeDisk(const QString &domainName, const QString &target, bool deleteVolume,
                QString *error);
bool ejectMedia(const QString &domainName, QString *error);
// 关机态显式探测：创建临时快照后立即删除；失败返回原始错误供 L3 归类。
bool probeSnapshot(const QString &domainName, QString *error);

// ---- 场景化网络（M3b / T-38）----
// 主机当前占用的 IPv4 网段（排除回环与 libvirt 自建 virbr*），供网络编辑器提示冲突。
QStringList hostNetworkCidrs();
// M1-⑦b：default 网络缺失时按标准 NAT 定义，存在则仅启动并设自启。
// note（可选）：成功时的附加说明（如网段冲突与备用网段），失败时不写。
bool ensureDefaultNetwork(QString *error, QString *note = nullptr);
// M1-⑦b：确保 default 目录池存在、活动并自启（缺失时定义到 /var/lib/libvirt/images）。
bool ensureDefaultPool(QString *error);
// 确保 default NAT 网络活动；域无 default 网卡时自动添加一块 virtio 网卡。
// note（可选）：运行中热插无空闲 PCI 插槽时，网卡仅写入配置，note 说明需重启生效。
bool connectNat(const QString &domainName, QString *error, QString *note = nullptr);

// 仅主机网络（VMware VMnet1 等价）：forward mode='none'，虚拟机仅与宿主互通、不能上外网。
// 网络名固定 hostonly0；不存在时按不冲突网段定义，存在时只确保活动与自启（幂等）。
bool ensureHostOnlyNetwork(QString *error, QString *note = nullptr);
// 确保 hostonly0 就绪；域无 hostonly0 网卡时自动添加一块 virtio 网卡。
bool connectHostOnly(const QString &domainName, QString *error, QString *note = nullptr);

// ---- 网络编辑器（2.0.21）----
// 修改已有网络（default / hostonly0 / 私有网络）的 IPv4 网段：校验与主机/其它网络冲突，
// 运行中的虚拟机会先热摘网卡、重建网络后再热挂回；失败尽量回滚。
bool updateNetworkSubnet(const QString &name, const QString &cidr, QString *error,
                         QString *note = nullptr);
// 新建私有网络（forward mode='none'）：仅接入同一网络的虚拟机之间互通，不能访问外网。
bool createPrivateNetwork(const QString &name, const QString &cidr, QString *error,
                          QString *note = nullptr);
// 删除私有网络；内置网络（default / hostonly0）与正被虚拟机使用的网络拒绝删除。
bool deleteNetwork(const QString &name, QString *error, QString *note = nullptr);

// 修改指定 MAC 网卡的连接方式（<source network>），而非新增网卡。
// 这是「每块网卡就地切换连接方式」的底层能力：关机态写 CONFIG；运行态优先热替换
// （同 MAC detach + attach），失败则降级为只写 CONFIG 并在 note 中提示下次开机生效。
// 避免 connectNat/connectHostOnly「追加网卡」造成双网卡默认路由冲突（NAT 上不了网）。
bool setNicNetwork(const QString &domainName, const QString &mac, const QString &network,
                   QString *error, QString *note = nullptr);

// ---- 创建向导编排（C6~C12）----
struct CreatePlan {
    xmlbuilder::DomainSpec spec;
    QString poolName = QStringLiteral("default");
    QString newPoolPath;        // 非空：先创建同名目录池
    QString volumeName;         // 空 = <域名>.qcow2
    qint64 diskSizeGiB = 30;
    bool importIso = false;     // true：把 ISO 上传到池后再定义
    bool start = true;
};

struct CreateResult {
    bool ok = false;
    QString error;
    QString domainName;
    QString volumePath;
    QString importedIsoPath;
};

// 一次短连接 RW 完成：建池（可选）→ 建系统盘 → 导入 ISO（可选）→ define → start。
CreateResult createDomain(const CreatePlan &plan,
                          const ProgressCallback &progress = ProgressCallback());

} // namespace libvirtwrite

#endif // LIBVIRTWRITER_H
