#include "createwizard.h"

#include "base/appconfig.h"
#include "base/uitokens.h"
#include "base/libvirtservice.h"
#include "base/osidentity.h"
#include "base/settingslogic.h"
#include "base/viewerlauncher.h"
#include "base/vmstate.h"
#include "base/wizardlogic.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QProgressDialog>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStorageInfo>
#include <QThread>
#include <QUrl>
#include <QVBoxLayout>

namespace {

qint64 hostMemoryMiB()
{
    QFile file(QStringLiteral("/proc/meminfo"));
    if (!file.open(QIODevice::ReadOnly))
        return 2048;
    const QString text = QString::fromLatin1(file.readAll());
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        if (!line.startsWith(QStringLiteral("MemTotal:")))
            continue;
        const QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (parts.size() >= 2)
            return parts.at(1).toLongLong() / 1024;
    }
    return 2048;
}

bool dirTraversableByOthers(const QString &path)
{
    const QFileInfo info(path);
    QDir dir(info.exists() ? info.absoluteFilePath() : info.absolutePath());
    while (true) {
        if (!(QFileInfo(dir.absolutePath()).permissions() & QFileDevice::ExeOther))
            return false;
        if (dir.isRoot())
            break;
        if (!dir.cdUp())
            break;
    }
    return true;
}

QString osLabel(xmlbuilder::OsFamily family)
{
    switch (family) {
    case xmlbuilder::OsFamily::Windows98:  return QStringLiteral("Windows 98 SE");
    case xmlbuilder::OsFamily::WindowsXp:  return QStringLiteral("Windows XP");
    case xmlbuilder::OsFamily::Windows7:   return QStringLiteral("Windows 7");
    case xmlbuilder::OsFamily::Windows11:  return QStringLiteral("Windows 11");
    case xmlbuilder::OsFamily::Windows10:  return QStringLiteral("Windows 10");
    case xmlbuilder::OsFamily::Linux:
    default:                               return QStringLiteral("Linux");
    }
}

} // namespace

CreateWizard::CreateWizard(LibvirtService *service, const QStringList &existingNames,
                           QWidget *parent)
    : QDialog(parent)
    , m_service(service)
    , m_existingNames(existingNames)
{
    setWindowTitle(tr("新建虚拟机"));
    resize(760, 620);
    setAcceptDrops(true);

    m_spec = xmlbuilder::defaultsFor(xmlbuilder::OsFamily::Linux);
    m_hostCpus = qMax(1, QThread::idealThreadCount());
    m_hostMemMiB = hostMemoryMiB();

    auto *layout = new QVBoxLayout(this);
    m_stepLabel = new QLabel(this);
    layout->addWidget(m_stepLabel);

    m_stack = new QStackedWidget(this);
    m_stack->addWidget(buildMediaPage());
    m_stack->addWidget(buildOsPage());
    m_stack->addWidget(buildResourcesPage());
    m_stack->addWidget(buildSummaryPage());
    layout->addWidget(m_stack, 1);

    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    m_back = new QPushButton(tr("上一步"), this);
    m_next = new QPushButton(tr("下一步"), this);
    m_cancel = new QPushButton(tr("取消"), this);
    buttons->addWidget(m_back);
    buttons->addWidget(m_next);
    buttons->addWidget(m_cancel);
    layout->addLayout(buttons);

    connect(m_back, &QPushButton::clicked, this, &CreateWizard::previousStep);
    connect(m_next, &QPushButton::clicked, this, &CreateWizard::nextStep);
    connect(m_cancel, &QPushButton::clicked, this, &QDialog::reject);

    if (m_service) {
        connect(m_service, &LibvirtService::snapshotReady,
                this, &CreateWizard::onSnapshot);
        connect(m_service, &LibvirtService::domainCreated,
                this, &CreateWizard::onDomainCreated);
        connect(m_service, &LibvirtService::importProgress,
                this, &CreateWizard::onImportProgress);
        m_service->refresh();
    }

    updateStep();
}

