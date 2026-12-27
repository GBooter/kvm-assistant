#include "wizardcontroller.h"

#include "base/appconfig.h"
#include "base/capabilitytable.h"
#include "base/envdetector.h"
#include "base/errorl10n.h"
#include "base/helperclient.h"
#include "base/libvirtservice.h"
#include "base/libvirtwriter.h"
#include "base/settingslogic.h"
#include "base/vmorganization.h"
#include "view/shellstate.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>

namespace {

QString videoLabelFor(xmlbuilder::VideoModel video)
{
    switch (video) {
    case xmlbuilder::VideoModel::Qxl:    return QStringLiteral("qxl");
    case xmlbuilder::VideoModel::Vga:    return QStringLiteral("vga");
    case xmlbuilder::VideoModel::Virtio: return QStringLiteral("virtio");
    case xmlbuilder::VideoModel::Cirrus: return QStringLiteral("cirrus");
    case xmlbuilder::VideoModel::Vmware: return QStringLiteral("vmvga");
    }
    return QStringLiteral("qxl");
}

bool parseVideo(const QString &model, xmlbuilder::VideoModel *out)
{
    if (model == QLatin1String("qxl"))        { *out = xmlbuilder::VideoModel::Qxl; return true; }
    if (model == QLatin1String("vga"))        { *out = xmlbuilder::VideoModel::Vga; return true; }
    if (model == QLatin1String("virtio"))     { *out = xmlbuilder::VideoModel::Virtio; return true; }
    if (model == QLatin1String("cirrus"))     { *out = xmlbuilder::VideoModel::Cirrus; return true; }
    if (model == QLatin1String("vmvga"))      { *out = xmlbuilder::VideoModel::Vmware; return true; }
    return false;
}

} // namespace

WizardController::WizardController(LibvirtService *libvirt, AppConfig *config,
                                   ShellState *shell, QObject *parent)
    : QObject(parent)
    , m_libvirt(libvirt)
    , m_config(config)
    , m_shell(shell)
{
    m_catalog = osidentity::curated();
    for (const osidentity::OsOption &option : m_catalog) {
        QVariantMap map;
        map.insert(QStringLiteral("id"), option.id);
        map.insert(QStringLiteral("key"), option.id);
        map.insert(QStringLiteral("label"), option.label);
        map.insert(QStringLiteral("family"), int(option.family));
        map.insert(QStringLiteral("familyKey"), familyKey(option.family));
        m_osOptions << map;
    }

    refreshHostInfo();
    refreshHostDefaults();

    if (m_libvirt) {
        if (m_libvirt->hasSnapshot()) {
            m_snapshot = m_libvirt->snapshot();
            for (const libvirtdata::DomainInfo &domain : m_snapshot.domains)
                m_existingNames << domain.name;
        }
        connect(m_libvirt, &LibvirtService::snapshotReady,
                this, &WizardController::onSnapshotReady);
        connect(m_libvirt, &LibvirtService::domainCreated,
                this, &WizardController::onDomainCreated);
        connect(m_libvirt, &LibvirtService::importProgress,
                this, &WizardController::onImportProgress);
    }

    reset();
}

void WizardController::refreshHostInfo()
{
    if (m_hostOverridden)
        return;
    env::EnvDetector detector;
    const env::HostInfo info = detector.hostInfoLocal();
    m_hostCpus = qMax(1, info.threads > 0 ? info.threads : QThread::idealThreadCount());
    m_hostMemMiB = info.memTotalKiB > 0 ? qint64(info.memTotalKiB / 1024) : qint64(4096);
    if (m_hostMemMiB < 512)
        m_hostMemMiB = 512;
}

void WizardController::refreshHostDefaults()
{
    // 默认按 Linux 规格起步；随后由 reset()/setOs() 调整。
    const xmlbuilder::DomainSpec defaults = xmlbuilder::defaultsFor(m_osFamily);
    m_firmware = defaults.firmware;
    m_vcpu = defaults.vcpu;
    m_memoryMiB = defaults.memoryMiB;
    m_diskGiB = int(defaults.diskSizeGiB);
    m_videoModel = videoLabelFor(defaults.video);
    m_diskFormat = defaults.diskFormat.isEmpty() ? QStringLiteral("qcow2") : defaults.diskFormat;
    refreshLimits();
}

void WizardController::refreshLimits()
{
    m_limits = wizardlogic::limitsFor(m_osFamily, m_hostCpus, m_hostMemMiB);
    m_vcpu = qBound(m_limits.vcpuMin, m_vcpu, m_limits.vcpuMax);
    m_memoryMiB = qBound(m_limits.memoryMinMiB, m_memoryMiB, m_limits.memoryMaxMiB);
    m_diskGiB = qBound(int(m_limits.diskMinGiB), m_diskGiB, 4096);
}

void WizardController::setHostOverride(int cpus, qint64 memoryMiB)
{
    m_hostOverridden = true;
    m_hostCpus = qMax(1, cpus);
    m_hostMemMiB = qMax(qint64(512), memoryMiB);
    refreshLimits();
    emit formChanged();
}

