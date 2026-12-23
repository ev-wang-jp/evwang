#ifndef FILETOOLSTAB_H
#define FILETOOLSTAB_H

#include <QWidget>

class QLineEdit;
class QPushButton;
class QComboBox;
class QTableWidget;
class QLabel;
class QStackedWidget;
class QPlainTextEdit;

// 文件批量工具：MD5 校验 / 批量重命名 / 大文件扫描
class FileToolsTab : public QWidget
{
    Q_OBJECT
public:
    explicit FileToolsTab(QWidget *parent = nullptr);
private slots:
    void browse();
    void run();
    void changeMode(int idx);
private:
    void refreshDir();
    void runMd5();
    void runRename();
    void runScan();

    QLineEdit *m_dir = nullptr;
    QPushButton *m_browse = nullptr;
    QComboBox *m_mode = nullptr;
    QStackedWidget *m_stack = nullptr;
    QWidget *m_md5page = nullptr;
    QWidget *m_renamepage = nullptr;
    QWidget *m_scanpage = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_status = nullptr;
    // md5
    QLineEdit *m_md5Filter = nullptr;
    // rename
    QLineEdit *m_find = nullptr;
    QLineEdit *m_rep = nullptr;
    QLineEdit *m_prefix = nullptr;
    QLineEdit *m_start = nullptr;
    // scan
    QLineEdit *m_minSize = nullptr;
    QString m_dirPath;
};

#endif