QWidget *CreateWizard::buildMediaPage()
{
    auto *page = new QWidget;
    auto *form = new QFormLayout(page);

    m_nameEdit = new QLineEdit(page);
    m_nameEdit->setPlaceholderText(tr("字母、数字、点、下划线、连字符"));
    form->addRow(tr("名称"), m_nameEdit);

    auto *isoBox = new QWidget(page);
    auto *isoLayout = new QVBoxLayout(isoBox);
    isoLayout->setContentsMargins(0, 0, 0, 0);
    m_isoLabel = new QLabel(tr("拖入 ISO 或点击选择"), isoBox);
    m_isoLabel->setAlignment(Qt::AlignCenter);
    m_isoLabel->setMinimumHeight(80);
    m_isoLabel->setWordWrap(true);
    m_isoLabel->setStyleSheet(QStringLiteral("border: 1px dashed #888; padding: 12px;"));
    auto *pick = new QPushButton(tr("选择 ISO…"), isoBox);
    m_isoHint = new QLabel(isoBox);
    m_isoHint->setWordWrap(true);
    isoLayout->addWidget(m_isoLabel);
    isoLayout->addWidget(pick);
    isoLayout->addWidget(m_isoHint);
    form->addRow(tr("安装介质"), isoBox);

    connect(pick, &QPushButton::clicked, this, &CreateWizard::chooseIso);
    return page;
}

QWidget *CreateWizard::buildOsPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    m_detectLabel = new QLabel(tr("选择 ISO 后自动识别；识别失败可手动选择"), page);
    m_detectLabel->setWordWrap(true);
    m_osCombo = new QComboBox(page);
    for (const osidentity::OsOption &option : osidentity::curated())
        m_osCombo->addItem(option.label, int(option.family));
    layout->addWidget(m_detectLabel);
    layout->addWidget(m_osCombo);
    layout->addStretch();

    connect(m_osCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CreateWizard::onOsChanged);
    return page;
}

QWidget *CreateWizard::buildResourcesPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    auto *form = new QFormLayout;

    m_hostLabel = new QLabel(tr("宿主：%1 核 / %2 MiB").arg(m_hostCpus).arg(m_hostMemMiB), page);
    form->addRow(m_hostLabel);

    m_vcpuSpin = new QSpinBox(page);
    m_vcpuSpin->setRange(1, m_hostCpus);
    form->addRow(tr("CPU"), m_vcpuSpin);

    m_memSpin = new QSpinBox(page);
    m_memSpin->setRange(512, int(qMin<qint64>(m_hostMemMiB, 1024 * 1024)));
    m_memSpin->setSuffix(tr(" MiB"));
    form->addRow(tr("内存"), m_memSpin);

    m_diskSpin = new QSpinBox(page);
    m_diskSpin->setRange(1, 4096);
    m_diskSpin->setSuffix(tr(" GiB"));
    form->addRow(tr("磁盘"), m_diskSpin);

    m_poolCombo = new QComboBox(page);
    form->addRow(tr("存储位置"), m_poolCombo);

    m_poolInfo = new QLabel(page);
    m_poolInfo->setWordWrap(true);
    form->addRow(m_poolInfo);

    m_customCheck = new QCheckBox(tr("新建存储位置"), page);
    form->addRow(m_customCheck);

    auto *customPathRow = new QWidget(page);
    auto *customPathLayout = new QHBoxLayout(customPathRow);
    customPathLayout->setContentsMargins(0, 0, 0, 0);
    m_customPath = new QLineEdit(customPathRow);
    m_customPath->setPlaceholderText(tr("新建目录池路径"));
    m_customDirButton = new QPushButton(tr("选择目录…"), customPathRow);
    customPathLayout->addWidget(m_customPath);
    customPathLayout->addWidget(m_customDirButton);
    form->addRow(tr("目录"), customPathRow);

    m_customPoolName = new QLineEdit(page);
    m_customPoolName->setPlaceholderText(tr("存储池名称"));
    form->addRow(tr("池名称"), m_customPoolName);

    m_errorLabel = new QLabel(page);
    m_errorLabel->setWordWrap(true);
    m_errorLabel->setStyleSheet(uitokens::errorTextStyle());
    form->addRow(m_errorLabel);

    layout->addLayout(form);
    layout->addStretch();

    const auto updateCustomState = [this] {
        const bool custom = m_customCheck->isChecked();
        m_poolCombo->setEnabled(!custom);
        m_customPath->setEnabled(custom);
        m_customPoolName->setEnabled(custom);
        m_customDirButton->setEnabled(custom);
        updatePoolInfo();
    };
    connect(m_customCheck, &QCheckBox::toggled, this, [updateCustomState] { updateCustomState(); });
    connect(m_poolCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this] { updatePoolInfo(); });
    connect(m_diskSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, [this] { updatePoolInfo(); });
    connect(m_customDirButton, &QPushButton::clicked, this, &CreateWizard::chooseCustomDir);
    connect(m_customPath, &QLineEdit::textChanged, this, [this] { updatePoolInfo(); });

    const wizardlogic::Limits initial = wizardlogic::limitsFor(m_spec.os, m_hostCpus, m_hostMemMiB);
    m_vcpuSpin->setRange(initial.vcpuMin, initial.vcpuMax);
    m_memSpin->setRange(initial.memoryMinMiB, initial.memoryMaxMiB);
    m_diskSpin->setRange(int(initial.diskMinGiB), 4096);
    m_vcpuSpin->setValue(m_spec.vcpu);
    m_memSpin->setValue(m_spec.memoryMiB);
    m_diskSpin->setValue(int(m_spec.diskSizeGiB));

    updateCustomState();
    return page;
}

