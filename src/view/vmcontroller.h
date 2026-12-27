#ifndef KVM_ASSISTANT_VIEW_VMCONTROLLER_H
#define KVM_ASSISTANT_VIEW_VMCONTROLLER_H

// 2.0.0 P2：虚拟机数据/操作控制器（QML 侧 context property "Vm"）。
// 持有 VmListModel，订阅 LibvirtService 的增量信号，把快照/状态变化同步到 ShellState
// （库树 vmGroups、选中 VM 的电源门控、标签状态点、连接错误横幅）。
// 依据：实施计划 P2「关键 API/信号」、【方案】§4.7/§7.3。

#include "base/libvirttypes.h"
#include "base/vmorganization.h"

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class AppConfig;
class LibvirtService;
class ShellState;
class VmListModel;

class VmController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *model READ model CONSTANT)
    Q_PROPERTY(int vmCount READ vmCount NOTIFY vmCountChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectionChanged)
    Q_PROPERTY(QString connectionError READ connectionError NOTIFY connectionChanged)
    Q_PROPERTY(QString activeFolder READ activeFolder WRITE setActiveFolder NOTIFY activeFolderChanged)
    // 导入恢复（备份目录 → 新虚拟机）：进度与状态供 ImportDialog 绑定。
    Q_PROPERTY(bool importing READ importing NOTIFY importChanged)
    Q_PROPERTY(int importPercent READ importPercent NOTIFY importChanged)
    Q_PROPERTY(QString importMessage READ importMessage NOTIFY importChanged)
    Q_PROPERTY(QString importError READ importError NOTIFY importChanged)
    // 域详情缓存版本号：详情到达时递增，驱动 VM 标签摘要等 QML 绑定刷新。
    Q_PROPERTY(int detailRevision READ detailRevision NOTIFY detailChanged)
    // 虚拟机日志读取（helper read-vm-log）：状态供日志对话框绑定。
    Q_PROPERTY(bool logLoading READ logLoading NOTIFY logChanged)
    Q_PROPERTY(QString logText READ logText NOTIFY logChanged)
    Q_PROPERTY(QString logError READ logError NOTIFY logChanged)

public:
    explicit VmController(ShellState *shell, LibvirtService *libvirt,
                          QObject *parent = nullptr);

    QObject *model() const;
    int vmCount() const;
    bool connected() const;
    QString connectionError() const;
    QString activeFolder() const;
    void setActiveFolder(const QString &folder);
    bool importing() const { return m_importing; }
    int importPercent() const { return m_importPercent; }
    QString importMessage() const { return m_importMessage; }
    QString importError() const { return m_importError; }
    int detailRevision() const { return m_detailRevision; }
    bool logLoading() const { return m_logLoading; }
    QString logText() const { return m_logText; }
    QString logError() const { return m_logError; }

    // 可选注入配置（autoOpenViewer 决定创建成功后是否自动打开 VM 标签；未注入时保持默认打开）。
    void setConfig(AppConfig *config) { m_config = config; }

    // 与 LibvirtService::snapshotReady 等价的同步注入入口（供单测/演示直接喂数据）。
    void applySnapshot(const libvirtdata::Snapshot &snapshot);

    // ---- QML 可调用命令 ----
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void openVm(const QString &domain);
    Q_INVOKABLE QVariantMap info(const QString &domain) const;
    Q_INVOKABLE void moveVmToFolder(const QString &domain, const QString &folder);
    Q_INVOKABLE void toggleFavorite(const QString &domain);
    Q_INVOKABLE void setFolderFilter(const QString &folder);
    // 库文件夹（支持单层/嵌套）：新建/删除文件夹（名称校验/持久化）；返回空串表示成功。
    Q_INVOKABLE QString createFolder(const QString &name);
    // 在 parent 文件夹下新建子文件夹；parent 为空等价于顶层。
    Q_INVOKABLE QString createFolderIn(const QString &name, const QString &parent);
    // 删除文件夹（含子文件夹）不会删除虚拟机：其中的虚拟机移出所有文件夹（库树不再有“未分类”分组）。
    Q_INVOKABLE QString removeFolder(const QString &folder);
    // 文件夹显示名（传入文件夹 id；用于对话框/确认文案）。
    Q_INVOKABLE QString folderDisplayName(const QString &folderId) const;
    // 库树节点展开/收起：按 expandKey 独立维护，互不影响。
    Q_INVOKABLE void toggleFolderExpanded(const QString &key);
    Q_INVOKABLE bool isFolderExpanded(const QString &key) const;
    // 运行中/已暂停的虚拟机名列表（主窗口关闭与退出前确认）。
    Q_INVOKABLE QStringList runningVmNames() const;

    // 导入恢复：检查备份目录（纯逻辑 importlogic）与下发导入（LibvirtService::importDomainBackup）。
    Q_INVOKABLE QVariantMap inspectBackup(const QString &dir) const;
    Q_INVOKABLE QString importBackup(const QString &dir, const QString &name, const QString &pool);
    Q_INVOKABLE void cancelImport();

    // 库右键动作：重命名 / 备注 / 克隆 / 备份导出 / 删除 / 查看日志（返回空串表示已下发）。
    Q_INVOKABLE QString renameVm(const QString &domain, const QString &newName);
    Q_INVOKABLE QString setVmNote(const QString &domain, const QString &note);
    Q_INVOKABLE QString cloneVm(const QString &domain, const QString &newName,
                                const QString &pool, bool linked);
    Q_INVOKABLE QString exportVm(const QString &domain, const QString &destDir);
    Q_INVOKABLE QString removeVm(const QString &domain, bool removeDisks);
    Q_INVOKABLE void readVmLog(const QString &domain);

    // 电源操作（与 AppController 的 Shell.invokePowerAction 等价，供页面直接调用/测试）。
    Q_INVOKABLE void start(const QString &domain);
    Q_INVOKABLE void shutdown(const QString &domain);
    Q_INVOKABLE void forceOff(const QString &domain);
    Q_INVOKABLE void forceReboot(const QString &domain);
    Q_INVOKABLE void pause(const QString &domain);
    Q_INVOKABLE void resume(const QString &domain);
    Q_INVOKABLE void reboot(const QString &domain);
    Q_INVOKABLE void saveState(const QString &domain);
    Q_INVOKABLE void restoreState(const QString &domain);
    Q_INVOKABLE void discardSavedState(const QString &domain);
    Q_INVOKABLE void sendKey(const QString &domain, const QString &combo);

