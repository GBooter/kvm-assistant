#include "settingsdialog.h"

#include "base/appconfig.h"
#include "base/uitokens.h"
#include "base/settingslogic.h"

#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(AppConfig *config, QWidget *parent)
    : DDialog(parent)
    , m_config(config)
{
    setTitle(tr("设置"));
    setIcon(QIcon::fromTheme(QStringLiteral("setting")));
    setMinimumWidth(560);

    auto *content = new QWidget(this);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    // ISO 浏览目录：只读回显 + 选择按钮。
    auto *isoRow = new QWidget(content);
    auto *isoLayout = new QHBoxLayout(isoRow);
    isoLayout->setContentsMargins(0, 0, 0, 0);
    m_isoDir = new QLineEdit(isoRow);
    m_isoDir->setReadOnly(true);
    m_isoDir->setPlaceholderText(tr("未设置（使用主目录）"));
    auto *isoButton = new QPushButton(tr("选择…"), isoRow);
    isoLayout->addWidget(m_isoDir, 1);
    isoLayout->addWidget(isoButton);
    form->addRow(tr("ISO 浏览目录"), isoRow);

    m_scanDirs = new QPlainTextEdit(content);
    m_scanDirs->setPlaceholderText(tr("每行一个目录，例如 /home/user/ISO"));
    m_scanDirs->setFixedHeight(96);
    form->addRow(tr("ISO 扫描目录"), m_scanDirs);

    auto *switches = new QWidget(content);
    auto *switchLayout = new QVBoxLayout(switches);
    switchLayout->setContentsMargins(0, 0, 0, 0);
    switchLayout->setSpacing(6);
    m_autoOpenViewer = new QCheckBox(tr("创建或开机后自动打开显示"), switches);
    m_tabbedViewer = new QCheckBox(tr("单窗口标签页模式（集中管理已打开的显示）"), switches);
    m_tabbedViewer->setToolTip(tr(
        "开启后主窗口显示已打开虚拟机的标签，点标签把对应显示窗口置前；"
        "关闭标签即关闭该显示。virt-viewer 仍是独立窗口，无法嵌入主窗口；"
        "退出主程序会同时关闭由标签管理的显示窗口。"));
    m_confirmForceOff = new QCheckBox(tr("强制断电前二次确认"), switches);
    m_autoResume = new QCheckBox(tr("重启或重新登录后自动续装环境"), switches);
    m_downloadAccelerate = new QCheckBox(tr("安装或升级前用 aria2 预取软件包（会多一次授权）"), switches);
    switchLayout->addWidget(m_autoOpenViewer);
    switchLayout->addWidget(m_tabbedViewer);
    switchLayout->addWidget(m_confirmForceOff);
    switchLayout->addWidget(m_autoResume);
    switchLayout->addWidget(m_downloadAccelerate);
    form->addRow(tr("行为"), switches);

    m_poolDefault = new QLineEdit(content);
    m_poolDefault->setPlaceholderText(QStringLiteral("default"));
    form->addRow(tr("默认存储池"), m_poolDefault);

    layout->addLayout(form);

    m_hint = new QLabel(content);
    m_hint->setWordWrap(true);
    m_hint->setStyleSheet(uitokens::errorTextStyle());
    m_hint->hide();
    layout->addWidget(m_hint);

    addContent(content);

    const bool available = m_config && m_config->available();
    if (m_config) {
        m_isoDir->setText(m_config->isoDirectory());
        m_scanDirs->setPlainText(m_config->isoScanDirs().join(QLatin1Char('\n')));
        m_autoOpenViewer->setChecked(m_config->autoOpenViewer());
        m_tabbedViewer->setChecked(m_config->tabbedViewerMode());
        m_confirmForceOff->setChecked(m_config->confirmForceOff());
        m_autoResume->setChecked(m_config->autoResumeSetup());
        m_downloadAccelerate->setChecked(m_config->downloadAccelerate());
        m_poolDefault->setText(m_config->poolDefault());
    }
    if (!available) {
        m_hint->setText(tr("配置后端不可用，此处修改不会保存。"));
        m_hint->show();
    }

    addButton(tr("取消"));
    addButton(tr("保存"), true, ButtonRecommend);

    connect(isoButton, &QPushButton::clicked, this, &SettingsDialog::chooseIsoDirectory);
    connect(this, &DDialog::buttonClicked, this, [this](int index) {
        if (index == 1)
            save();
        else
            reject();
    });
}

void SettingsDialog::chooseIsoDirectory()
{
    const QString start = settingslogic::isoStartDir(m_isoDir->text(), QDir::homePath());
    const QString dir = QFileDialog::getExistingDirectory(this, tr("选择 ISO 浏览目录"), start);
    if (!dir.isEmpty())
        m_isoDir->setText(dir);
}

void SettingsDialog::save()
{
    if (!m_config) {
        reject();
        return;
    }

    const bool dirsOk = m_config->setIsoScanDirs(
        settingslogic::parseScanDirs(m_scanDirs->toPlainText()));
    bool ok = m_config->setIsoDirectory(m_isoDir->text().trimmed());
    ok = dirsOk && ok;
    ok = m_config->setAutoOpenViewer(m_autoOpenViewer->isChecked()) && ok;
    ok = m_config->setTabbedViewerMode(m_tabbedViewer->isChecked()) && ok;
    ok = m_config->setConfirmForceOff(m_confirmForceOff->isChecked()) && ok;
    ok = m_config->setAutoResumeSetup(m_autoResume->isChecked()) && ok;
    ok = m_config->setDownloadAccelerate(m_downloadAccelerate->isChecked()) && ok;
    ok = m_config->setPoolDefault(m_poolDefault->text().trimmed()) && ok;

    if (!ok) {
        m_hint->setText(tr("保存失败：配置后端不可用或只读，设置未生效。"));
        m_hint->show();
        return;
    }
    accept();
}
