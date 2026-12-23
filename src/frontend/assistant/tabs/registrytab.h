#ifndef REGISTRYTAB_H
#define REGISTRYTAB_H

#include <QWidget>

class QTreeWidget;
class QTreeWidgetItem;
class QTableWidget;
class QLabel;

// 注册表浏览子 tab：完整浏览 Windows 注册表（五大根键）。
// 左侧为注册表键树（按需懒加载子键），右侧显示当前键下的值（名称/类型/数据）。
class RegistryTab : public QWidget
{
    Q_OBJECT
public:
    explicit RegistryTab(QWidget *parent = nullptr);

private slots:
    void onItemExpanded(QTreeWidgetItem *item);
    void onCurrentItemChanged(QTreeWidgetItem *current, QTreeWidgetItem *previous);

private:
    void buildHiveRoots();
    void loadSubkeys(QTreeWidgetItem *item);
    void showValues(const QString &keyPath);

    QTreeWidget *m_tree = nullptr;
    QTableWidget *m_values = nullptr;
    QLabel *m_pathLabel = nullptr;
};

#endif // REGISTRYTAB_H