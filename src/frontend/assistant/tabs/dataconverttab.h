#ifndef DATACONVER_TAB_H
#define DATACONVER_TAB_H

#include <QWidget>

class QPlainTextEdit;
class QLabel;
class QComboBox;

// 数据互转：JSON ⇄ XML ⇄ CSV 的可视化转换
class DataConvertTab : public QWidget
{
    Q_OBJECT
public:
    explicit DataConvertTab(QWidget *parent = nullptr);
private slots:
    void convert();
    void swapSides();
private:
    QPlainTextEdit *m_in = nullptr;
    QPlainTextEdit *m_out = nullptr;
    QComboBox *m_from = nullptr;
    QComboBox *m_to = nullptr;
    QLabel *m_status = nullptr;
};

#endif