void WizardController::reloadFolders()
{
    m_folders.clear();
    m_folderLabels.clear();
    vmorg::Store store;
    const vmorg::Data data = store.load();
    auto folderById = [&data](const QString &id) -> const vmorg::Folder * {
        if (id.isEmpty())
            return nullptr;
        for (const vmorg::Folder &f : data.folders) {
            if (vmorg::folderId(f) == id)
                return &f;
        }
        return nullptr;
    };
    for (const vmorg::Folder &folder : data.folders) {
        if (folder.name.trimmed().isEmpty())
            continue;
        const QString id = vmorg::folderId(folder);
        m_folders << id;
        // 显示完整文件夹路径（如“父级 / 子级”），避免不同分支同名时无法区分。
        QStringList parts;
        const vmorg::Folder *cur = &folder;
        QSet<QString> seen;
        while (cur) {
            const QString curId = vmorg::folderId(*cur);
            if (seen.contains(curId))
                break;
            seen.insert(curId);
            parts.prepend(cur->name);
            cur = folderById(cur->parent);
        }
        m_folderLabels << parts.join(QStringLiteral(" / "));
    }
    emit foldersChanged();
}

QString WizardController::folderDisplayName(const QString &id) const
{
    const int idx = m_folders.indexOf(id);
    if (idx >= 0 && idx < m_folderLabels.size())
        return m_folderLabels.at(idx);
    return id;
}

void WizardController::reloadPools()
{
    m_pools.clear();
    QStringList names;
    for (const libvirtdata::PoolInfo &pool : m_snapshot.pools) {
        QVariantMap map;
        map.insert(QStringLiteral("name"), pool.name);
        map.insert(QStringLiteral("availableGiB"), pool.availableGiB);
        map.insert(QStringLiteral("path"), pool.path);
        map.insert(QStringLiteral("active"), pool.active);
        m_pools << map;
        names << pool.name;
    }
    if (!names.contains(m_poolName)) {
        const QString configured = m_config ? m_config->poolDefault() : QString();
        m_poolName = settingslogic::resolveDefaultPool(configured, names);
    }
    emit poolsChanged();
}

void WizardController::reloadNetworks()
{
    m_networks.clear();
    QStringList names;
    QSet<QString> seen;
    for (const libvirtdata::NetworkInfo &net : m_snapshot.networks) {
        if (net.name.isEmpty() || seen.contains(net.name))
            continue;
        seen.insert(net.name);
        names << net.name;
        QVariantMap map;
        map.insert(QStringLiteral("name"), net.name);
        map.insert(QStringLiteral("active"), net.active);
        map.insert(QStringLiteral("autostart"), net.autostart);
        map.insert(QStringLiteral("kind"), net.kind);
        map.insert(QStringLiteral("cidr"), net.cidr);
        m_networks << map;
    }
    // 未取得 libvirt 网络列表时保留默认 NAT 网络，保证离线/首次启动仍可创建。
    if (m_networks.isEmpty()) {
        QVariantMap map;
        map.insert(QStringLiteral("name"), QStringLiteral("default"));
        map.insert(QStringLiteral("active"), true);
        map.insert(QStringLiteral("autostart"), true);
        m_networks << map;
        names << QStringLiteral("default");
    }
    if (!names.contains(m_network)) {
        QString pick = names.contains(QStringLiteral("default")) ? QStringLiteral("default")
                                                                  : QString();
        if (pick.isEmpty()) {
            for (const QVariant &v : m_networks) {
                const QVariantMap map = v.toMap();
                if (map.value(QStringLiteral("active")).toBool()) {
                    pick = map.value(QStringLiteral("name")).toString();
                    break;
                }
            }
        }
        if (pick.isEmpty() && !m_networks.isEmpty())
            pick = m_networks.constFirst().toMap().value(QStringLiteral("name")).toString();
        m_network = pick;
    }
    emit networksChanged();
}

bool WizardController::networkKnown(const QString &name) const
{
    for (const QVariant &v : m_networks) {
        if (v.toMap().value(QStringLiteral("name")).toString() == name)
            return true;
    }
    return false;
}

QString WizardController::networkDisplayText() const
{
    const QString name = m_network.isEmpty() ? QStringLiteral("default") : m_network;
    bool active = true;
    for (const QVariant &v : m_networks) {
        const QVariantMap map = v.toMap();
        if (map.value(QStringLiteral("name")).toString() == name) {
            active = map.value(QStringLiteral("active")).toBool();
            break;
        }
    }
    if (name == QLatin1String("default"))
        return active ? QStringLiteral("default（NAT）")
                      : QStringLiteral("default（NAT，未激活）");
    return active ? name : QStringLiteral("%1（未激活）").arg(name);
}

QString WizardController::networkHint() const
{
    if (m_network.isEmpty())
        return QString();
    for (const QVariant &v : m_networks) {
        const QVariantMap map = v.toMap();
        if (map.value(QStringLiteral("name")).toString() == m_network) {
            if (!map.value(QStringLiteral("active")).toBool())
                return QStringLiteral("所选网络当前未激活，创建后请先激活该网络再启动虚拟机。");
            return QString();
        }
    }
    return QString();
}

const osidentity::OsOption *WizardController::curatedOption(const QString &id) const
{
    for (const osidentity::OsOption &option : m_catalog) {
        if (option.id == id)
            return &option;
    }
    return nullptr;
}

QString WizardController::findOsIdFor(const osidentity::OsOption &option) const
{
    if (const osidentity::OsOption *sameId = curatedOption(option.id))
        return sameId->id;
    for (const osidentity::OsOption &candidate : m_catalog) {
        if (candidate.family == option.family && candidate.label == option.label)
            return candidate.id;
    }
    for (const osidentity::OsOption &candidate : m_catalog) {
        if (candidate.family == option.family)
            return candidate.id;
    }
    return QString();
}

