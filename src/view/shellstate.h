#ifndef KVM_ASSISTANT_VIEW_SHELLSTATE_H
#define KVM_ASSISTANT_VIEW_SHELLSTATE_H

// 2.0.0 P1：外壳状态模型（ShellState），作为 QML 侧 context property "Shell"。
// 所有 QML 引用的属性/信号/命令方法在此声明；AppController 负责填充与响应。
// 依据：交付说明 §4 契约；【方案】§2.3。

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include "powermodel.h"
#include "base/vmstate.h"

class ShellState : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString selectedDomain READ selectedDomain WRITE setSelectedDomain NOTIFY selectedDomainChanged)
    Q_PROPERTY(QString activeVmPowerState READ activeVmPowerState WRITE setActiveVmPowerState NOTIFY activeVmPowerStateChanged)
    Q_PROPERTY(QString powerDefaultAction READ powerDefaultAction NOTIFY powerActionsChanged)
    Q_PROPERTY(PowerModel *powerActions READ powerActions CONSTANT)
    Q_PROPERTY(bool envReady READ envReady WRITE setEnvReady NOTIFY envReadyChanged)
    Q_PROPERTY(int envMissingCount READ envMissingCount WRITE setEnvMissingCount NOTIFY envReadyChanged)
    Q_PROPERTY(bool libraryVisible READ libraryVisible WRITE setLibraryVisible NOTIFY libraryVisibleChanged)
    Q_PROPERTY(int libraryWidth READ libraryWidth WRITE setLibraryWidth NOTIFY libraryWidthChanged)
    Q_PROPERTY(bool isoImportPending READ isoImportPending WRITE setIsoImportPending NOTIFY isoImportPendingChanged)
    // 首选项打开时定位的分类（空=常规）；ISO 库「打开首选项」经 requestPreferences("iso") 设置。
    Q_PROPERTY(QString preferencesSection READ preferencesSection WRITE setPreferencesSection NOTIFY preferencesSectionChanged)
    Q_PROPERTY(QVariantList tabs READ tabs WRITE setTabs NOTIFY tabsChanged)
    Q_PROPERTY(QString currentTab READ currentTab WRITE setCurrentTab NOTIFY currentTabChanged)
    Q_PROPERTY(QVariantMap currentDeviceStatus READ currentDeviceStatus WRITE setCurrentDeviceStatus NOTIFY currentDeviceStatusChanged)
    Q_PROPERTY(QVariantList vmGroups READ vmGroups WRITE setVmGroups NOTIFY vmGroupsChanged)
    Q_PROPERTY(QString connectionError READ connectionError WRITE setConnectionError NOTIFY connectionErrorChanged)
    Q_PROPERTY(QString libraryFilter READ libraryFilter WRITE setLibraryFilterProperty NOTIFY libraryFilterChanged)
    // 2.0.0 P7：明暗主题（由 DGuiApplicationHelper 驱动，Tokens.qml 单一色值源消费）。
    Q_PROPERTY(bool darkTheme READ darkTheme WRITE setDarkTheme NOTIFY darkThemeChanged)

public:
    explicit ShellState(QObject *parent = nullptr);

    QString selectedDomain() const;
    QString activeVmPowerState() const;
    QString powerDefaultAction() const;
    PowerModel *powerActions() const;
    bool envReady() const;
    int envMissingCount() const;
    bool libraryVisible() const;
    int libraryWidth() const;
    bool isoImportPending() const;
    QString preferencesSection() const;
    void setPreferencesSection(const QString &value);
    QVariantList tabs() const;
    QString currentTab() const;
    QVariantMap currentDeviceStatus() const;
    QVariantList vmGroups() const;
    QString connectionError() const;
    QString libraryFilter() const;
    bool darkTheme() const;

    void setSelectedDomain(const QString &value);
    void setDarkTheme(bool value);
    void setActiveVmPowerState(const QString &value);
    void setEnvReady(bool value);
    void setEnvMissingCount(int value);
    void setLibraryVisible(bool value);
    void setLibraryWidth(int width);
    void setIsoImportPending(bool value);
    void setTabs(const QVariantList &value);
    void setCurrentTab(const QString &value);
    void setCurrentDeviceStatus(const QVariantMap &value);
    void setVmGroups(const QVariantList &value);
    void setConnectionError(const QString &value);
    void setLibraryFilterProperty(const QString &value);

    // 供 AppController 调用：刷新电源模型门控。
    void refreshPower(vmstate::PowerState state, bool hasSavedState);

