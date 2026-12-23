#ifndef REGEXPTAB_H
#define REGEXPTAB_H

#include <QWidget>

class QLineEdit;
class QPlainTextEdit;
class QTextEdit;
class QCheckBox;
class QTableWidget;
class QLabel;
class QComboBox;

// 正则表达式测试器：实时高亮 + 捕获分组
class RegexpTab : public QWidget
{
    Q_OBJECT
public:
    explicit RegexpTab(QWidget *parent = nullptr);
private slots:
    void evaluate();
    void copyMatch();
private:
    QComboBox *m_preset = nullptr;
    QLineEdit *m_pattern = nullptr;
    QPlainTextEdit *m_input = nullptr;
    QTextEdit *m_output = nullptr;
    QCheckBox *m_caseSensitive = nullptr;
    QCheckBox *m_multiline = nullptr;
    QTableWidget *m_groups = nullptr;
    QLabel *m_status = nullptr;
};

#endif