QString WizardController::familyKey(xmlbuilder::OsFamily family)
{
    switch (family) {
    case xmlbuilder::OsFamily::Linux:     return QStringLiteral("linux");
    case xmlbuilder::OsFamily::Windows98: return QStringLiteral("windows98");
    case xmlbuilder::OsFamily::WindowsXp: return QStringLiteral("windowsxp");
    case xmlbuilder::OsFamily::Windows7:  return QStringLiteral("windows7");
    case xmlbuilder::OsFamily::Windows10: return QStringLiteral("windows10");
    case xmlbuilder::OsFamily::Windows11: return QStringLiteral("windows11");
    }
    return QStringLiteral("linux");
}

xmlbuilder::OsFamily WizardController::familyFromKey(const QString &key)
{
    if (key == QLatin1String("windows98"))  return xmlbuilder::OsFamily::Windows98;
    if (key == QLatin1String("windowsxp"))  return xmlbuilder::OsFamily::WindowsXp;
    if (key == QLatin1String("windows7"))   return xmlbuilder::OsFamily::Windows7;
    if (key == QLatin1String("windows10"))  return xmlbuilder::OsFamily::Windows10;
    if (key == QLatin1String("windows11"))  return xmlbuilder::OsFamily::Windows11;
    return xmlbuilder::OsFamily::Linux;
}

QString WizardController::videoKey(xmlbuilder::VideoModel video)
{
    return videoLabelFor(video);
}

QString WizardController::videoLabel(const QString &model)
{
    return model;
}

bool WizardController::isKnownVideo(const QString &model)
{
    xmlbuilder::VideoModel parsed;
    return parseVideo(model, &parsed);
}

QString WizardController::osLabel() const
{
    if (const osidentity::OsOption *option = curatedOption(m_osId))
        return option->label;
    return m_osId;
}

QString WizardController::firmware() const
{
    return m_firmware == xmlbuilder::Firmware::Uefi ? QStringLiteral("UEFI")
                                                    : QStringLiteral("BIOS");
}

QString WizardController::firmwareLabel() const
{
    return firmware();
}

bool WizardController::ovmfAvailable()
{
    return QFileInfo::exists(QStringLiteral("/usr/share/OVMF/OVMF_CODE_4M.fd"))
        && QFileInfo::exists(QStringLiteral("/usr/share/OVMF/OVMF_VARS_4M.fd"));
}

bool WizardController::firmwareAllowed(xmlbuilder::OsFamily family,
                                       xmlbuilder::Firmware firmwareValue)
{
    if (family == xmlbuilder::OsFamily::Windows10
        || family == xmlbuilder::OsFamily::Windows11)
        return firmwareValue == xmlbuilder::Firmware::Uefi;
    if (family != xmlbuilder::OsFamily::Linux)
        return firmwareValue == xmlbuilder::Firmware::Bios;   // 98/XP/7 只能 BIOS
    return true;   // Linux/deepin 可选 BIOS 或 UEFI
}

QVariantList WizardController::firmwareOptions() const
{
    QVariantList options;
    const bool ovmf = ovmfAvailable();
    const bool linux = m_osFamily == xmlbuilder::OsFamily::Linux;
    const auto add = [&options, ovmf, linux](xmlbuilder::Firmware value) {
        const bool uefi = value == xmlbuilder::Firmware::Uefi;
        QVariantMap option;
        option.insert(QStringLiteral("value"), uefi ? QStringLiteral("UEFI")
                                                    : QStringLiteral("BIOS"));
        option.insert(QStringLiteral("label"),
                      !uefi ? QStringLiteral("BIOS")
                            : (ovmf ? QStringLiteral("UEFI（OVMF）")
                                    : QStringLiteral("UEFI（需安装 OVMF）")));
        // Windows 10/11 默认固件就是 UEFI（缺 OVMF 时由 osHint 提示补齐），
        // 不允许因缺件而把唯一选项置灰；Linux 则按 OVMF 是否可用开放切换。
        option.insert(QStringLiteral("enabled"), !uefi || ovmf || !linux);
        options << option;
    };
    if (firmwareAllowed(m_osFamily, xmlbuilder::Firmware::Bios))
        add(xmlbuilder::Firmware::Bios);
    if (firmwareAllowed(m_osFamily, xmlbuilder::Firmware::Uefi))
        add(xmlbuilder::Firmware::Uefi);
    return options;
}

void WizardController::setFirmware(const QString &value)
{
    const xmlbuilder::Firmware wanted = value.compare(QStringLiteral("UEFI"), Qt::CaseInsensitive) == 0
                                      ? xmlbuilder::Firmware::Uefi
                                      : xmlbuilder::Firmware::Bios;
    if (!firmwareAllowed(m_osFamily, wanted))
        return;
    if (wanted == xmlbuilder::Firmware::Uefi && !ovmfAvailable())
        return;
    if (m_firmware == wanted)
        return;
    m_firmware = wanted;
    emit formChanged();
}

QString WizardController::firmwareHint() const
{
    switch (m_osFamily) {
    case xmlbuilder::OsFamily::Windows11:
        return QStringLiteral("Windows 11 固定使用 UEFI + TPM 2.0；固件不可切换。");
    case xmlbuilder::OsFamily::Windows10:
        return QStringLiteral("Windows 10 固定使用 UEFI（OVMF）；固件不可切换。");
    case xmlbuilder::OsFamily::Windows98:
    case xmlbuilder::OsFamily::WindowsXp:
    case xmlbuilder::OsFamily::Windows7:
        return QStringLiteral("旧版 Windows 仅支持 BIOS + IDE；固件不可切换。");
    case xmlbuilder::OsFamily::Linux:
    default:
        return ovmfAvailable()
             ? QStringLiteral("Linux/deepin 可选 BIOS 或 UEFI（OVMF）；UEFI 安装请使用支持 EFI 的发行版镜像。")
             : QStringLiteral("未检测到 OVMF 固件，当前仅能使用 BIOS；在环境管家中安装 OVMF 后可切换 UEFI。");
    }
}