QWidget *CreateWizard::buildSummaryPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);

    m_summary = new QLabel(page);
    m_summary->setWordWrap(true);
    m_summary->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_summary);

    auto *form = new QFormLayout;
    m_videoCombo = new QComboBox(page);
    m_videoCombo->addItem(QStringLiteral("qxl"), int(xmlbuilder::VideoModel::Qxl));
    m_videoCombo->addItem(QStringLiteral("vga"), int(xmlbuilder::VideoModel::Vga));
    m_videoCombo->addItem(QStringLiteral("virtio"), int(xmlbuilder::VideoModel::Virtio));
    m_videoCombo->addItem(QStringLiteral("cirrus"), int(xmlbuilder::VideoModel::Cirrus));
    form->addRow(tr("显卡"), m_videoCombo);

    m_autoStart = new QCheckBox(tr("创建后自动开机并打开显示"), page);
    m_autoStart->setChecked(true);
    form->addRow(m_autoStart);

    m_extraIsoRow = new QWidget(page);
    auto *extraLayout = new QHBoxLayout(m_extraIsoRow);
    extraLayout->setContentsMargins(0, 0, 0, 0);
    m_extraIsoEdit = new QLineEdit(m_extraIsoRow);
    m_extraIsoEdit->setReadOnly(true);
    m_extraIsoEdit->setPlaceholderText(tr("可选：virtio-win 驱动 ISO（用户自备）"));
    auto *extraButton = new QPushButton(tr("选择…"), m_extraIsoRow);
    extraLayout->addWidget(m_extraIsoEdit);
    extraLayout->addWidget(extraButton);
    form->addRow(tr("第二光驱"), m_extraIsoRow);
    m_extraIsoRow->setVisible(false);

    layout->addLayout(form);

    m_createError = new QLabel(page);
    m_createError->setWordWrap(true);
    m_createError->setStyleSheet(uitokens::errorTextStyle());
    layout->addWidget(m_createError);
    layout->addStretch();

    connect(extraButton, &QPushButton::clicked, this, &CreateWizard::chooseExtraIso);
    return page;
}

void CreateWizard::updateStep()
{
    m_stack->setCurrentIndex(m_step);
    m_back->setEnabled(m_step > 0 && !m_creating);
    m_next->setText(m_step == 3 ? tr("创建") : tr("下一步"));
    m_next->setEnabled(!m_creating);
    m_cancel->setEnabled(!m_creating);

    const QStringList steps{
        tr("1 名称与介质"),
        tr("2 系统类型"),
        tr("3 资源与存储"),
        tr("4 摘要与创建"),
    };
    QStringList html;
    for (int i = 0; i < steps.size(); ++i) {
        html << (i == m_step ? QStringLiteral("<b>%1</b>").arg(steps.at(i)) : steps.at(i));
    }
    m_stepLabel->setText(html.join(QStringLiteral(" &nbsp;·&nbsp; ")));

    if (m_step == 2) {
        updatePoolInfo();
        if (m_poolCombo->count() == 0 && m_service)
            m_service->refresh();
    }
    if (m_step == 3)
        updateSummary();
}

