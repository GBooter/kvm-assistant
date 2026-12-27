#ifndef KVM_ASSISTANT_VIEW_STORAGECONTROLLER_H
#define KVM_ASSISTANT_VIEW_STORAGECONTROLLER_H

// 2.0.0 P4：存储池工具标签控制器（QML 侧 context property "StorageCtl"）。
// 承接旧 StoragePage 语义：池列表/选中/卷表/容量摘要/新建目录池/删除池（含引用阻止）/
// 设为默认池/收藏（QSettings storage/favoritePools）。
// 复用 base 逻辑：poolpolicy（名称/路径校验、删除阻止、容量摘要）、settingslogic（默认池回退）。
// 依据：实施计划 P4、【方案】§6（storagepage.cpp 行）、【分配】§3.10。

#include "base/libvirttypes.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class AppConfig;
class LibvirtService;

class StorageController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList pools READ pools NOTIFY poolsChanged)
    Q_PROPERTY(int poolCount READ poolCount NOTIFY poolsChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY poolsChanged)
    Q_PROPERTY(QString selectedName READ selectedName WRITE setSelectedName NOTIFY selectedChanged)
    Q_PROPERTY(QVariantMap selected READ selected NOTIFY selectedChanged)
    Q_PROPERTY(QVariantList volumes READ volumes NOTIFY selectedChanged)
    Q_PROPERTY(QString defaultPool READ defaultPool NOTIFY defaultPoolChanged)
    Q_PROPERTY(QStringList favorites READ favorites NOTIFY favoritesChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)

public:
    explicit StorageController(LibvirtService *libvirt, AppConfig *config = nullptr,
                               QObject *parent = nullptr);

    QVariantList pools() const;
    int poolCount() const;
    bool loaded() const { return m_loaded; }
    QString selectedName() const { return m_selectedName; }
    void setSelectedName(const QString &name);
    QVariantMap selected() const;
    QVariantList volumes() const;
    QString defaultPool() const { return m_defaultPool; }
    QStringList favorites() const { return m_favorites; }
    QString statusMessage() const { return m_statusMessage; }

    // 测试/演示注入（等价于 LibvirtService::poolsReady）。
    void applyPools(const QVector<libvirtdata::PoolDetail> &pools);

    // ---- QML 可调用命令 ----
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void select(const QString &name);
    Q_INVOKABLE void toggleFavorite(const QString &name);
    Q_INVOKABLE QString createPool(const QString &name, const QString &path);
    Q_INVOKABLE QString deleteBlocker(const QString &name) const;
    Q_INVOKABLE QString deleteConfirmText(const QString &name) const;
    Q_INVOKABLE QString deletePool(const QString &name);
    Q_INVOKABLE QString setDefaultPool(const QString &name);
    Q_INVOKABLE QString ensurePoolReady(const QString &name);

    // ---- 目录选择支持（新建目录池弹窗）----
    Q_INVOKABLE QString poolNameError(const QString &name) const;
    Q_INVOKABLE QString poolPathError(const QString &path) const;
    Q_INVOKABLE QVariantMap directoryInfo(const QString &path) const;
    Q_INVOKABLE QString homeDirectory() const;

signals:
    void poolsChanged();
    void selectedChanged();
    void defaultPoolChanged();
    void favoritesChanged();
    void statusMessageChanged();
    void actionDispatched(const QString &action, const QVariantList &args);
    void actionRejected(const QString &message);

private slots:
    void onPoolsReady(QVector<libvirtdata::PoolDetail> pools);
    void onOperationFinished(bool ok, const QString &message);
    void onReadFailed(const QString &target, const QString &message);

private:
    const libvirtdata::PoolDetail *findPool(const QString &name) const;
    void setStatus(const QString &message);
    void refreshDefaultPool();
    QString reject(const QString &message);

    LibvirtService *m_libvirt = nullptr;
    AppConfig *m_config = nullptr;
    QVector<libvirtdata::PoolDetail> m_pools;
    QString m_selectedName;
    QString m_defaultPool;
    QString m_defaultOverride;
    QString m_statusMessage;
    QStringList m_favorites;
    QString m_pendingOp;
    bool m_loaded = false;
};

#endif // KVM_ASSISTANT_VIEW_STORAGECONTROLLER_H