QString WizardController::osHint() const
{
    switch (m_osFamily) {
    case xmlbuilder::OsFamily::Windows11: {
        const bool ovmf =
            QFileInfo::exists(QStringLiteral("/usr/share/OVMF/OVMF_CODE_4M.fd"))
            && QFileInfo::exists(QStringLiteral("/usr/share/OVMF/OVMF_VARS_4M.fd"));
        const bool swtpm = !QStandardPaths::findExecutable(QStringLiteral("swtpm")).isEmpty();
        const capability::FirmwareSupport support = capability::firmwareSupport(ovmf, swtpm);
        QString hint = QStringLiteral(
            "Windows 11 需要 UEFI + TPM 2.0（OVMF 与 swtpm），至少 4 GiB 内存、2 核 CPU 与 "
            "64 GiB 磁盘；将自动启用安全启动（SMM）。");
        if (!support.uefiPflash || !support.tpm2) {
            QStringList missing;
            if (!support.uefiPflash)
                missing << QStringLiteral("OVMF");
            if (!support.tpm2)
                missing << QStringLiteral("swtpm");
            hint += QStringLiteral("当前未检测到 %1，请先在环境管家中补齐。")
                        .arg(missing.join(QStringLiteral(" / ")));
        } else {
            hint += QStringLiteral("当前 OVMF 与 swtpm 已就绪。");
        }
        return hint;
    }
    case xmlbuilder::OsFamily::Windows10:
        return QStringLiteral("Windows 10 使用 UEFI 固件（OVMF）、SATA 磁盘与 e1000e 网卡，"
                              "不支持自动 TPM（可后续在硬件页调整）。");
    case xmlbuilder::OsFamily::Windows98:
        return QStringLiteral("Windows 98 使用 BIOS 固件、i440fx 机型与 IDE 磁盘，"
                              "最多 1 核、1 GiB 内存、128 GiB 磁盘。");
    case xmlbuilder::OsFamily::WindowsXp:
        return QStringLiteral("Windows XP 使用 BIOS 固件、IDE 磁盘与 e1000 网卡，"
                              "最多 2 核、4 GiB 内存。");
    case xmlbuilder::OsFamily::Windows7:
        return QStringLiteral("Windows 7 使用 BIOS 固件与 IDE 磁盘（免驱动兼容）。");
    case xmlbuilder::OsFamily::Linux:
    default:
        return QStringLiteral("Linux 默认使用 BIOS 固件与 virtio 设备；如已安装 OVMF，可在下方将固件切换为 UEFI。");
    }
}

QString WizardController::isoHint() const
{
    if (m_isoLater)
        return QStringLiteral("稍后安装操作系统：仅创建空磁盘，稍后可在虚拟机设置中挂载 ISO。");
    if (m_isoPath.isEmpty())
        return QStringLiteral("选择本地 ISO 文件，或从下方 ISO 镜像库中选择；识别失败可手动选择系统类型。");
    const QFileInfo info(m_isoPath);
    if (!info.isFile() || info.suffix().compare(QStringLiteral("iso"), Qt::CaseInsensitive) != 0)
        return QStringLiteral("请选择有效的 ISO 文件（.iso）。");
    if (m_isoNeedsImport) {
        if (m_isoGranting)
            return QStringLiteral("正在申请授权，请稍候…");
        return QStringLiteral("QEMU 当前无法读取该 ISO，请点击“允许 QEMU 读取此文件”后继续。");
    }
    return QStringLiteral("ISO 可直接使用。");
}

QString WizardController::isoPermissionText() const
{
    if (!m_isoAccess.exists || !m_isoAccess.isIso || m_isoAccess.accessible)
        return QString();
    return isoaccess::permissionSummary(m_isoAccess).join(QLatin1Char('\n'));
}

QString WizardController::isoFileName() const
{
    return m_isoPath.isEmpty() ? QString() : QFileInfo(m_isoPath).fileName();
}

QString WizardController::isoSizeText() const
{
    const QFileInfo info(m_isoPath);
    if (!info.isFile())
        return QString();
    const qint64 bytes = info.size();
    constexpr double MiB = 1024.0 * 1024.0;
    if (bytes >= qint64(1024.0 * MiB))
        return QStringLiteral("%1 GB").arg(QString::number(bytes / (1024.0 * MiB), 'f', 1));
    return QStringLiteral("%1 MB").arg(QString::number(bytes / MiB, 'f', 0));
}

void WizardController::refreshIsoAccess()
{
    m_isoAccess = isoaccess::AccessInfo();
    m_isoNeedsImport = false;
    if (m_isoLater || m_isoPath.isEmpty())
        return;
    const QFileInfo info(m_isoPath);
    if (!info.isFile()
        || info.suffix().compare(QStringLiteral("iso"), Qt::CaseInsensitive) != 0)
        return;
    m_isoAccess = isoaccess::inspect(m_isoPath);
    m_isoNeedsImport = !m_isoAccess.accessible;
}

