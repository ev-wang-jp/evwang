#include "perfmonitortab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QPainter>
#include <QPainterPath>
#include <QColor>
#include <QTableWidget>
#include <QHeaderView>
#include <QProgressBar>
#include <QFontMetrics>
#include <cmath>
#include "../platform/platforminfo.h"

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
constexpr int kMaxPoints = 180;   // 曲线保留点
constexpr int kIntervalMs = 1000; // 每秒刷新
} // namespace

// ---------------- 自绘曲线 ----------------
PerfCurveWidget::PerfCurveWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(120);
}

void PerfCurveWidget::setColor(const QColor &c) { m_color = c; update(); }

void PerfCurveWidget::addSample(double val)
{
    m_data.append(val);
    if (m_data.size() > kMaxPoints)
        m_data.removeFirst();
    update();
}

void PerfCurveWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor(0x17, 0x1d, 0x24));

    p.setPen(QColor(0x2a, 0x32, 0x3b));
    for (int i = 1; i < 5; ++i) {
        int y = rect().top() + rect().height() * i / 5;
        p.drawLine(rect().left(), y, rect().right(), y);
    }
    p.setPen(QColor(0x8b, 0x95, 0xa1));
    for (int i = 0; i <= 4; i += 2) {
        int y = rect().bottom() - rect().height() * i / 4;
        p.drawText(rect().right() - 34, y - 4, QString::number(i * 25) + "%");
    }

    const int n = m_data.size();
    if (n < 2)
        return;
    const double maxV = 100.0;
    QPainterPath path;
    for (int i = 0; i < n; ++i) {
        double x = rect().left() + (i / double(kMaxPoints - 1)) * rect().width();
        double y = rect().bottom() - (std::min(m_data[i], maxV) / maxV) * rect().height();
        if (i == 0) path.moveTo(x, y);
        else path.lineTo(x, y);
    }
    QPen pen(m_color);
    pen.setWidth(2);
    p.setPen(pen);
    p.drawPath(path);

    QLinearGradient g(0, rect().top(), 0, rect().bottom());
    QColor c = m_color;
    c.setAlpha(70);
    g.setColorAt(0, c);
    c.setAlpha(0);
    g.setColorAt(1, c);
    p.fillPath(path, g);
}

// ---------------- 每逻辑核心使用率采样（Windows） ----------------
QVector<double> PerfMonitorTab::sampleCoreUsage()
{
    QVector<double> result;
#ifdef Q_OS_WIN
    typedef struct {
        LARGE_INTEGER IdleTime;
        LARGE_INTEGER KernelTime;
        LARGE_INTEGER UserTime;
        LARGE_INTEGER DpcTime;
        LARGE_INTEGER InterruptTime;
    } SPI;
    typedef LONG(WINAPI *NtQSI)(int, void *, ULONG, ULONG *);
    HMODULE nt = LoadLibraryW(L"ntdll.dll");
    if (!nt) return result;
    auto NtQuery = (NtQSI)GetProcAddress(nt, "NtQuerySystemInformation");
    if (!NtQuery) { FreeLibrary(nt); return result; }

    ULONG sz = 0;
    NtQuery(8, nullptr, 0, &sz); // SystemProcessorPerformanceInformation = 8
    if (sz == 0) { FreeLibrary(nt); return result; }

    SYSTEM_INFO si = {};
    GetSystemInfo(&si);
    const int cores = static_cast<int>(si.dwNumberOfProcessors);
    if (cores <= 0) { FreeLibrary(nt); return result; }

    ULONG stride = sz / static_cast<ULONG>(cores);
    if (stride < sizeof(SPI)) stride = sizeof(SPI);

    const ULONG bufLen = stride * static_cast<ULONG>(cores);
    QByteArray ba(static_cast<int>(bufLen), 0);
    QByteArray bb(static_cast<int>(bufLen), 0);
    ULONG len = 0;
    if (NtQuery(8, ba.data(), bufLen, &len) < 0) { FreeLibrary(nt); return result; }
    Sleep(180);
    if (NtQuery(8, bb.data(), bufLen, &len) < 0) { FreeLibrary(nt); return result; }
    FreeLibrary(nt);

    result.reserve(cores);
    for (int i = 0; i < cores; ++i) {
        SPI sa, sb;
        memcpy(&sa, ba.constData() + static_cast<qint64>(i) * stride, sizeof(SPI));
        memcpy(&sb, bb.constData() + static_cast<qint64>(i) * stride, sizeof(SPI));
        quint64 dtIdle   = (quint64)(sb.IdleTime.QuadPart   - sa.IdleTime.QuadPart);
        quint64 dtKernel = (quint64)(sb.KernelTime.QuadPart - sa.KernelTime.QuadPart);
        quint64 dtUser   = (quint64)(sb.UserTime.QuadPart   - sa.UserTime.QuadPart);
        quint64 active   = (dtKernel + dtUser > dtIdle) ? (dtKernel + dtUser - dtIdle) : 0;
        quint64 total    = dtKernel + dtUser;
        double pct = total > 0 ? 100.0 * active / total : 0.0;
        result.append(qBound(0.0, pct, 100.0));
    }
#endif
    return result;
}