signals:
    void vmCountChanged();
    void connectionChanged();
    void activeFolderChanged();
    void importChanged();
    void importFinished(bool ok, const QString &message);
    void detailChanged();
    void vmOperationFinished(bool ok, const QString &message);
    void logChanged();

private slots:
    void syncSelected();
    void onSnapshotReady(const libvirtdata::Snapshot &snapshot);
    void onDomainStateChanged(const QString &name, int state);
    void onConnectionChanged(bool connected, const QString &message);
    void onOperationFinished(bool ok, const QString &message);
    void onDomainCreated(bool ok, const QString &message, const QString &domainName);
    void onDomainRenamed(const QString &oldName, const QString &newName);
    void onImportProgress(int percent, const QString &message);
    void onDomainDetailReady(const QString &name, const libvirtdata::DomainDetail &detail);

private:
    void rebuildShellTree();
    void syncTabs();
    // 将元数据（osName/network/location/lastModified）写入列表模型（osName 来自创建向导持久化，
    // 其余来自域详情缓存）；供主页表格与 VM 标签摘要展示。
    void applyDomainMeta(const QString &domain);

    ShellState *m_shell = nullptr;
    LibvirtService *m_libvirt = nullptr;
    AppConfig *m_config = nullptr;
    VmListModel *m_model = nullptr;
    vmorg::Store m_store;
    bool m_connected = false;
    QString m_connectionError;
    QString m_activeFolder;
    bool m_importing = false;
    int m_importPercent = 0;
    QString m_importMessage;
    QString m_importError;
    // 域详情缓存（磁盘/显示/固件/快照数/网卡），供 VM 标签摘要使用；按需 requestDomainDetail 刷新。
    QHash<QString, libvirtdata::DomainDetail> m_detailCache;
    int m_detailRevision = 0;
    // lastModified 展示值的短 TTL 缓存，避免周期快照反复 stat 磁盘文件。
    struct LastModifiedCache {
        qint64 checkedAtMs = 0;
        QString text;
    };
    QHash<QString, LastModifiedCache> m_lastModifiedCache;
    // 库树展开状态：键为 "__machine__" / "__all__" / 用户文件夹名（历史 "__uncategorized__" 键仅兼容旧数据）。
    QHash<QString, bool> m_folderExpanded;
    // 右键动作/克隆等写操作的挂起上下文（operationFinished 时回传对话框并清理选中/标签）。
    QString m_pendingVmOp;
    QString m_pendingVmDomain;
    // 日志读取（独立 HelperClient，避免与 EnvController 的 helper 事务互相干扰）。
    class HelperClient *m_helper = nullptr;
    bool m_logLoading = false;
    QString m_logText;
    QString m_logError;
    QString m_logDomain;
};

#endif // KVM_ASSISTANT_VIEW_VMCONTROLLER_H
