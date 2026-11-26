#ifndef CREATEWIZARD_H
#define CREATEWIZARD_H

// M2-C6~C12：4 步创建向导。
// 第 1 步名称/ISO（含拖拽与静默导入判定）→ 第 2 步 OS → 第 3 步资源/存储 → 第 4 步摘要/创建。

#include "base/libvirttypes.h"
#include "base/xmlbuilder.h"

#include <QDialog>

class LibvirtService;
class AppConfig;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressDialog;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QWidget;

class CreateWizard : public QDialog
{
    Q_OBJECT

public:
    explicit CreateWizard(LibvirtService *service, const QStringList &existingNames,
                          QWidget *parent = nullptr);

    // 为空时使用主目录与 default 池（旧行为）。
    void setAppConfig(AppConfig *config) { m_appConfig = config; }

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private slots:
    void nextStep();
    void previousStep();
    void chooseIso();
    void chooseExtraIso();
    void chooseCustomDir();
    void onOsChanged();
    void onSnapshot(const libvirtdata::Snapshot &snapshot);
    void onDomainCreated(bool ok, const QString &message, const QString &domainName);
    void onImportProgress(int percent, const QString &message);

private:
    QWidget *buildMediaPage();
    QWidget *buildOsPage();
    QWidget *buildResourcesPage();
    QWidget *buildSummaryPage();

    void setIso(const QString &path);
    void setExtraIso(const QString &path);
    void updateStep();
    bool validateStep();
    void applyOsDefaults();
    void updatePoolInfo();
    void updateSummary();
    void startCreate();
    QString selectedPoolName() const;
    qint64 selectedPoolFreeGiB() const;
    bool customStorage() const;

    LibvirtService *m_service = nullptr;
    AppConfig *m_appConfig = nullptr;
    QStringList m_existingNames;
    xmlbuilder::DomainSpec m_spec;
    QString m_isoPath;
    QString m_extraIsoPath;
    bool m_importIso = false;
    QVector<libvirtdata::PoolInfo> m_pools;
    int m_step = 0;
    int m_hostCpus = 1;
    qint64 m_hostMemMiB = 2048;

    QLabel *m_stepLabel = nullptr;
    QStackedWidget *m_stack = nullptr;
    QPushButton *m_back = nullptr;
    QPushButton *m_next = nullptr;
    QPushButton *m_cancel = nullptr;

    QLineEdit *m_nameEdit = nullptr;
    QLabel *m_isoLabel = nullptr;
    QLabel *m_isoHint = nullptr;

    QComboBox *m_osCombo = nullptr;
    QLabel *m_detectLabel = nullptr;

    QLabel *m_hostLabel = nullptr;
    QSpinBox *m_vcpuSpin = nullptr;
    QSpinBox *m_memSpin = nullptr;
    QSpinBox *m_diskSpin = nullptr;
    QComboBox *m_poolCombo = nullptr;
    QLabel *m_poolInfo = nullptr;
    QCheckBox *m_customCheck = nullptr;
    QLineEdit *m_customPath = nullptr;
    QLineEdit *m_customPoolName = nullptr;
    QPushButton *m_customDirButton = nullptr;
    QLabel *m_errorLabel = nullptr;

    QLabel *m_summary = nullptr;
    QComboBox *m_videoCombo = nullptr;
    QCheckBox *m_autoStart = nullptr;
    QWidget *m_extraIsoRow = nullptr;
    QLineEdit *m_extraIsoEdit = nullptr;
    QLabel *m_createError = nullptr;

    QProgressDialog *m_progress = nullptr;
    bool m_creating = false;
};

#endif // CREATEWIZARD_H
