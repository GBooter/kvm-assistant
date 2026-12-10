#ifndef STORAGEPAGE_H
#define STORAGEPAGE_H

// M3a-D1 存储池管理（方案 §2.4.3）：池列表、卷浏览、引用检查、新建目录池、删除阻止。
// 所有写操作转交 LibvirtService，UI 不直接调用 libvirt。

#include "base/libvirttypes.h"

#include <QVector>
#include <QWidget>

class LibvirtService;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

class StoragePage : public QWidget
{
    Q_OBJECT

public:
    explicit StoragePage(LibvirtService *service, QWidget *parent = nullptr);

public slots:
    void setPools(const QVector<libvirtdata::PoolDetail> &pools);
    void showResult(bool ok, const QString &message);
    void showReadError(const QString &target, const QString &message);

signals:
    void refreshRequested();

private slots:
    void createPool();
    void deleteSelectedPool();
    void updateSelection();
    void applyPoolView();     // B5：搜索/排序/收藏过滤后重建左侧列表
    void toggleFavorite();    // B5：收藏/取消收藏选中池

private:
    void updateActions();
    int selectedRow() const;
    const libvirtdata::PoolDetail *selectedPool() const;
    QStringList favoritePools() const;
    void setFavoritePools(const QStringList &names);

    LibvirtService *m_service = nullptr;
    QVector<libvirtdata::PoolDetail> m_pools;
    QLabel *m_status = nullptr;
    QLineEdit *m_search = nullptr;            // B5 池搜索
    QComboBox *m_sortCombo = nullptr;         // B5 排序：名称/可用容量
    QTableWidget *m_table = nullptr;          // 左侧池列表
    QTableWidget *m_volumesTable = nullptr;   // 右侧卷详情表格
    QLabel *m_usageSummary = nullptr;         // 选中池容量摘要
    QPushButton *m_deleteButton = nullptr;
    QPushButton *m_favoriteButton = nullptr;  // B5 收藏切换
    QString m_selectedPoolName;               // 视图重排后保持选中（按名称，不按行号）
};

#endif // STORAGEPAGE_H
