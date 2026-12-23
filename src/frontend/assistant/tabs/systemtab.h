#ifndef SYSTEMTAB_H
#define SYSTEMTAB_H

#include <QWidget>
#include <QLabel>
#include <QTableWidget>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QTimer>
#include <QVector>

class PieChart;
class PlatformInfo;

// 自绘多核心使用率折线图：X 轴为时间采样点，每条逻辑核心一条曲线（Y 轴 0~100%）
class CoreLineChart : public QWidget
{
    Q_OBJECT
public:
    explicit CoreLineChart(QWidget *parent = nullptr);
    void clearSamples(int coreCount);                 // 重置并指定核心数
    void appendSamples(const QList<double> &usages);  // 追加一份时间采样
    int coreCount() const { return m_coreCount; }     // 当前核心数
protected:
    void paintEvent(QPaintEvent *event) override;
    QSize sizeHint() const override { return QSize(360, 200); }
private:
    int m_coreCount = 0;
    QVector<QVector<double>> m_history; // 每核一段历史
    QColor coreColor(int index) const;
};

class SystemTab : public QWidget
{
    Q_OBJECT

public:
    explicit SystemTab(PlatformInfo *platform, QWidget *parent = nullptr);
    ~SystemTab() override;
    void refreshSystemInfo();

private:
    void setupUI();
    QString formatBytes(qint64 bytes);
    QLabel *addRow(QVBoxLayout *layout, const QString &title);
    void updateWindowsInfo();
    void updateCoreUsage();
    QList<double> sampleCoreUsage();

private slots:
    void onCoreTick();
    void setCoreMonitor(bool on);
    void exportSystemReport();

private:
    PlatformInfo *m_platform;

    QTabWidget *m_tabWidget;
    QPushButton *m_refreshBtn;

    // 概览
    QLabel *m_ovOsName, *m_ovOsVer, *m_ovOsArch, *m_ovHost;
    QLabel *m_ovCpuModel, *m_ovCpuCores, *m_ovMem;
    QLabel *m_ovUptime, *m_ovBoot;
    QLabel *m_winEdition = nullptr, *m_winBuild = nullptr, *m_winTestMode = nullptr;
    PieChart *m_memPieChart = nullptr;
    PieChart *m_diskPieChart = nullptr;

    // 主板 / BIOS（概览内）
    QLabel *m_mbManu, *m_mbProduct;
    QLabel *m_biosVendor, *m_biosVer, *m_biosDate;

    // CPU
    QLabel *m_cpuModel, *m_cpuVendor, *m_cpuSocket;
    QLabel *m_cpuPcores, *m_cpuLcores, *m_cpuFreq, *m_cpuMaxFreq;
    QLabel *m_cpuTotalLabel = nullptr;   // CPU 总使用率
    CoreLineChart *m_coreChart = nullptr; // 每逻辑核心折线图
    QPushButton *m_coreStartBtn = nullptr; // 启动/停止实时监控
    QTimer *m_coreTimer = nullptr;

    // 存储（内存 + 磁盘）
    QLabel *m_memTotal, *m_memFree, *m_memUsed;
    QLabel *m_memVirtTotal, *m_memVirtFree;
    QLabel *m_memPageTotal, *m_memPageFree;
    QTableWidget *m_diskTable;

    // 卡槽（显卡 + 网卡）
    QTableWidget *m_gpuTable;
    QTableWidget *m_netTable;

    // CPU 采样基线（累计差值法，避免短窗口干扰导致虚高 100%）
    QVector<QVector<quint64>> m_prevCpuCounters; // 每核 {idle, kernel, user}
    bool m_hasPrevCpu = false;
};

#endif // SYSTEMTAB_H