void PerfMonitorTab::updateCoreTable(const QVector<double> &usages)
{
    const int n = usages.size();
    m_coreTable->setRowCount(n);
    m_coreTable->setColumnCount(2);
    m_coreTable->setHorizontalHeaderLabels({QStringLiteral("核心"), QStringLiteral("使用率")});
    for (int i = 0; i < n; ++i) {
        const double pct = usages[i];
        m_coreTable->setItem(i, 0, new QTableWidgetItem(QStringLiteral("核心 %1").arg(i)));

        auto *bar = new QProgressBar;
        bar->setRange(0, 100);
        bar->setValue(int(pct));
        bar->setTextVisible(false);
        const QString chunkColor = (pct >= 80) ? QStringLiteral("#e74c3c")
                                               : (pct >= 50) ? QStringLiteral("#e67e22")
                                                             : (pct >= 20) ? QStringLiteral("#2ecc71")
                                                                           : QStringLiteral("#3498db");
        bar->setStyleSheet(
            QStringLiteral("QProgressBar{border:none;border-radius:4px;background:#232b34;}"
                          "QProgressBar::chunk{background:%1;border-radius:4px;}")
                .arg(chunkColor));
        bar->setToolTip(QStringLiteral("%1%").arg(pct, 0, 'f', 1));
        m_coreTable->setCellWidget(i, 1, bar);
    }
    m_coreTable->resizeColumnsToContents();
}

