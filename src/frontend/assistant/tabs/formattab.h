#ifndef FORMATTAB_H
#define FORMATTAB_H

#include <QWidget>

class QPlainTextEdit;
class QComboBox;
class QPushButton;
class QLabel;

// 代码/JSON/XML 格式化
class FormatTab : public QWidget
{
    Q_OBJECT
public:
    explicit FormatTab(QWidget *parent = nullptr);
private slots:
    void run();
    void copyOutput();
private:
    QComboBox *m_op = nullptr;
    QPlainTextEdit *m_input = nullptr;
    QPlainTextEdit *m_output = nullptr;
    QLabel *m_status = nullptr;
};

#endif