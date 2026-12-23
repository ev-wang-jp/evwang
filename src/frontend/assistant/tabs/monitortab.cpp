#include "monitortab.h"
#include "platform/platforminfo.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QPainter>
#include <QPen>
#include <QPainterPath>
#include <algorithm>

// ===================================================================
ChartWidget::ChartWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(180);
    setStyleSheet("background:#101418;");
}

void ChartWidget::addPoint(double cpu, double mem)
{
    m_cpu.append(cpu);
    m_mem.append(mem);
    if (m_cpu.size() > m_capacity) { m_cpu.removeFirst(); m_mem.removeFirst(); }
    update();
}

void ChartWidget::clearPoints()
{
    m_cpu.clear();
    m_mem.clear();
    update();
}

void ChartWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRectF r = rect();
    p.setRenderHint(QPainter::Antialiasing);
    // 网格线 + 刻度
    p.setPen(QColor(0x2a, 0x30, 0x3a));
    for (int i = 0; i < 5; ++i) {
        int y = (int)(r.top() + r.height() * i / 4.0);
        p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    }
    // 网格左侧百分比标注
    p.setPen(QColor(0x88, 0x92, 0xa0));
    for (int i = 0; i < 5; ++i) {
        int val = 100 - i * 25;
        p.drawText(QRectF(r.left(), r.top() + r.height() * i / 4.0 - 8, 34, 16),
                   Qt::AlignLeft | Qt::AlignVCenter, QString::number(val));
    }
    // 绘图区域(留出左标尺)
    QRectF plot = rect().adjusted(40, 2, -2, -2);
    auto drawSeries = [&](const QVector<double> &data, const QColor &c) {
        if (data.isEmpty()) return;
        QPainterPath path;
        double step = plot.width() / (double)m_capacity;
        for (int i = 0; i < data.size(); ++i) {
            double v = std::clamp(data[i], 0.0, 100.0);
            double x = plot.right() - (data.size() - 1 - i) * step;
            double y = plot.bottom() - plot.height() * v / 100.0;
            if (i == 0) path.moveTo(x, y); else path.lineTo(x, y);
        }
        p.setPen(QPen(c, 2));
        p.drawPath(path);
    };
    drawSeries(m_cpu, QColor(0x4a, 0xc0, 0x6a));   // CPU 绿
    drawSeries(m_mem, QColor(0x4a, 0x9e, 0xff));   // 内存蓝
    // 图例
    p.setPen(QColor(0x4a, 0xc0, 0x6a));
    p.drawText(r.adjusted(40, 4, 0, 0), Qt::AlignLeft | Qt::AlignTop, "■ CPU");
    p.setPen(QColor(0x4a, 0x9e, 0xff));
    p.drawText(r.adjusted(100, 4, 0, 0), Qt::AlignLeft | Qt::AlignTop, "■ 内存");
}

// ===================================================================
MonitorTab::MonitorTab(PlatformInfo *platform, QWidget *parent)
    : QWidget(parent), m_platform(platform)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    auto *bar = new QHBoxLayout();
    auto *start = new QPushButton("开始监控");
    auto *stop = new QPushButton("暂停");
    bar->addWidget(start);
    bar->addWidget(stop);
    bar->addStretch();
    root->addLayout(bar);

    m_chart = new ChartWidget();
    root->addWidget(m_chart, 1);

    m_info = new QLabel();
    m_info->setStyleSheet("font-family:Consolas;font-size:13px;color:#d6d6d6;");
    root->addWidget(m_info);

    m_top = new QLabel();
    m_top->setStyleSheet("font-family:Consolas;font-size:12px;color:#b0b8c4;");
    m_top->setWordWrap(true);
    root->addWidget(m_top);

    connect(start, &QPushButton::clicked, this, [this]{ m_timer.start(1000); });
    connect(stop, &QPushButton::clicked, this, [this]{ m_timer.stop(); });
    connect(&m_timer, &QTimer::timeout, this, &MonitorTab::sample);
}

MonitorTab::~MonitorTab()
{
    m_timer.stop();
}

void MonitorTab::sample()
{
    if (!m_platform) return;
    // CPU：系统空闲进程占比 -> 使用率 = 100 - idle
    QList<ProcessCpuInfo> procs = m_platform->getProcessCpuUsage();
    double cpu = 0.0;
    bool haveIdle = false;
    for (const ProcessCpuInfo &pi : procs)
        if (pi.name.contains("Idle", Qt::CaseInsensitive)) { cpu = 100.0 - pi.cpuPercent; haveIdle = true; break; }
    if (!haveIdle) { // 兜底：取全部进程和
        double sum = 0; for (const ProcessCpuInfo &pi : procs) sum += pi.cpuPercent;
        cpu = std::min(100.0, sum);
    }
    if (cpu < 0) cpu = 0;

    // 内存
    SystemInfo si = m_platform->getSystemInfo();
    double mem = 0.0;
    if (si.totalMemoryBytes > 0)
        mem = 100.0 * (si.totalMemoryBytes - si.freeMemoryBytes) / si.totalMemoryBytes;

    m_chart->addPoint(cpu, mem);
    m_info->setText(QString("CPU: %1 %   内存: %2 %   (总 %3 MB)")
                    .arg(cpu, 0, 'f', 1)
                    .arg(mem, 0, 'f', 1)
                    .arg(si.totalMemoryBytes / 1048576));

    // 白 top5
    QStringList lines;
    int shown = 0;
    for (const ProcessCpuInfo &pi : procs) {
        if (pi.name.isEmpty() || pi.name.contains("Idle")) continue;
        lines << QString("%1%  %2 (PID %3)").arg(pi.cpuPercent, 0, 'f', 1).arg(pi.name).arg(pi.pid);
        if (++shown >= 5) break;
    }
    m_top->setText("进程 TOP5:  " + lines.join("    |    "));
}