bool CreateWizard::validateStep()
{
    m_errorLabel->clear();
    m_createError->clear();

    if (m_step == 0) {
        const QString name = m_nameEdit->text().trimmed();
        const QString nameProblem = xmlbuilder::nameError(name);
        if (!nameProblem.isEmpty()) {
            m_isoHint->setText(nameProblem);
            m_isoHint->setStyleSheet(uitokens::errorTextStyle());
            return false;
        }
        if (m_existingNames.contains(name)) {
            m_isoHint->setText(tr("名称已存在，请换一个"));
            m_isoHint->setStyleSheet(uitokens::errorTextStyle());
            return false;
        }
        if (m_isoPath.isEmpty() || !QFileInfo(m_isoPath).isFile()) {
            m_isoHint->setText(tr("请选择安装 ISO"));
            m_isoHint->setStyleSheet(uitokens::errorTextStyle());
            return false;
        }
        m_spec.name = name;
        return true;
    }

    if (m_step == 1)
        return true;

    if (m_step == 2) {
        m_spec.vcpu = m_vcpuSpin->value();
        m_spec.memoryMiB = m_memSpin->value();
        m_spec.diskSizeGiB = m_diskSpin->value();

        if (customStorage()) {
            const QString path = m_customPath->text().trimmed();
            const QString poolName = m_customPoolName->text().trimmed();
            if (path.isEmpty() || poolName.isEmpty()) {
                m_errorLabel->setText(tr("请填写新建存储位置的目录与池名称"));
                return false;
            }
            if (!xmlbuilder::nameError(poolName).isEmpty()) {
                m_errorLabel->setText(tr("存储池名称只能包含字母、数字、点、下划线和连字符"));
                return false;
            }
            if (!dirTraversableByOthers(path)) {
                m_errorLabel->setText(tr("该目录 qemu 无法穿越（缺少 other-execute），请选择 /tmp 等目录"));
                return false;
            }
        } else if (selectedPoolName().isEmpty()) {
            m_errorLabel->setText(tr("请选择存储池"));
            return false;
        }

        const wizardlogic::Validation validation = wizardlogic::validate(
            m_spec, m_hostCpus, m_hostMemMiB, selectedPoolFreeGiB(), m_existingNames);
        if (!validation.ok()) {
            m_errorLabel->setText(validation.errors.join(QStringLiteral("；")));
            return false;
        }
        if (!validation.warnings.isEmpty())
            m_poolInfo->setText(validation.warnings.join(QStringLiteral("；")));
        return true;
    }

    if (m_step == 3) {
        if (!m_extraIsoPath.isEmpty() && !QFileInfo(m_extraIsoPath).isFile()) {
            m_createError->setText(tr("第二光驱 ISO 不存在"));
            return false;
        }
        return true;
    }
    return true;
}

void CreateWizard::nextStep()
{
    if (!validateStep())
        return;
    if (m_step < 3) {
        ++m_step;
        updateStep();
    } else {
        startCreate();
    }
}

void CreateWizard::previousStep()
{
    if (m_step > 0) {
        --m_step;
        updateStep();
    }
}

void CreateWizard::setAppConfig(AppConfig *config)
{
    m_appConfig = config;
    // 「创建后自动开机并打开显示」默认值跟随全局设置；用户仍可在本页临时改。
    if (m_autoStart)
        m_autoStart->setChecked(!config || config->autoOpenViewer());
}

void CreateWizard::chooseIso()
{
    const QString start = settingslogic::isoStartDir(
        m_appConfig ? m_appConfig->isoDirectory() : QString(), QDir::homePath());
    const QString path = QFileDialog::getOpenFileName(
        this, tr("选择 ISO"), start, tr("ISO 镜像 (*.iso);;所有文件 (*)"));
    if (path.isEmpty())
        return;
    if (m_appConfig)
        m_appConfig->setIsoDirectory(QFileInfo(path).absolutePath());
    setIso(path);
}