// ---------------- 监控面板 ----------------
PerfMonitorTab::PerfMonitorTab(PlatformInfo *platform, QWidget *parent)
    : QWidget(parent)
    , m_platform(platform)
    , m_timer(new QTimer(this))
{
    m_timer->setInterval(kIntervalMs);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("性能监控"));
    QFont f = title->font();
    f.setPointSizeF(14);
    f.setBold(true);
    title->setFont(f);
    root->addWidget(title);

    auto *bar = new QHBoxLayout;
    auto *startB = new QPushButton(QStringLiteral("启动监控"));
    auto *stopB = new QPushButton(QStringLiteral("停止"));
    for (auto *b : {startB, stopB}) {
        b->setStyleSheet(
            "QPushButton{background:#2f3946;color:#dfe6ee;border:none;border-radius:6px;"
            "padding:8px 16px;}"
            "QPushButton:hover{background:#3a4652;}");
        b->setCursor(Qt::PointingHandCursor);
    }
    bar->addWidget(startB);
    bar->addWidget(stopB);
    bar->addStretch(1);
    root->addLayout(bar);

    // CPU 曲线
    auto *cpuPane = new QVBoxLayout;
    m_cpuVal = new QLabel(QStringLiteral("CPU 总使用率: -- %"));
    m_cpuVal->setStyleSheet("color:#dfe6ee;font-weight:bold;font-size:15px;");
    cpuPane->addWidget(m_cpuVal);
    m_cpuCurve = new PerfCurveWidget;
    m_cpuCurve->setColor(QColor(0x4a, 0x9e, 0xff));
    cpuPane->addWidget(m_cpuCurve, 1);
    root->addLayout(cpuPane);

    // 每核心进度条
    auto *coreHint = new QLabel(QStringLiteral("每逻辑核心使用率"));
    coreHint->setStyleSheet("color:#8b95a1;font-weight:bold;");
    root->addWidget(coreHint);
    m_coreTable = new QTableWidget;
    m_coreTable->verticalHeader()->setVisible(false);
    m_coreTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_coreTable->horizontalHeader()->setStretchLastSection(true);
    m_coreTable->setMaximumHeight(220);
    root->addWidget(m_coreTable);

    // 内存曲线
    auto *memPane = new QVBoxLayout;
    m_memVal = new QLabel(QStringLiteral("内存使用率: -- %"));
    m_memVal->setStyleSheet("color:#dfe6ee;font-weight:bold;font-size:15px;");
    memPane->addWidget(m_memVal);
    m_memCurve = new PerfCurveWidget;
    m_memCurve->setColor(QColor(0x58, 0xc4, 0x9a));
    memPane->addWidget(m_memCurve, 1);
    root->addLayout(memPane);

    m_memDetail = new QLabel;
    m_memDetail->setStyleSheet("color:#8b95a1;");
    m_memDetail->setWordWrap(true);
    root->addWidget(m_memDetail);

    connect(startB, &QPushButton::clicked, this, [this]{ setRunning(true); });
    connect(stopB, &QPushButton::clicked, this, [this]{ setRunning(false); });
    connect(m_timer, &QTimer::timeout, this, &PerfMonitorTab::tick);

    setRunning(false);
}

PerfMonitorTab::~PerfMonitorTab()
{
    m_timer->stop();
}

void PerfMonitorTab::setRunning(bool on)
{
    if (on) {
        m_timer->start();
        tick();
    } else {
        m_timer->stop();
    }
}

void PerfMonitorTab::tick()
{
    if (!m_platform)
        return;

    const SystemInfo info = m_platform->getSystemInfo();

    // 每核心使用率
    QVector<double> cores = sampleCoreUsage();
    if (!cores.isEmpty()) {
        updateCoreTable(cores);
        // 总 CPU = 每核心平均
        double sum = 0.0;
        for (double v : cores) sum += v;
        const double cpuPct = sum / cores.size();
        m_cpuVal->setText(QStringLiteral("CPU 总使用率: %1 %  (%2 逻辑核心)")
                              .arg(cpuPct, 0, 'f', 1).arg(cores.size()));
        m_cpuCurve->addSample(cpuPct);
    }

    // 内存
    double memPct = 0.0;
    if (info.totalMemoryBytes > 0) {
        const qint64 used = info.totalMemoryBytes - info.freeMemoryBytes;
        memPct = used * 100.0 / double(info.totalMemoryBytes);
    }
    m_memVal->setText(QStringLiteral("内存使用率: %1 %").arg(memPct, 0, 'f', 1));
    m_memCurve->addSample(memPct);

    auto fmt = [](qint64 b) {
        if (b >= 1024LL * 1024 * 1024) return QString::number(b / 1073741824.0, 'f', 2) + " GB";
        return QString::number(b / 1048576.0, 'f', 1) + " MB";
    };
    m_memDetail->setText(
        QStringLiteral("已用: %1   可用: %2   总计: %3\n虚拟内存: %4 / %5   页面文件: %6 / %7")
            .arg(fmt(info.totalMemoryBytes - info.freeMemoryBytes))
            .arg(fmt(info.freeMemoryBytes))
            .arg(fmt(info.totalMemoryBytes))
            .arg(fmt(info.freeVirtualBytes)).arg(fmt(info.totalVirtualBytes))
            .arg(fmt(info.pageFileFree)).arg(fmt(info.pageFileTotal)));
}