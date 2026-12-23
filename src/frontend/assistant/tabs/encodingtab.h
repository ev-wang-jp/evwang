#ifndef ENCODINGTAB_H
#define ENCODINGTAB_H

#include <QWidget>

class QPlainTextEdit;
class QComboBox;
class QPushButton;
class QLabel;

// 编码转换：UUID / Hash / Base64 / URL / Hex 等
class EncodingTab : public QWidget
{
    Q_OBJECT
public:
    explicit EncodingTab(QWidget *parent = nullptr);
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