public slots:
    // QML 命令方法（Q_INVOKABLE 语义；用 slots 便于测试连接）。
    Q_INVOKABLE void toggleLibrary();
    Q_INVOKABLE void selectDomain(const QString &domain);
    Q_INVOKABLE void setLibraryFilter(const QString &filter);
    Q_INVOKABLE void openToolTab(const QString &toolId);
    // 文件 › 导入 ISO…：切到 ISO 库标签并请求其打开导入对话框（IsoLibraryView 消费 pending）。
    Q_INVOKABLE void requestIsoImport();
    // 打开首选项并定位到指定分类（"iso" = ISO 库与下载）；空分类按常规打开。
    Q_INVOKABLE void requestPreferences(const QString &section = QString());
    // 打开网络编辑器（NAT / 仅主机网段与私有网络管理）。
    Q_INVOKABLE void requestNetworkEditor();
    // 打开 VM 标签：同 VM 最多一个标签（幂等），并同步选中该 VM（【方案】§4.7 标签规则）。
    Q_INVOKABLE void openVmTab(const QString &domain);
    // 直接打开当前虚拟机的设置窗口并定位到「选项 › 客户机工具」，供控制台安装引导使用。
    Q_INVOKABLE void requestConfigTools();
    Q_INVOKABLE void activateTab(const QString &tabId);
    Q_INVOKABLE void closeTab(const QString &tabId);   // 主页不可关；关闭不改 VM 电源
    Q_INVOKABLE void invokePowerAction(const QString &actionId, const QString &domain);
    Q_INVOKABLE void requestLibraryContextMenu(const QVariant &node);
    // 菜单项门控：查询 PowerModel 中指定动作当前是否可用（与工具栏/库右键同源）。
    Q_INVOKABLE bool powerActionEnabled(const QString &actionId) const;
    // 库右键扩展动作请求（clone/export/rename/note/log/delete），由 AppShell 打开对应对话框。
    Q_INVOKABLE void requestVmAction(const QString &action, const QString &domain);
    // 在指定文件夹下新建虚拟机：打开向导并预选所属文件夹。
    Q_INVOKABLE void requestWizardForFolder(const QString &folder);

signals:
    void selectedDomainChanged();
    void activeVmPowerStateChanged();
    void powerActionsChanged();
    void envReadyChanged();
    void libraryVisibleChanged();
    void libraryWidthChanged();
    void isoImportPendingChanged();
    void preferencesSectionChanged();
    void isoImportRequested();
    void tabsChanged();
    void currentTabChanged();
    void currentDeviceStatusChanged();
    void vmGroupsChanged();
    void connectionErrorChanged();
    void libraryFilterChanged();
    void darkThemeChanged();

    // 命令方法转发信号（AppController 连接执行 base 逻辑）。
    void powerActionInvoked(const QString &actionId, const QString &domain);
    void domainSelected(const QString &domain);
    void tabCloseRequested(const QString &tabId);
    void toolTabRequested(const QString &toolId);

    // QML 以函数形式调用（Shell.xxxRequested()）：信号即命令请求，AppController 连接处理。
    void preferencesRequested();
    void networkEditorRequested();
    void configRequested();
    void configToolsRequested();
    void snapshotRequested();
    void snapshotCreateRequested();
    void wizardRequested();
    void wizardForFolderRequested(const QString &folder);
    void importRequested();
    void mediaPickerRequested();
    void aboutRequested();
    void viewRequested(const QString &what);
    void envInstallRequested();
    void vmActionRequested(const QString &action, const QString &domain);

private:
    QString m_selectedDomain;
    QString m_activeVmPowerState = QStringLiteral("shutoff");
    PowerModel *m_powerActions = nullptr;
    bool m_envReady = true;
    int m_envMissingCount = 0;
    bool m_libraryVisible = true;
    int m_libraryWidth = 252;
    bool m_isoImportPending = false;
    QString m_preferencesSection;
    QVariantList m_tabs;
    QString m_currentTab = QStringLiteral("home");
    QVariantMap m_currentDeviceStatus;
    QVariantList m_vmGroups;
    QString m_connectionError;
    QString m_libraryFilter;
    bool m_darkTheme = false;
};

#endif // KVM_ASSISTANT_VIEW_SHELLSTATE_H
