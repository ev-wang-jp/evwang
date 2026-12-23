#ifndef CONVTAB_H
#define CONVTAB_H

#include <QWidget>

class QComboBox;
class QLineEdit;
class QLabel;
class QTableWidget;

// 单位换算：存储/带宽/温度/长度/时间
class ConvTab : public QWidget
{
    Q_OBJECT
public:
    explicit ConvTab(QWidget *parent = nullptr);
private slots:
    void convert();
private:
    void rebuildUnits(int cat);
    static double toCelsius(double v, int idx);
    static double fromCelsius(double c, int idx);
    QComboBox *m_cat = nullptr;
    QComboBox *m_from = nullptr;
    QComboBox *m_to = nullptr;
    QLineEdit *m_value = nullptr;
    QLabel *m_result = nullptr;
};

#endif