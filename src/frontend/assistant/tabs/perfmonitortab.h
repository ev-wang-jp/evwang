#ifndef PERFMONITORTAB_H
#define PERFMONITORTAB_H

#include <QWidget>
#include <QVector>

class QLabel;
class QPushButton;
class QTimer;
class QTableWidget;
class PlatformInfo;

// 自绘实时性能曲线
class PerfCurveWidget : public QWidget
{
    Q_OBJECT
public:
    explicit PerfCurveWidget(QWidget *parent = nullptr);
    void addSample(double val);
    void setColor(const QColor &c);
protected:
    void paintEvent(QPaintEvent *e) override;
private:
    QVector<double> m_data;
    QColor m_color = QColor(0x4a, 0x9e, 0xff);
};

// 系统性能监控：CPU / 内存实时曲线 + 每逻辑核心使用率进度条
class PerfMonitorTab : public QWidget
{
    Q_OBJECT
public:
    explicit PerfMonitorTab(PlatformInfo *platform = nullptr, QWidget *parent = nullptr);
    ~PerfMonitorTab() override;
private slots:
    void tick();
    void setRunning(bool on);
private:
    QVector<double> sampleCoreUsage();
    void updateCoreTable(const QVector<double> &usages);
private:
    PlatformInfo *m_platform = nullptr;
    QTimer *m_timer = nullptr;
    PerfCurveWidget *m_cpuCurve = nullptr;
    PerfCurveWidget *m_memCurve = nullptr;
    QLabel *m_cpuVal = nullptr;
    QLabel *m_memVal = nullptr;
    QLabel *m_memDetail = nullptr;
    QTableWidget *m_coreTable = nullptr;
};

#endif