void WizardController::onIsoGrantFinished(int result, const QString &output, const QString &error)
{
    Q_UNUSED(output)
    if (!m_isoGranting)
        return;
    m_isoGranting = false;
    const auto res = static_cast<HelperClient::Result>(result);
    if (res == HelperClient::Result::Cancelled) {
        m_isoAccessError = QStringLiteral("已取消授权，QEMU 仍无法读取该 ISO。");
        emit formChanged();
        return;
    }
    if (res == HelperClient::Result::Failed) {
        m_isoAccessError = error.isEmpty()
                               ? QStringLiteral("授权失败，请检查系统 ACL 支持或安全策略。")
                               : error;
        emit formChanged();
        return;
    }
    refreshIsoAccess();
    if (m_isoNeedsImport) {
        m_isoAccessError = QStringLiteral("已设置 ACL，但 QEMU 仍无法读取（可能受 AppArmor 或挂载限制）。");
        emit formChanged();
        return;
    }
    m_isoAccessError.clear();
    emit formChanged();
}

void WizardController::grantIsoAccess()
{
    if (m_isoGranting || m_isoLater || m_isoPath.isEmpty())
        return;
    refreshIsoAccess();
    if (!m_isoNeedsImport) {
        m_isoAccessError.clear();
        emit formChanged();
        return;
    }
    m_isoAccessError.clear();
    if (!m_isoAccess.requiresAdmin) {
        QString err;
        if (!isoaccess::grantUnprivileged(m_isoAccess, &err)) {
            m_isoAccessError = err.isEmpty() ? QStringLiteral("授权失败") : err;
            emit formChanged();
            return;
        }
        refreshIsoAccess();
        if (m_isoNeedsImport)
            m_isoAccessError = QStringLiteral("已设置 ACL，但 QEMU 仍无法读取（可能受 AppArmor 或挂载限制）。");
        emit formChanged();
        return;
    }
    if (!m_isoHelper) {
        m_isoHelper = new HelperClient(this);
        connect(m_isoHelper, &HelperClient::finished, this,
                [this](HelperClient::Result result, const QString &output, const QString &error) {
                    onIsoGrantFinished(int(result), output, error);
                });
    }
    m_isoGranting = true;
    emit formChanged();
    if (!m_isoHelper->grantIsoAccess(m_isoAccess.path)) {
        m_isoGranting = false;
        m_isoAccessError = QStringLiteral("无法启动系统授权助手");
        emit formChanged();
    }
}

void WizardController::clearIsoAccessError()
{
    if (m_isoAccessError.isEmpty())
        return;
    m_isoAccessError.clear();
    emit formChanged();
}

QVariantMap WizardController::inspectIsoDrop(const QVariantList &urls) const
{
    QList<QUrl> list;
    for (const QVariant &v : urls) {
        QUrl url = v.toUrl();
        if (!url.isValid())
            url = QUrl(v.toString());
        list << url;
    }
    const QString err = wizardlogic::dropIsoError(list);
    QVariantMap out;
    out.insert(QStringLiteral("ok"), err.isEmpty());
    out.insert(QStringLiteral("error"), err);
    out.insert(QStringLiteral("path"), err.isEmpty() ? list.constFirst().toLocalFile() : QString());
    return out;
}

QString WizardController::setIsoPathFromUrl(const QString &urlOrPath)
{
    QString path = urlOrPath.trimmed();
    const QUrl url(path);
    if (url.isLocalFile())
        path = url.toLocalFile();
    const QString err = wizardlogic::dropIsoError({QUrl::fromLocalFile(path)});
    if (!err.isEmpty())
        return err;
    setIsoPath(path);
    return QString();
}

qint64 WizardController::poolFreeGiB() const
{
    for (const libvirtdata::PoolInfo &pool : m_snapshot.pools) {
        if (pool.name == m_poolName)
            return pool.availableGiB;
    }
    return 0;
}

QString WizardController::poolHint() const
{
    if (m_pools.isEmpty())
        return QStringLiteral("正在读取存储池…");
    if (m_poolName.isEmpty())
        return QStringLiteral("请选择存储池");
    return QStringLiteral("所选存储池可用 %1 GiB").arg(poolFreeGiB());
}

QString WizardController::hostText() const
{
    return QStringLiteral("宿主：%1 核 / %2 MiB").arg(m_hostCpus).arg(m_hostMemMiB);
}

QString WizardController::summaryText() const
{
    const QString displayName = m_name.trimmed().isEmpty() ? QStringLiteral("（未填写）")
                                                           : m_name.trimmed();
    const QString isoText = m_isoLater
                                ? QStringLiteral("稍后安装")
                                : (m_isoPath.isEmpty()
                                       ? QStringLiteral("未选择")
                                       : QFileInfo(m_isoPath).fileName()
                                             + (m_isoNeedsImport
                                                    ? QStringLiteral("（需授权 QEMU 读取）")
                                                    : QString()));
    QStringList lines;
    lines << QStringLiteral("名称：%1").arg(displayName);
    lines << QStringLiteral("配置类型：%1")
                 .arg(m_configType == QLatin1String("custom") ? QStringLiteral("自定义")
                                                               : QStringLiteral("典型（推荐）"));
    lines << QStringLiteral("系统类型：%1").arg(osLabel());
    lines << QStringLiteral("固件：%1").arg(firmwareLabel());
    lines << QStringLiteral("CPU：%1 核").arg(m_vcpu);
    lines << QStringLiteral("内存：%1 MiB").arg(m_memoryMiB);
    lines << QStringLiteral("磁盘：%1 GiB（%2）").arg(m_diskGiB).arg(m_diskFormat);
    lines << QStringLiteral("存储位置：%1（可用 %2 GiB）")
                 .arg(m_poolName.isEmpty() ? QStringLiteral("未选择") : m_poolName)
                 .arg(poolFreeGiB());
    lines << QStringLiteral("所属文件夹：%1")
                 .arg(m_folder.isEmpty() ? QStringLiteral("不归入文件夹") : folderDisplayName(m_folder));
    lines << QStringLiteral("安装介质：%1").arg(isoText);
    lines << QStringLiteral("网络：%1").arg(networkDisplayText());
    lines << QStringLiteral("显卡：%1").arg(m_videoModel);
    return lines.join(QLatin1Char('\n'));
}

