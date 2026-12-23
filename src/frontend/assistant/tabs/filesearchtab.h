#ifndef FILESEARCHTAB_H
#define FILESEARCHTAB_H

#include <QWidget>

class QLineEdit;
class QLabel;
class QPushButton;
class QTableWidget;
class QCheckBox;
class QComboBox;

// 文件 / 全文搜索：递归扫描目录，按文件名匹配或文件内容关键字匹配
class FileSearchTab : public QWidget
{
    Q_OBJECT
public:
    explicit FileSearchTab(QWidget *parent = nullptr);
private slots:
    void browse();
    void search();
    void openSelected();
private:
    QLineEdit *m_path = nullptr;
    QLineEdit *m_name = nullptr;
    QLineEdit *m_content = nullptr;
    QCheckBox *m_nameMatch = nullptr;
    QCheckBox *m_contentMatch = nullptr;
    QComboBox *m_ext = nullptr;
    QLabel *m_status = nullptr;
    QTableWidget *m_result = nullptr;
};

#endif