#ifndef MONITORTAB_H
#define MONITORTAB_H

#include <QWidget>
#include <QTimer>
#include <QVector>

class QLabel;
class PlatformInfo;

// 自绘 CPU / 内存 实时曲线（无外部图表库依赖）
class ChartWidget : public QWidget
{
    Q_OBJECT
public:
    explicit ChartWidget(QWidget *parent = nullptr);
    void addPoint(double cpu, double mem);
    void clearPoints();
protected:
    void paintEvent(QPaintEvent *e) override;
private:
    QVector<double> m_cpu;
    QVector<double> m_mem;
    const int m_capacity = 180; // 保存最近 180 秒
};

class MonitorTab : public QWidget
{
    Q_OBJECT
public:
    explicit MonitorTab(PlatformInfo *platform, QWidget *parent = nullptr);
    ~MonitorTab() override;
private slots:
    void sample();
private:
    PlatformInfo *m_platform;
    ChartWidget *m_chart = nullptr;
    QLabel *m_info = nullptr;
    QLabel *m_top = nullptr;
    QTimer m_timer;
    qint64 m_lastMemTotal = 0;
    qint64 m_lastMemFree = 0;
};

#endif