xmlbuilder::DomainSpec WizardController::buildSpec() const
{
    xmlbuilder::DomainSpec spec = xmlbuilder::defaultsFor(m_osFamily);
    spec.name = m_name.trimmed();
    spec.firmware = m_firmware;
    spec.vcpu = m_vcpu;
    spec.memoryMiB = m_memoryMiB;
    spec.diskSizeGiB = m_diskGiB;
    spec.diskFormat = m_diskFormat;
    xmlbuilder::VideoModel video = spec.video;
    parseVideo(m_videoModel, &video);
    spec.video = video;
    spec.network = m_network.isEmpty() ? QStringLiteral("default") : m_network;
    spec.diskPath.clear();
    if (!m_isoLater && !m_isoPath.isEmpty()) {
        const QFileInfo info(m_isoPath);
        spec.isoPath = info.isFile() ? QDir::cleanPath(info.absoluteFilePath()) : m_isoPath;
    }
    return spec;
}

void WizardController::applyOsDefaults()
{
    const xmlbuilder::DomainSpec defaults = xmlbuilder::defaultsFor(m_osFamily);
    m_firmware = defaults.firmware;
    m_vcpu = defaults.vcpu;
    m_memoryMiB = defaults.memoryMiB;
    m_diskGiB = int(defaults.diskSizeGiB);
    m_videoModel = videoLabelFor(defaults.video);
    m_diskFormat = defaults.diskFormat.isEmpty() ? QStringLiteral("qcow2") : defaults.diskFormat;
    refreshLimits();
}

void WizardController::applyDetectedOs(const osidentity::OsOption &detected)
{
    const QString id = findOsIdFor(detected);
    if (id.isEmpty())
        return;
    m_osId = id;
    m_osFamily = detected.family;
    applyOsDefaults();
}

void WizardController::setError(const QString &message)
{
    if (m_errorText == message)
        return;
    m_errorText = message;
    emit errorChanged();
}

void WizardController::setConfigType(const QString &type)
{
    const QString normalized = type == QLatin1String("custom") ? QStringLiteral("custom")
                                                                : QStringLiteral("typical");
    if (m_configType == normalized)
        return;
    m_configType = normalized;
    emit formChanged();
}

void WizardController::setIsoPath(const QString &path)
{
    const QString trimmed = path.trimmed();
    if (m_isoPath == trimmed && !m_isoLater)
        return;
    m_isoPath = trimmed;
    m_isoAccessError.clear();
    m_isoGranting = false;
    if (!trimmed.isEmpty())
        m_isoLater = false;
    const QFileInfo info(m_isoPath);
    if (!trimmed.isEmpty() && info.isFile()
        && info.suffix().compare(QStringLiteral("iso"), Qt::CaseInsensitive) == 0) {
        refreshIsoAccess();
        const osidentity::OsOption detected = osidentity::detectFromIso(m_isoPath);
        m_detectedOsLabel = detected.label;
        applyDetectedOs(detected);
    } else {
        m_isoAccess = isoaccess::AccessInfo();
        m_isoNeedsImport = false;
        m_detectedOsLabel.clear();
    }
    emit formChanged();
}

void WizardController::setIsoLater(bool later)
{
    if (m_isoLater == later)
        return;
    m_isoLater = later;
    m_isoAccessError.clear();
    if (!later && !m_isoPath.isEmpty()) {
        const QFileInfo info(m_isoPath);
        if (info.isFile()
            && info.suffix().compare(QStringLiteral("iso"), Qt::CaseInsensitive) == 0) {
            refreshIsoAccess();
            const osidentity::OsOption detected = osidentity::detectFromIso(m_isoPath);
            m_detectedOsLabel = detected.label;
            applyDetectedOs(detected);
        }
    } else {
        m_isoNeedsImport = false;
    }
    emit formChanged();
}

void WizardController::setOs(const QString &id)
{
    const osidentity::OsOption *option = curatedOption(id);
    if (!option)
        return;
    if (m_osId == option->id)
        return;
    m_osId = option->id;
    m_osFamily = option->family;
    applyOsDefaults();
    emit formChanged();
}

void WizardController::setName(const QString &name)
{
    if (m_name == name)
        return;
    m_name = name;
    emit formChanged();
}

QString WizardController::nameError() const
{
    const QString trimmed = m_name.trimmed();
    if (trimmed.isEmpty())
        return QString();
    const QString problem = xmlbuilder::nameError(trimmed);
    if (!problem.isEmpty())
        return problem;
    if (m_existingNames.contains(trimmed))
        return QStringLiteral("名称已存在，请换一个");
    return QString();
}

