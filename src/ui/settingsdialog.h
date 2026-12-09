#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

// M1-⑧ 设置对话框：方案 §2.5 的六个 DConfig 键。
// 用 DDialog 自绘而非 DSettingsDialog：目录列表型选项无法用 settings meta 表达，
// 且 DSettingsDConfigBackend 参数语义未文档化（见 M1-⑧ 影响分析 R1）；读写仍经 AppConfig/DConfig。

#include <DDialog>

DWIDGET_USE_NAMESPACE

class AppConfig;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;

class SettingsDialog : public DDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(AppConfig *config, QWidget *parent = nullptr);

private:
    void chooseIsoDirectory();
    void save();

    AppConfig *m_config = nullptr;
    QLineEdit *m_isoDir = nullptr;
    QPlainTextEdit *m_scanDirs = nullptr;
    QCheckBox *m_autoOpenViewer = nullptr;
    QCheckBox *m_tabbedViewer = nullptr;
    QCheckBox *m_confirmForceOff = nullptr;
    QCheckBox *m_autoResume = nullptr;
    QCheckBox *m_downloadAccelerate = nullptr;
    QLineEdit *m_poolDefault = nullptr;
    QLabel *m_hint = nullptr;
};

#endif // SETTINGSDIALOG_H
