#include "shellstate.h"

ShellState::ShellState(QObject *parent)
    : QObject(parent)
    , m_powerActions(new PowerModel(this))
{
    // 主页常驻不可关（【方案】§7.3-4）；标签文案由 QML 按 kind/toolId 本地化。
    m_tabs.append(QVariantMap{
        {QStringLiteral("tabId"), QStringLiteral("home")},
        {QStringLiteral("kind"), QStringLiteral("home")},
        {QStringLiteral("closable"), false},
        {QStringLiteral("label"), QString()},
    });
}

QString ShellState::selectedDomain() const { return m_selectedDomain; }
QString ShellState::activeVmPowerState() const { return m_activeVmPowerState; }
QString ShellState::powerDefaultAction() const { return m_powerActions->defaultActionId(); }
PowerModel *ShellState::powerActions() const { return m_powerActions; }
bool ShellState::envReady() const { return m_envReady; }
int ShellState::envMissingCount() const { return m_envMissingCount; }
bool ShellState::libraryVisible() const { return m_libraryVisible; }
int ShellState::libraryWidth() const { return m_libraryWidth; }

void ShellState::setLibraryWidth(int width)
{
    // 用户可拖拽调整库宽度；限制最小/最大值，保证右侧工作区仍有足够展示空间。
    const int clamped = qBound(200, width, 480);
    if (m_libraryWidth == clamped)
        return;
    m_libraryWidth = clamped;
    emit libraryWidthChanged();
}
bool ShellState::isoImportPending() const { return m_isoImportPending; }
QVariantList ShellState::tabs() const { return m_tabs; }
QString ShellState::currentTab() const { return m_currentTab; }
QVariantMap ShellState::currentDeviceStatus() const { return m_currentDeviceStatus; }
QVariantList ShellState::vmGroups() const { return m_vmGroups; }
QString ShellState::connectionError() const { return m_connectionError; }
QString ShellState::libraryFilter() const { return m_libraryFilter; }
bool ShellState::darkTheme() const { return m_darkTheme; }


void ShellState::setDarkTheme(bool value)
{
    if (m_darkTheme == value)
        return;
    m_darkTheme = value;
    emit darkThemeChanged();
}

void ShellState::setSelectedDomain(const QString &value)
{
    if (m_selectedDomain == value)
        return;
    m_selectedDomain = value;
    emit selectedDomainChanged();
}

void ShellState::setActiveVmPowerState(const QString &value)
{
    if (m_activeVmPowerState == value)
        return;
    m_activeVmPowerState = value;
    emit activeVmPowerStateChanged();
}

void ShellState::setEnvReady(bool value)
{
    if (m_envReady == value)
        return;
    m_envReady = value;
    emit envReadyChanged();
}

void ShellState::setEnvMissingCount(int value)
{
    if (m_envMissingCount == value)
        return;
    m_envMissingCount = value;
    emit envReadyChanged();
}

void ShellState::setLibraryVisible(bool value)
{
    if (m_libraryVisible == value)
        return;
    m_libraryVisible = value;
    emit libraryVisibleChanged();
}

void ShellState::setIsoImportPending(bool value)
{
    if (m_isoImportPending == value)
        return;
    m_isoImportPending = value;
    emit isoImportPendingChanged();
}

void ShellState::requestIsoImport()
{
    setIsoImportPending(true);
    emit isoImportRequested();
}

QString ShellState::preferencesSection() const { return m_preferencesSection; }

void ShellState::setPreferencesSection(const QString &value)
{
    if (m_preferencesSection == value)
        return;
    m_preferencesSection = value;
    emit preferencesSectionChanged();
}

void ShellState::requestPreferences(const QString &section)
{
    setPreferencesSection(section);
    emit preferencesRequested();
}

void ShellState::requestNetworkEditor()
{
    emit networkEditorRequested();
}

void ShellState::setTabs(const QVariantList &value)
{
    m_tabs = value;
    emit tabsChanged();
}

void ShellState::setCurrentTab(const QString &value)
{
    if (m_currentTab == value)
        return;
    m_currentTab = value;
    emit currentTabChanged();
}

void ShellState::setCurrentDeviceStatus(const QVariantMap &value)
{
    m_currentDeviceStatus = value;
    emit currentDeviceStatusChanged();
}

void ShellState::setVmGroups(const QVariantList &value)
{
    m_vmGroups = value;
    emit vmGroupsChanged();
}

void ShellState::setConnectionError(const QString &value)
{
    if (m_connectionError == value)
        return;
    m_connectionError = value;
    emit connectionErrorChanged();
}

void ShellState::setLibraryFilterProperty(const QString &value)
{
    if (m_libraryFilter == value)
        return;
    m_libraryFilter = value;
    emit libraryFilterChanged();
}