void WizardController::setFolder(const QString &folder)
{
    if (m_folder == folder)
        return;
    m_folder = folder;
    emit formChanged();
}

void WizardController::setPoolName(const QString &name)
{
    if (m_poolName == name)
        return;
    m_poolName = name;
    emit formChanged();
}

void WizardController::setDiskFormat(const QString &format)
{
    const QString normalized = format == QLatin1String("raw") ? QStringLiteral("raw")
                                                               : QStringLiteral("qcow2");
    if (m_diskFormat == normalized)
        return;
    m_diskFormat = normalized;
    emit formChanged();
}

void WizardController::setVcpu(int value)
{
    const int clamped = qBound(m_limits.vcpuMin, value, m_limits.vcpuMax);
    if (m_vcpu == clamped)
        return;
    m_vcpu = clamped;
    emit formChanged();
}

void WizardController::setMemoryMiB(int value)
{
    const int clamped = qBound(m_limits.memoryMinMiB, value, m_limits.memoryMaxMiB);
    if (m_memoryMiB == clamped)
        return;
    m_memoryMiB = clamped;
    emit formChanged();
}

void WizardController::setMemoryUnit(const QString &unit)
{
    const QString normalized = (unit.compare(QStringLiteral("GB"), Qt::CaseInsensitive) == 0
                                || unit.compare(QStringLiteral("GiB"), Qt::CaseInsensitive) == 0)
                                   ? QStringLiteral("GB")
                                   : QStringLiteral("MiB");
    if (m_memoryUnit == normalized)
        return;
    m_memoryUnit = normalized;
    emit formChanged();
}

void WizardController::setDiskGiB(int value)
{
    const int clamped = qBound(int(m_limits.diskMinGiB), value, 4096);
    if (m_diskGiB == clamped)
        return;
    m_diskGiB = clamped;
    emit formChanged();
}

void WizardController::setNetwork(const QString &name)
{
    if (!networkKnown(name) || m_network == name)
        return;
    m_network = name;
    emit formChanged();
}

void WizardController::setVideoModel(const QString &model)
{
    if (!isKnownVideo(model) || m_videoModel == model)
        return;
    m_videoModel = model;
    emit formChanged();
}

void WizardController::setStartAfterCreate(bool value)
{
    if (m_startAfterCreate == value)
        return;
    m_startAfterCreate = value;
    emit formChanged();
}

void WizardController::reset()
{
    m_step = 0;
    m_configType = QStringLiteral("typical");
    m_isoPath.clear();
    m_isoLater = false;
    m_isoNeedsImport = false;
    m_isoGranting = false;
    m_isoAccessError.clear();
    m_isoAccess = isoaccess::AccessInfo();
    m_detectedOsLabel.clear();
    m_osId = QStringLiteral("linux-other");
    if (const osidentity::OsOption *option = curatedOption(m_osId)) {
        m_osFamily = option->family;
    } else {
        m_osFamily = xmlbuilder::OsFamily::Linux;
    }
    m_name.clear();
    m_folder.clear();
    m_poolName.clear();
    m_network.clear();
    m_memoryUnit = QStringLiteral("MiB");
    m_startAfterCreate = true;
    m_errorText.clear();
    m_creating = false;
    m_progressVisible = false;
    m_progressPercent = 0;
    m_progressText.clear();
    refreshHostDefaults();
    reloadFolders();
    reloadPools();
    reloadNetworks();
    emit stepChanged();
    emit formChanged();
    emit errorChanged();
    emit creatingChanged();
    emit progressChanged();
}

QString WizardController::validateStep(int index) const
{
    if (index == 5) {
        for (int i = 0; i < 5; ++i) {
            const QString problem = validateStep(i);
            if (!problem.isEmpty())
                return problem;
        }
        return QString();
    }
    if (index == 0) {
        if (m_configType != QLatin1String("typical") && m_configType != QLatin1String("custom"))
            return QStringLiteral("请选择配置类型");
        return QString();
    }
    if (index == 1) {
        if (m_isoLater)
            return QString();
        if (m_isoPath.isEmpty())
            return QStringLiteral("请选择安装 ISO");
        const QFileInfo info(m_isoPath);
        if (!info.isFile()
            || info.suffix().compare(QStringLiteral("iso"), Qt::CaseInsensitive) != 0)
            return QStringLiteral("请选择有效的 ISO 文件");
        if (m_isoNeedsImport)
            return QStringLiteral("QEMU 无法读取该 ISO，请先点击“允许 QEMU 读取此文件”完成授权");
        return QString();
    }
    if (index == 2) {
        if (m_osId.isEmpty())
            return QStringLiteral("请选择客户机操作系统");
        return QString();
    }
    if (index == 3) {
        const QString trimmedName = m_name.trimmed();
        const QString nameProblem = xmlbuilder::nameError(trimmedName);
        if (!nameProblem.isEmpty())
            return nameProblem;
        if (m_existingNames.contains(trimmedName))
            return QStringLiteral("名称已存在，请换一个");
        if (!m_folder.isEmpty() && !m_folders.contains(m_folder))
            return QStringLiteral("所选文件夹不存在");
        if (m_pools.isEmpty())
            return QStringLiteral("请选择存储池");
        bool poolFound = false;
        for (const libvirtdata::PoolInfo &pool : m_snapshot.pools) {
            if (pool.name == m_poolName) {
                poolFound = true;
                break;
            }
        }
        if (!poolFound)
            return QStringLiteral("请选择存储池");
        if (!wizardlogic::hasEnoughSpace(m_diskGiB, poolFreeGiB()))
            return QStringLiteral("所选存储位置空间不足");
        if (m_diskFormat != QLatin1String("qcow2") && m_diskFormat != QLatin1String("raw"))
            return QStringLiteral("磁盘格式不受支持");
        return QString();
    }
    if (index == 4) {
        if (!networkKnown(m_network))
            return QStringLiteral("请选择可用的虚拟网络");
        const xmlbuilder::DomainSpec spec = buildSpec();
        const wizardlogic::Validation validation = wizardlogic::validate(
            spec, m_hostCpus, m_hostMemMiB, poolFreeGiB(), m_existingNames);
        if (!validation.ok())
            return validation.errors.join(QStringLiteral("；"));
        return QString();
    }
    return QString();
}