void CreateWizard::chooseExtraIso()
{
    const QString start = settingslogic::isoStartDir(
        m_appConfig ? m_appConfig->isoDirectory() : QString(), QDir::homePath());
    const QString path = QFileDialog::getOpenFileName(
        this, tr("选择 virtio-win ISO"), start, tr("ISO 镜像 (*.iso);;所有文件 (*)"));
    if (!path.isEmpty())
        setExtraIso(path);
}

void CreateWizard::chooseCustomDir()
{
    const QString path = QFileDialog::getExistingDirectory(
        this, tr("选择存储目录"), QStringLiteral("/tmp"));
    if (path.isEmpty())
        return;
    m_customPath->setText(path);
    if (m_customPoolName->text().trimmed().isEmpty()) {
        QString base = QFileInfo(path).fileName();
        if (base.isEmpty())
            base = QStringLiteral("pool");
        m_customPoolName->setText(QStringLiteral("m2-pool-%1").arg(base));
    }
    updatePoolInfo();
}

void CreateWizard::setIso(const QString &path)
{
    const QFileInfo info(path);
    if (!info.isFile() || info.suffix().compare(QStringLiteral("iso"), Qt::CaseInsensitive) != 0) {
        m_isoHint->setText(tr("请选择有效的 ISO 文件"));
        m_isoHint->setStyleSheet(uitokens::errorTextStyle());
        return;
    }

    m_isoPath = path;
    m_spec.isoPath = path;
    m_isoLabel->setText(QStringLiteral("%1\n%2").arg(info.fileName(), path));
    m_importIso = wizardlogic::needsImportForQemu(path);
    m_isoHint->setStyleSheet(QString());
    m_isoHint->setText(m_importIso
        ? tr("该 ISO 当前权限 qemu 不可读，创建时将自动导入存储池。")
        : tr("ISO 可直接使用。"));

    const osidentity::OsOption detected = osidentity::detectFromIso(path);
    m_detectLabel->setText(tr("已识别：%1").arg(detected.label));
    const int index = m_osCombo->findData(int(detected.family));
    if (index >= 0)
        m_osCombo->setCurrentIndex(index);
    updateSummary();
}

void CreateWizard::setExtraIso(const QString &path)
{
    const QFileInfo info(path);
    if (!info.isFile()) {
        m_createError->setText(tr("第二光驱 ISO 不存在"));
        return;
    }
    m_extraIsoPath = path;
    m_spec.extraIsoPath = path;
    m_extraIsoEdit->setText(path);
    updateSummary();
}

void CreateWizard::onOsChanged()
{
    const auto family = static_cast<xmlbuilder::OsFamily>(m_osCombo->currentData().toInt());
    xmlbuilder::DomainSpec defaults = xmlbuilder::defaultsFor(family);
    defaults.name = m_spec.name;
    defaults.isoPath = m_isoPath;
    defaults.extraIsoPath = m_extraIsoPath;
    m_spec = defaults;

    if (m_vcpuSpin) {
        const wizardlogic::Limits limits = wizardlogic::limitsFor(family, m_hostCpus, m_hostMemMiB);
        m_vcpuSpin->setRange(limits.vcpuMin, limits.vcpuMax);
        m_memSpin->setRange(limits.memoryMinMiB, limits.memoryMaxMiB);
        m_diskSpin->setRange(int(limits.diskMinGiB), 4096);
        m_vcpuSpin->setValue(m_spec.vcpu);
        m_memSpin->setValue(m_spec.memoryMiB);
        m_diskSpin->setValue(int(m_spec.diskSizeGiB));
    }
    if (m_videoCombo) {
        const int index = m_videoCombo->findData(int(m_spec.video));
        if (index >= 0)
            m_videoCombo->setCurrentIndex(index);
    }
    if (m_extraIsoRow)
        m_extraIsoRow->setVisible(family != xmlbuilder::OsFamily::Linux
                                  && family != xmlbuilder::OsFamily::Windows98);
    updateSummary();
}