void ShellState::refreshPower(vmstate::PowerState state, bool hasSavedState)
{
    const QString before = m_powerActions->defaultActionId();
    m_powerActions->updateState(state, hasSavedState);
    if (before != m_powerActions->defaultActionId())
        emit powerActionsChanged();
}

void ShellState::toggleLibrary() { setLibraryVisible(!m_libraryVisible); }

void ShellState::selectDomain(const QString &domain)
{
    setSelectedDomain(domain);
    emit domainSelected(domain);
}

void ShellState::setLibraryFilter(const QString &filter)
{
    setLibraryFilterProperty(filter);
}

void ShellState::openToolTab(const QString &toolId)
{
    // 工具标签各至多一个（单例）：已存在则仅切换，不重复插入。
    const QString tabId = QStringLiteral("tool:") + toolId;
    bool exists = false;
    for (const QVariant &v : m_tabs) {
        if (v.toMap().value(QStringLiteral("tabId")).toString() == tabId) {
            exists = true;
            break;
        }
    }
    if (!exists) {
        QVariantList next = m_tabs;
        next.append(QVariantMap{
            {QStringLiteral("tabId"), tabId},
            {QStringLiteral("kind"), QStringLiteral("tool")},
            {QStringLiteral("toolId"), toolId},
            {QStringLiteral("closable"), true},
            {QStringLiteral("label"), QString()},
        });
        setTabs(next);
    }
    setCurrentTab(tabId);
    emit toolTabRequested(toolId);
}

void ShellState::openVmTab(const QString &domain)
{
    if (domain.isEmpty())
        return;
    // 同 VM 至多一个标签（幂等，【方案】§4.7）。
    const QString tabId = QStringLiteral("vm:") + domain;
    bool exists = false;
    for (const QVariant &v : m_tabs) {
        if (v.toMap().value(QStringLiteral("tabId")).toString() == tabId) {
            exists = true;
            break;
        }
    }
    if (!exists) {
        QVariantList next = m_tabs;
        next.append(QVariantMap{
            {QStringLiteral("tabId"), tabId},
            {QStringLiteral("kind"), QStringLiteral("vm")},
            {QStringLiteral("domain"), domain},
            {QStringLiteral("closable"), true},
            {QStringLiteral("stateKey"), QStringLiteral("unknown")},
            {QStringLiteral("label"), domain},
        });
        setTabs(next);
    }
    setCurrentTab(tabId);
    selectDomain(domain);
}

void ShellState::requestConfigTools()
{
    emit configToolsRequested();
}

void ShellState::activateTab(const QString &tabId)
{
    if (m_currentTab != tabId)
        setCurrentTab(tabId);
    // 激活 VM 标签同时选中该 VM（电源门控/右键目标一致）。
    for (const QVariant &v : m_tabs) {
        const QVariantMap tab = v.toMap();
        if (tab.value(QStringLiteral("tabId")).toString() == tabId
            && tab.value(QStringLiteral("kind")).toString() == QLatin1String("vm")) {
            const QString domain = tab.value(QStringLiteral("domain")).toString();
            if (!domain.isEmpty() && m_selectedDomain != domain)
                selectDomain(domain);
            break;
        }
    }
}

void ShellState::closeTab(const QString &tabId)
{
    if (tabId == QLatin1String("home"))
        return; // 主页常驻不可关
    emit tabCloseRequested(tabId);
    QVariantList next;
    for (const QVariant &v : m_tabs) {
        if (v.toMap().value(QStringLiteral("tabId")).toString() != tabId)
            next.append(v);
    }
    setTabs(next);
    // 关闭标签只移除显示，不改 VM 电源（由控制器/模型决定）；当前标签被关则回主页。
    if (m_currentTab == tabId)
        setCurrentTab(QStringLiteral("home"));
}

void ShellState::invokePowerAction(const QString &actionId, const QString &domain)
{
    emit powerActionInvoked(actionId, domain);
}

void ShellState::requestLibraryContextMenu(const QVariant &)
{
    // QML 侧用上下文菜单直接呈现 Shell.powerActions 与命令；此处保留契约入口。
}

bool ShellState::powerActionEnabled(const QString &actionId) const
{
    for (int i = 0; i < m_powerActions->rowCount(); ++i) {
        const QModelIndex idx = m_powerActions->index(i, 0);
        if (m_powerActions->data(idx, PowerModel::ItemIdRole).toString() == actionId)
            return m_powerActions->data(idx, PowerModel::EnabledRole).toBool();
    }
    return false;
}

void ShellState::requestVmAction(const QString &action, const QString &domain)
{
    emit vmActionRequested(action, domain);
}

void ShellState::requestWizardForFolder(const QString &folder)
{
    emit wizardForFolderRequested(folder);
}
