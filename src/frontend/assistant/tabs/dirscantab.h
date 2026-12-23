#ifndef DIRSCANTAB_H
#define DIRSCANTAB_H

#include <QWidget>

class QLineEdit;
class QLabel;
class QPushButton;
class QTableWidget;
class QDirIterator;

// 目录占用分析：递归统计子目录大小，找出大文件
class DirScanTab : public QWidget
{
    Q_OBJECT
public:
    explicit DirScanTab(QWidget *parent = nullptr);
private slots:
    void browse();
    void scan();
private:
    QLineEdit *m_path = nullptr;
    QLabel *m_status = nullptr;
    QTableWidget *m_dirs = nullptr;
    QTableWidget *m_files = nullptr;
};

#endif