#ifndef SCREENMANAGERTAB_H
#define SCREENMANAGERTAB_H

#include <QWidget>

class QListWidget;
class QLabel;
class QLineEdit;

// 截图管家：缩略图网格浏览图片/截图，双击打开、删除、复制路径
class ScreenManagerTab : public QWidget
{
    Q_OBJECT
public:
    explicit ScreenManagerTab(QWidget *parent = nullptr);
private slots:
    void browse();
    void refresh();
    void onItemDoubleClicked();
    void deleteSelected();
    void copyPath();
    void openSelected();
private:
    void loadDir(const QString &dir);
private:
    QListWidget *m_grid = nullptr;
    QLabel *m_status = nullptr;
    QLineEdit *m_dirEdit = nullptr;
    QString m_dir;
};

#endif