void CreateWizard::onSnapshot(const libvirtdata::Snapshot &snapshot)
{
    m_pools = snapshot.pools;
    const QString previous = m_poolCombo->currentData().toString();
    m_poolCombo->blockSignals(true);
    m_poolCombo->clear();
    for (const libvirtdata::PoolInfo &pool : m_pools) {
        m_poolCombo->addItem(tr("%1（可用 %2 GiB）").arg(pool.name).arg(pool.availableGiB),
                             pool.name);
    }
    int index = m_poolCombo->findData(previous);
    if (index < 0) {
        QStringList names;
        names.reserve(m_pools.size());
        for (const libvirtdata::PoolInfo &pool : m_pools)
            names << pool.name;
        const QString preferred = settingslogic::resolveDefaultPool(
            m_appConfig ? m_appConfig->poolDefault() : QStringLiteral("default"), names);
        index = m_poolCombo->findData(preferred);
    }
    if (index < 0 && m_poolCombo->count() > 0)
        index = 0;
    if (index >= 0)
        m_poolCombo->setCurrentIndex(index);
    m_poolCombo->blockSignals(false);
    updatePoolInfo();
}

void CreateWizard::onDomainCreated(bool ok, const QString &message, const QString &domainName)
{
    // 创建结束后不再接收进度，避免后续排队的 importProgress 打到已销毁的进度框。
    if (m_service)
        disconnect(m_service, &LibvirtService::importProgress, this, nullptr);
    if (m_progress) {
        m_progress->close();
        m_progress->deleteLater();
        m_progress = nullptr;
    }
    m_creating = false;
    updateStep();

    if (!ok) {
        m_createError->setText(message);
        m_step = 3;
        updateStep();
        return;
    }

    if (m_autoStart && m_autoStart->isChecked()) {
        QString error;
        viewer::launch(domainName, false, &error);
    }
    accept();
}

void CreateWizard::onImportProgress(int percent, const QString &message)
{
    QPointer<QProgressDialog> dialog = m_progress;
    if (!m_creating || !dialog)
        return;
    dialog->setValue(percent);
    // setValue 期间可能重入并完成创建（domainCreated 为队列连接），此时进度框已被
    // onDomainCreated 关闭并置空，必须重新校验，否则会对空指针调用 setLabelText。
    if (!m_creating || !dialog)
        return;
    if (!message.isEmpty())
        dialog->setLabelText(message);
}

void CreateWizard::updatePoolInfo()
{
    if (!m_poolInfo)
        return;
    qint64 freeGiB = selectedPoolFreeGiB();
    if (customStorage()) {
        m_poolInfo->setText(tr("新建目录池，可用 %1 GiB").arg(freeGiB));
    } else {
        m_poolInfo->setText(tr("所选存储池可用 %1 GiB").arg(freeGiB));
    }
    const int disk = m_diskSpin ? m_diskSpin->value() : 0;
    if (freeGiB >= 0 && disk > freeGiB) {
        m_poolInfo->setStyleSheet(uitokens::errorTextStyle());
        m_poolInfo->setText(m_poolInfo->text() + tr("；空间不足"));
    } else {
        m_poolInfo->setStyleSheet(QString());
    }
}

void CreateWizard::updateSummary()
{
    if (!m_summary)
        return;

    if (m_videoCombo) {
        const int index = m_videoCombo->findData(int(m_spec.video));
        if (index >= 0 && m_videoCombo->currentIndex() != index)
            m_videoCombo->setCurrentIndex(index);
    }

    const QString poolText = customStorage()
        ? tr("%1（新建目录池：%2）").arg(m_customPoolName->text(), m_customPath->text())
        : selectedPoolName();
    const QString isoText = m_importIso
        ? tr("%1（将导入存储池）").arg(QFileInfo(m_isoPath).fileName())
        : QFileInfo(m_isoPath).fileName();

    m_summary->setText(
        tr("<b>%1</b><br/>"
           "系统类型：%2　固件：%3<br/>"
           "CPU：%4 核　内存：%5 MiB　磁盘：%6 GiB<br/>"
           "存储位置：%7<br/>"
           "安装介质：%8<br/>"
           "网络：default（NAT）　显卡：%9")
            .arg(m_nameEdit->text().trimmed(),
                 osLabel(m_spec.os),
                 m_spec.firmware == xmlbuilder::Firmware::Uefi ? tr("UEFI") : tr("BIOS"))
            .arg(m_vcpuSpin ? m_vcpuSpin->value() : m_spec.vcpu)
            .arg(m_memSpin ? m_memSpin->value() : m_spec.memoryMiB)
            .arg(m_diskSpin ? m_diskSpin->value() : m_spec.diskSizeGiB)
            .arg(poolText, isoText)
            .arg(m_videoCombo ? m_videoCombo->currentText() : QStringLiteral("qxl")));
}