void WizardController::next()
{
    if (m_creating)
        return;
    if (m_step < 5) {
        const QString problem = validateStep(m_step);
        if (!problem.isEmpty()) {
            setError(problem);
            emit actionRejected(problem);
            return;
        }
        setError(QString());
        ++m_step;
        emit stepChanged();
        emit formChanged();
        return;
    }
    create();
}

void WizardController::back()
{
    if (m_creating || m_step <= 0)
        return;
    --m_step;
    setError(QString());
    emit stepChanged();
    emit formChanged();
}

void WizardController::goStep(int index)
{
    if (m_creating || index < 0 || index > 5 || index == m_step)
        return;
    if (index > m_step) {
        const QString problem = validateStep(m_step);
        if (!problem.isEmpty()) {
            setError(problem);
            emit actionRejected(problem);
            return;
        }
    }
    setError(QString());
    m_step = index;
    emit stepChanged();
    emit formChanged();
}

void WizardController::cancel()
{
    emit actionDispatched(QStringLiteral("cancel"), {});
}

void WizardController::create()
{
    if (m_creating)
        return;
    for (int i = 0; i < 5; ++i) {
        const QString problem = validateStep(i);
        if (!problem.isEmpty()) {
            m_step = i;
            setError(problem);
            emit stepChanged();
            emit formChanged();
            emit actionRejected(problem);
            return;
        }
    }
    if (!m_libvirt) {
        const QString problem = QStringLiteral("libvirt 服务不可用");
        setError(problem);
        emit actionRejected(problem);
        return;
    }

    xmlbuilder::DomainSpec spec = buildSpec();
    libvirtwrite::CreatePlan plan;
    plan.spec = spec;
    plan.poolName = m_poolName;
    plan.volumeName = spec.name + QStringLiteral(".qcow2");
    plan.diskSizeGiB = m_diskGiB;
    plan.importIso = false;   // 采用最小只读 ACL，不自动复制 ISO 到存储池
    plan.start = m_startAfterCreate;

    setError(QString());
    m_creating = true;
    m_progressVisible = true;
    m_progressPercent = 0;
    m_progressText = QStringLiteral("正在创建虚拟机…");
    emit creatingChanged();
    emit progressChanged();
    emit actionDispatched(QStringLiteral("createDomain"),
                          {plan.spec.name, plan.poolName, plan.volumeName, plan.spec.isoPath,
                           plan.importIso, plan.start, m_configType, m_folder});
    m_libvirt->createDomain(plan);
}

void WizardController::onSnapshotReady(const libvirtdata::Snapshot &snapshot)
{
    m_snapshot = snapshot;
    m_existingNames.clear();
    for (const libvirtdata::DomainInfo &domain : snapshot.domains)
        m_existingNames << domain.name;
    reloadPools();
    reloadNetworks();
    emit formChanged();
}

void WizardController::onDomainCreated(bool ok, const QString &message,
                                       const QString &domainName)
{
    if (m_creating) {
        m_creating = false;
        m_progressVisible = false;
        emit creatingChanged();
        emit progressChanged();
    }
    if (!ok) {
        const QString translated = errorl10n::translate(message).message;
        const QString problem = translated.isEmpty() ? QStringLiteral("创建虚拟机失败")
                                                     : translated;
        setError(problem);
        emit actionRejected(problem);
        return;
    }

    if (!m_folder.isEmpty() && !domainName.isEmpty()) {
        vmorg::Store store;
        vmorg::Data data = store.load();
        data.assignments.insert(domainName, m_folder);
        store.save(data);
    }
    // 记录向导选择的客户机系统名，供主页列表/VM 标签摘要显示“客户机系统”（VmController 读取）。
    if (!domainName.isEmpty() && !osLabel().isEmpty()) {
        QSettings settings;
        settings.setValue(QStringLiteral("vmMeta/osName/") + domainName, osLabel());
    }
    m_progressPercent = 100;
    m_progressText = QStringLiteral("已创建：%1").arg(domainName);
    emit progressChanged();
    if (m_shell) {
        // autoOpenViewer：创建成功后自动打开 VM 标签；关闭时只选中该 VM。
        if (!m_config || m_config->autoOpenViewer())
            m_shell->openVmTab(domainName);
        else if (!domainName.isEmpty())
            m_shell->selectDomain(domainName);
    }
    if (m_libvirt)
        m_libvirt->refresh();
    emit created(domainName);
}

void WizardController::onImportProgress(int percent, const QString &message)
{
    if (!m_creating)
        return;
    m_progressVisible = true;
    m_progressPercent = percent;
    m_progressText = message.isEmpty() ? QStringLiteral("正在创建虚拟机…") : message;
    emit progressChanged();
}
