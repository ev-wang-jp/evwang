#ifndef TEXTTOOLSTAB_H
#define TEXTTOOLSTAB_H

#include <QWidget>

class QPlainTextEdit;
class QComboBox;
class QSpinBox;
class QPushButton;
class QLabel;

// 文本行处理工具：去重/排序/大小写/截取/统计等
class TextToolsTab : public QWidget
{
    Q_OBJECT
public:
    explicit TextToolsTab(QWidget *parent = nullptr);
private slots:
    void process();
private:
    QPlainTextEdit *m_input = nullptr;
    QPlainTextEdit *m_output = nullptr;
    QComboBox *m_op = nullptr;
    QComboBox *m_encodeNewline = nullptr;
    QSpinBox *m_param = nullptr;
    QPushButton *m_go = nullptr;
    QLabel *m_status = nullptr;
};

#endif