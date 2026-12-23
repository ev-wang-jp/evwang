#ifndef LAUNCHERTAB_H
#define LAUNCHERTAB_H

#include <QWidget>

class QListWidget;
class QLineEdit;
class QLabel;
class QPushButton;

// 快捷启动器：收藏常用软件 / 命令，一键启动
class LauncherTab : public QWidget
{
    Q_OBJECT
public:
    explicit LauncherTab(QWidget *parent = nullptr);
private slots:
    void addItem();
    void openSelected();
    void deleteSelected();
    void updateCount();
private:
    void refreshList();
    QString pickExecutable();
private:
    QListWidget *m_list = nullptr;
    QLabel *m_count = nullptr;
};

#endif