QString CreateWizard::selectedPoolName() const
{
    if (customStorage())
        return m_customPoolName->text().trimmed();
    return m_poolCombo ? m_poolCombo->currentData().toString() : QString();
}

qint64 CreateWizard::selectedPoolFreeGiB() const
{
    if (customStorage()) {
        const QString path = QDir::cleanPath(m_customPath->text().trimmed());
        if (path.isEmpty())
            return 0;
        // 目录可能尚未创建：向上取最近的已存在祖先判断空间，
        // 否则新建目录会因 QStorageInfo 无效被误判为「空间不足」。
        QDir dir(path);
        while (!dir.exists() && !dir.isRoot() && dir.cdUp()) {
        }
        QStorageInfo storage(dir.exists() ? dir.absolutePath() : QDir::rootPath());
        if (!storage.isValid())
            return 0;
        return storage.bytesAvailable() / (1024LL * 1024 * 1024);
    }
    const QString name = selectedPoolName();
    for (const libvirtdata::PoolInfo &pool : m_pools) {
        if (pool.name == name)
            return pool.availableGiB;
    }
    return 0;
}

bool CreateWizard::customStorage() const
{
    return m_customCheck && m_customCheck->isChecked();
}

void CreateWizard::startCreate()
{
    if (m_creating || !m_service)
        return;

    m_spec.name = m_nameEdit->text().trimmed();
    m_spec.vcpu = m_vcpuSpin->value();
    m_spec.memoryMiB = m_memSpin->value();
    m_spec.diskSizeGiB = m_diskSpin->value();
    m_spec.isoPath = m_isoPath;
    m_spec.extraIsoPath = m_extraIsoPath;
    m_spec.diskPath.clear();
    if (m_videoCombo) {
        m_spec.video = static_cast<xmlbuilder::VideoModel>(m_videoCombo->currentData().toInt());
    }

    libvirtwrite::CreatePlan plan;
    plan.spec = m_spec;
    plan.poolName = selectedPoolName();
    if (customStorage())
        plan.newPoolPath = m_customPath->text().trimmed();
    plan.volumeName = m_spec.name + QStringLiteral(".qcow2");
    plan.diskSizeGiB = m_diskSpin->value();
    plan.importIso = m_importIso;
    plan.start = true;

    m_creating = true;
    updateStep();

    // 失败后重试时恢复进度连接（onDomainCreated 结束时会断开）。
    if (m_service)
        connect(m_service, &LibvirtService::importProgress,
                this, &CreateWizard::onImportProgress, Qt::UniqueConnection);

    m_progress = new QProgressDialog(tr("正在创建虚拟机…"), QString(), 0, 100, this);
    m_progress->setWindowTitle(tr("创建虚拟机"));
    m_progress->setWindowModality(Qt::WindowModal);
    m_progress->setCancelButton(nullptr);
    m_progress->setMinimumDuration(0);
    m_progress->setAutoClose(false);
    m_progress->setAutoReset(false);
    m_progress->show();

    m_service->createDomain(plan);
}

void CreateWizard::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void CreateWizard::dropEvent(QDropEvent *event)
{
    const QList<QUrl> urls = event->mimeData()->urls();
    for (const QUrl &url : urls) {
        if (!url.isLocalFile())
            continue;
        const QString path = url.toLocalFile();
        if (QFileInfo(path).suffix().compare(QStringLiteral("iso"), Qt::CaseInsensitive) == 0) {
            setIso(path);
            event->acceptProposedAction();
            return;
        }
    }
}
