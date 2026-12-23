#include "systemtab.h"
#include "platform/platforminfo.h"
#include "piechart.h"
#include "processtab.h"
#include "registrytab.h"
#include "servicetab.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QColor>
#include <QDateTime>
#include <QSettings>
#include <QApplication>
#include <QClipboard>
#include <QByteArray>
#include <QPainter>
#include <QPainterPath>
#include <QFont>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>
#include <QMessageBox>
#include <QDir>
#include <cmath>
#include <cstring>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

SystemTab::SystemTab(PlatformInfo *platform, QWidget *parent)
    : QWidget(parent)
    , m_platform(platform)
{
    m_coreTimer = new QTimer(this);
    m_coreTimer->setInterval(1000); // 每秒采样一次
    connect(m_coreTimer, &QTimer::timeout, this, &SystemTab::onCoreTick);

    setupUI();
}

SystemTab::~SystemTab()
{
    if (m_coreTimer)
        m_coreTimer->stop();
}

// ---------------- 多核心折线图 ----------------
namespace {
constexpr int kCoreMaxPoints = 180; // 折线保留采样点数
} // namespace

CoreLineChart::CoreLineChart(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(140);
}

QColor CoreLineChart::coreColor(int index) const
{
    if (m_coreCount <= 1)
        return QColor(0x4a, 0x9e, 0xff);
    // 按核心序号在色环上均匀取色，便于区分
    return QColor::fromHsvF(double(index) / m_coreCount, 0.72, 0.72);
}

void CoreLineChart::clearSamples(int coreCount)
{
    m_coreCount = qMax(coreCount, 0);
    m_history.clear();
    m_history.resize(m_coreCount);
    update();
}

void CoreLineChart::appendSamples(const QList<double> &usages)
{
    if (m_coreCount <= 0)
        return;
    const int n = qMin(usages.size(), m_coreCount);
    for (int i = 0; i < m_coreCount; ++i) {
        const double v = (i < n) ? qBound(0.0, usages.at(i), 100.0) : 0.0;
        m_history[i].append(v);
        if (m_history[i].size() > kCoreMaxPoints)
            m_history[i].removeFirst();
    }
    update();
}

void CoreLineChart::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor(0x17, 0x1d, 0x24));

    // 网格与 Y 轴刻度(0/25/50/75/100%)
    p.setPen(QColor(0x2a, 0x32, 0x3b));
    for (int i = 0; i <= 4; ++i) {
        const int y = rect().top() + rect().height() * i / 4;
        p.drawLine(rect().left(), y, rect().right(), y);
    }
    p.setPen(QColor(0x8b, 0x95, 0xa1));
    for (int i = 0; i <= 4; ++i) {
        const int y = rect().bottom() - rect().height() * i / 4;
        p.drawText(rect().right() - 40, y - 3, QString::number(i * 25) + "%");
    }

    // 没有数据
    if (m_coreCount <= 0) {
        p.setPen(QColor(0x6b, 0x75, 0x83));
        p.drawText(rect(), Qt::AlignCenter, "点击右上方“开始监控”查看每核心实时曲线");
        return;
    }

    // 每条核心一条曲线
    for (int c = 0; c < m_coreCount; ++c) {
        const auto &data = m_history[c];
        const int n = data.size();
        if (n < 1)
            continue;
        QPainterPath path;
        for (int i = 0; i < n; ++i) {
            const double x = rect().left() + (i / double(qMax(kCoreMaxPoints - 1, 1))) * rect().width();
            const double y = rect().bottom() - (qMin(data[i], 100.0) / 100.0) * rect().height();
            if (i == 0) path.moveTo(x, y);
            else path.lineTo(x, y);
        }
        QPen pen(coreColor(c), 1.6);
        pen.setCosmetic(true);
        p.setPen(pen);
        p.drawPath(path);
    }

    // 右上角图例提示核心数
    if (m_coreCount > 1) {
        p.setPen(QColor(0xb9, 0xc2, 0xcc));
        p.drawText(rect().left() + 8, rect().top() + 16,
                   QStringLiteral("逻辑核心 %1 条实时曲线").arg(m_coreCount));
    }
}

static QTableWidget *makeTable(const QStringList &headers)
{
    auto *t = new QTableWidget(0, headers.size());
    t->setHorizontalHeaderLabels(headers);
    t->horizontalHeader()->setStretchLastSection(true);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setAlternatingRowColors(true);
    t->verticalHeader()->setVisible(false);
    return t;
}

QLabel *SystemTab::addRow(QVBoxLayout *layout, const QString &title)
{
    auto *row = new QHBoxLayout();
    auto *label = new QLabel(title + ":");
    label->setFixedWidth(120);
    auto *val = new QLabel("-");
    val->setTextInteractionFlags(Qt::TextSelectableByMouse);
    val->setWordWrap(true);
    row->addWidget(label);
    row->addWidget(val, 1);
    layout->addLayout(row);
    return val;
}

void SystemTab::setupUI()
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(8, 8, 8, 8);

    m_tabWidget = new QTabWidget();

    // ── 概览 ──
    {
        auto *w = new QWidget();
        auto *ly = new QVBoxLayout(w);
        auto *infoCol = new QVBoxLayout();
        m_ovOsName   = addRow(infoCol, "操作系统");
        m_ovOsVer    = addRow(infoCol, "版本");
        m_ovOsArch   = addRow(infoCol, "架构");
        m_ovHost     = addRow(infoCol, "主机名");
        m_ovCpuModel = addRow(infoCol, "CPU 型号");
        m_ovCpuCores = addRow(infoCol, "CPU 核心");
        m_ovMem      = addRow(infoCol, "物理内存");
        m_ovUptime   = addRow(infoCol, "运行时间");
        m_ovBoot     = addRow(infoCol, "开机时间");
        m_winEdition = addRow(infoCol, "Windows 版本");
        m_winBuild   = addRow(infoCol, "版本号");
        m_winTestMode = addRow(infoCol, "测试模式");
        // 主板 / BIOS 并入概览
        m_mbManu     = addRow(infoCol, "主板厂商");
        m_mbProduct  = addRow(infoCol, "主板型号");
        m_biosVendor = addRow(infoCol, "BIOS 厂商");
        m_biosVer    = addRow(infoCol, "BIOS 版本");
        m_biosDate   = addRow(infoCol, "BIOS 日期");
        infoCol->addStretch();

        auto *chartCol = new QVBoxLayout();
        m_memPieChart  = new PieChart();
        m_diskPieChart = new PieChart();
        chartCol->addWidget(m_memPieChart);
        chartCol->addWidget(m_diskPieChart, 1);

        // 系统报告：与底部"刷新"统一放置在底部工具条，保持更直观的 UI 布局
        auto *row = new QHBoxLayout;
        row->addLayout(infoCol, 1);
        row->addLayout(chartCol, 1);
        ly->addLayout(row);
        m_tabWidget->addTab(w, "概览");
    }

    // ── CPU ──
    {
        auto *w = new QWidget();
        auto *ly = new QVBoxLayout(w);
        m_cpuModel   = addRow(ly, "型号");
        m_cpuVendor  = addRow(ly, "厂商");
        m_cpuSocket  = addRow(ly, "插槽");
        m_cpuPcores  = addRow(ly, "物理核心");
        m_cpuLcores  = addRow(ly, "逻辑核心");
        m_cpuFreq    = addRow(ly, "当前频率");
        m_cpuMaxFreq = addRow(ly, "最大频率");
        m_cpuTotalLabel = new QLabel("CPU 总使用率: --");
        m_cpuTotalLabel->setStyleSheet("font-weight:bold;color:#4a9eff;");
        ly->addWidget(m_cpuTotalLabel);

        // 监控工具条：一键启动/停止实时采样
        auto *coreBar = new QHBoxLayout;
        auto *coreHint = new QLabel("每逻辑核心使用率实时折线");
        coreHint->setStyleSheet("color:#8b95a1;");
        m_coreStartBtn = new QPushButton("开始监控");
        m_coreStartBtn->setCursor(Qt::PointingHandCursor);
        m_coreStartBtn->setCheckable(true);
        coreBar->addWidget(coreHint, 1);
        coreBar->addWidget(m_coreStartBtn);
        ly->addLayout(coreBar);

        m_coreChart = new CoreLineChart();
        ly->addWidget(m_coreChart, 1);
        connect(m_coreStartBtn, &QPushButton::toggled, this, &SystemTab::setCoreMonitor);
        m_tabWidget->addTab(w, "CPU");
    }

    // ── 存储（内存 + 磁盘） ──
    {
        auto *w = new QWidget();
        auto *ly = new QVBoxLayout(w);
        // 内存信息
        auto *memTitle = new QLabel("内存");
        memTitle->setStyleSheet("font-weight:bold;color:#4a9eff;font-size:15px;");
        ly->addWidget(memTitle);
        auto *memCol = new QVBoxLayout();
        m_memTotal     = addRow(memCol, "物理内存总计");
        m_memFree      = addRow(memCol, "物理内存可用");
        m_memUsed      = addRow(memCol, "物理内存已用");
        m_memVirtTotal = addRow(memCol, "虚拟内存总计");
        m_memVirtFree  = addRow(memCol, "虚拟内存可用");
        m_memPageTotal = addRow(memCol, "页面文件总计");
        m_memPageFree  = addRow(memCol, "页面文件可用");
        ly->addLayout(memCol);
        // 磁盘表格
        auto *diskTitle = new QLabel("磁盘");
        diskTitle->setStyleSheet("font-weight:bold;color:#e67e22;font-size:15px;");
        ly->addWidget(diskTitle);
        m_diskTable = makeTable({"盘符", "文件系统", "总容量", "可用容量", "使用率"});
        ly->addWidget(m_diskTable, 1);
        m_tabWidget->addTab(w, "存储");
    }

    // ── 卡槽（显卡 + 网卡） ──
    {
        auto *w = new QWidget();
        auto *ly = new QVBoxLayout(w);
        auto *gpuTitle = new QLabel("显卡");
        gpuTitle->setStyleSheet("font-weight:bold;color:#4a9eff;font-size:15px;");
        ly->addWidget(gpuTitle);
        m_gpuTable = makeTable({"GPU 名称", "核心/芯片", "驱动版本", "驱动日期", "显存"});
        ly->addWidget(m_gpuTable, 1);
        auto *netTitle = new QLabel("网卡");
        netTitle->setStyleSheet("font-weight:bold;color:#e67e22;font-size:15px;");
        ly->addWidget(netTitle);
        m_netTable = makeTable({"适配器名称", "状态", "类型", "IPv4", "子网掩码", "MAC 地址", "速率", "MTU", "网关", "DNS", "DHCP"});
        ly->addWidget(m_netTable, 1);
        m_tabWidget->addTab(w, "卡槽");
    }

    // ── 进程 ──
    m_tabWidget->addTab(new ProcessTab(m_platform), "进程");

    // ── 注册表 ──
    m_tabWidget->addTab(new RegistryTab(), "注册表");

    // ── 服务 / 任务（由原「服务管理」顶层 Tab 下移至此）──
    m_tabWidget->addTab(new ServiceTab(ServiceTab::Services), "服务");
    m_tabWidget->addTab(new ServiceTab(ServiceTab::Tasks), "任务");

    mainLayout->addWidget(m_tabWidget, 1);

    // 底部工具条：右键对齐，导出报告 + 刷新 统一放置，保持一致且舒适的布局
    auto *bottomBar = new QHBoxLayout;
    bottomBar->addStretch(1);
    auto *reportBtn = new QPushButton("导出系统报告…");
    reportBtn->setCursor(Qt::PointingHandCursor);
    connect(reportBtn, &QPushButton::clicked, this, &SystemTab::exportSystemReport);
    bottomBar->addWidget(reportBtn);
    m_refreshBtn = new QPushButton("刷新");
    connect(m_refreshBtn, &QPushButton::clicked, this, &SystemTab::refreshSystemInfo);
    bottomBar->addWidget(m_refreshBtn);
    mainLayout->addLayout(bottomBar);
}

void SystemTab::refreshSystemInfo()
{
    auto info = m_platform->getSystemInfo();

    m_ovOsName->setText(info.osName);
    m_ovOsVer->setText(info.osVersion);
    m_ovOsArch->setText(info.osArchitecture);
    m_ovHost->setText(info.hostName);
    m_ovCpuModel->setText(info.cpuModel);
    m_ovCpuCores->setText(QString("%1 物理 / %2 逻辑")
                              .arg(info.physicalCores).arg(info.logicalCores));
    m_ovMem->setText(QString("%1 可用 / %2 总计")
                         .arg(formatBytes(info.freeMemoryBytes),
                              formatBytes(info.totalMemoryBytes)));

    if (info.uptimeMs > 0) {
        qint64 upSec = info.uptimeMs / 1000;
        const int days = static_cast<int>(upSec / 86400);
        upSec -= static_cast<qint64>(days) * 86400;
        const int hours = static_cast<int>(upSec / 3600);
        const int mins = static_cast<int>((upSec % 3600) / 60);
        QString upText = QString("%1 天 %2 小时 %3 分钟").arg(days).arg(hours).arg(mins);
        m_ovUptime->setText(upText);
        m_ovBoot->setText(QDateTime::currentDateTime()
                              .addMSecs(-info.uptimeMs)
                              .toString("yyyy-MM-dd HH:mm:ss"));
    } else {
        m_ovUptime->setText("-");
        m_ovBoot->setText("-");
    }

    m_cpuModel->setText(info.cpuModel);
    m_cpuVendor->setText(info.cpuManufacturer.isEmpty() ? "-" : info.cpuManufacturer);
    m_cpuSocket->setText(info.cpuSocket.isEmpty() ? "-" : info.cpuSocket);
    m_cpuPcores->setText(QString::number(info.physicalCores));
    m_cpuLcores->setText(QString::number(info.logicalCores));
    m_cpuFreq->setText(info.cpuCurrentFreqMHz ? QString("%1 MHz").arg(info.cpuCurrentFreqMHz) : "-");
    m_cpuMaxFreq->setText(info.cpuMaxFreqMHz ? QString("%1 MHz").arg(info.cpuMaxFreqMHz) : "-");

    qint64 memUsed = info.totalMemoryBytes - info.freeMemoryBytes;
    m_memTotal->setText(formatBytes(info.totalMemoryBytes));
    m_memFree->setText(formatBytes(info.freeMemoryBytes));
    m_memUsed->setText(formatBytes(memUsed));
    m_memVirtTotal->setText(formatBytes(info.totalVirtualBytes));
    m_memVirtFree->setText(formatBytes(info.freeVirtualBytes));
    m_memPageTotal->setText(formatBytes(info.pageFileTotal));
    m_memPageFree->setText(formatBytes(info.pageFileFree));

    // 内存使用率饼图
    if (m_memPieChart) {
        double total = static_cast<double>(info.totalMemoryBytes);
        double used = static_cast<double>(memUsed);
        if (total > 0) {
            m_memPieChart->setTitle(QString("内存使用 (%1)").arg(formatBytes(total)));
            m_memPieChart->setData({"已用", "可用"},
                                   {used, qMax(0.0, total - used)},
                                   {QColor(0xE7, 0x4C, 0x3C), QColor(0x27, 0xAE, 0x60)});
        }
    }

    m_mbManu->setText(info.motherboardManufacturer.isEmpty() ? "-" : info.motherboardManufacturer);
    m_mbProduct->setText(info.motherboardProduct.isEmpty() ? "-" : info.motherboardProduct);
    m_biosVendor->setText(info.biosVendor.isEmpty() ? "-" : info.biosVendor);
    m_biosVer->setText(info.biosVersion.isEmpty() ? "-" : info.biosVersion);
    m_biosDate->setText(info.biosDate.isEmpty() ? "-" : info.biosDate);

    m_diskTable->setRowCount(0);
    double diskTotalSum = 0, diskUsedSum = 0;
    for (const auto &d : info.disks) {
        int row = m_diskTable->rowCount();
        m_diskTable->insertRow(row);
        m_diskTable->setItem(row, 0, new QTableWidgetItem(d.path));
        m_diskTable->setItem(row, 1, new QTableWidgetItem(d.fsType));
        m_diskTable->setItem(row, 2, new QTableWidgetItem(formatBytes(d.totalBytes)));
        m_diskTable->setItem(row, 3, new QTableWidgetItem(formatBytes(d.freeBytes)));
        int pct = d.totalBytes ? static_cast<int>((d.totalBytes - d.freeBytes) * 100 / d.totalBytes) : 0;
        m_diskTable->setItem(row, 4, new QTableWidgetItem(QString("%1%").arg(pct)));

        diskTotalSum += static_cast<double>(d.totalBytes);
        diskUsedSum  += static_cast<double>(d.totalBytes - d.freeBytes);
    }
    m_diskTable->resizeColumnsToContents();

    // 磁盘占用饼图
    if (m_diskPieChart) {
        if (diskTotalSum > 0) {
            m_diskPieChart->setTitle(QString("磁盘占用 (%1)").arg(formatBytes(static_cast<qint64>(diskTotalSum))));
            m_diskPieChart->setData({"已用", "可用"},
                                    {diskUsedSum, qMax(0.0, diskTotalSum - diskUsedSum)},
                                    {QColor(0xE6, 0x7E, 0x22), QColor(0x29, 0x80, 0xB9)});
        } else {
            m_diskPieChart->setTitle("磁盘占用");
            m_diskPieChart->setSlices({});
        }
    }

    m_gpuTable->setRowCount(0);
    for (const auto &g : info.gpus) {
        int row = m_gpuTable->rowCount();
        m_gpuTable->insertRow(row);
        QString mem = g.videoMemBytes > 0 ? formatBytes(g.videoMemBytes) : "-";
        m_gpuTable->setItem(row, 0, new QTableWidgetItem(g.name));
        m_gpuTable->setItem(row, 1, new QTableWidgetItem(g.chipType.isEmpty() ? "-" : g.chipType));
        m_gpuTable->setItem(row, 2, new QTableWidgetItem(g.driverVersion));
        m_gpuTable->setItem(row, 3, new QTableWidgetItem(g.driverDate.isEmpty() ? "-" : g.driverDate));
        m_gpuTable->setItem(row, 4, new QTableWidgetItem(mem));
    }
    m_gpuTable->resizeColumnsToContents();

    auto fmtSpeed = [](qint64 bps) {
        if (bps <= 0)
            return QStringLiteral("-");
        const double mbps = bps / 1e6;
        if (mbps >= 1000)
            return QString::number(mbps / 1000, 'f', 1) + QStringLiteral(" Gbps");
        return QString::number(mbps, 'f', 1) + QStringLiteral(" Mbps");
    };

    m_netTable->setRowCount(0);
    for (const auto &n : m_platform->getNetworkAdapters()) {
        int row = m_netTable->rowCount();
        m_netTable->insertRow(row);
        m_netTable->setItem(row, 0, new QTableWidgetItem(n.name));
        auto *st = new QTableWidgetItem(n.isUp ? QStringLiteral("UP") : QStringLiteral("DOWN"));
        st->setForeground(n.isUp ? QColor(0x2e, 0x9e, 0x4f) : QColor(0xd0, 0x34, 0x2c));
        m_netTable->setItem(row, 1, st);
        m_netTable->setItem(row, 2, new QTableWidgetItem(n.adapterType.isEmpty() ? "-" : n.adapterType));
        m_netTable->setItem(row, 3, new QTableWidgetItem(n.ipAddresses.join(", ")));
        m_netTable->setItem(row, 4, new QTableWidgetItem(n.subnetMasks.join(", ")));
        m_netTable->setItem(row, 5, new QTableWidgetItem(n.macAddress.isEmpty() ? "-" : n.macAddress));
        m_netTable->setItem(row, 6, new QTableWidgetItem(fmtSpeed(n.linkSpeedBps)));
        m_netTable->setItem(row, 7, new QTableWidgetItem(n.mtu > 0 ? QString::number(n.mtu) : "-"));
        m_netTable->setItem(row, 8, new QTableWidgetItem(n.gateways.join(", ")));
        m_netTable->setItem(row, 9, new QTableWidgetItem(n.dnsServers.join(", ")));
        m_netTable->setItem(row, 10, new QTableWidgetItem(n.dhcpEnabled ? QStringLiteral("DHCP") : QStringLiteral("静态")));
    }
    m_netTable->resizeColumnsToContents();

    updateWindowsInfo();
    updateCoreUsage();
}

QString SystemTab::formatBytes(qint64 bytes)
{
    if (bytes >= 1024LL * 1024LL * 1024LL * 1024LL)
        return QString::asprintf("%.2f TB", bytes / (1024.0 * 1024.0 * 1024.0 * 1024.0));
    else if (bytes >= 1024LL * 1024LL * 1024LL)
        return QString::asprintf("%.2f GB", bytes / (1024.0 * 1024.0 * 1024.0));
    else if (bytes >= 1024LL * 1024LL)
        return QString::asprintf("%.2f MB", bytes / (1024.0 * 1024.0));
    else if (bytes >= 1024)
        return QString::asprintf("%.2f KB", bytes / 1024.0);
    return QString("%1 B").arg(bytes);
}

void SystemTab::updateWindowsInfo()
{
    // 读取 Windows 注册表，获取版本/版本号/测试模式（仅 Windows）
#ifdef Q_OS_WIN
    QSettings csKey("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", QSettings::NativeFormat);
    QString productName  = csKey.value("ProductName").toString();
    QString editionId    = csKey.value("EditionID").toString();
    QString displayVer   = csKey.value("DisplayVersion").toString();
    QString currBuild    = csKey.value("CurrentBuildNumber").toString();
    QString ubr          = csKey.value("UBR").toString();
    QString startOpts;
    QSettings bootKey("HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Control", QSettings::NativeFormat);
    startOpts = bootKey.value("SystemStartOptions").toString();

    // 判断是 Windows 10 还是 11：build >= 22000 视为 11
    QString family = "Windows";
    int build = currBuild.toInt();
    if (productName.contains("Server")) {
        family = "Windows Server";
    } else if (build >= 22000) {
        family = "Windows 11";
    } else {
        family = "Windows 10";
    }

    QString edition = editionId.isEmpty() ? productName : QString("%1（%2）").arg(productName, editionId);
    if (!displayVer.isEmpty())
        edition += QString("  (%1)").arg(displayVer);
    m_winEdition->setText(QString("%1 — %2").arg(family, edition));

    QString fullBuild = QString("%1.%2").arg(currBuild, ubr);
    m_winBuild->setText("Build " + fullBuild);

    bool testSigning = startOpts.contains("TESTSIGNING", Qt::CaseInsensitive);
    m_winTestMode->setText(testSigning ? "测试签名模式（开启）" : "正常运行状态（测试签名关闭）");
    m_winTestMode->setStyleSheet(testSigning ? "color:#e67e22; font-weight:bold;" : "color:#16a34a;");
#else
    m_winEdition->setText("-");
    m_winBuild->setText("-");
    m_winTestMode->setText("-");
#endif
}

QList<double> SystemTab::sampleCoreUsage()
{
    QList<double> result;
#ifdef Q_OS_WIN
    // SYSTEM_PROCESSOR_PERFORMANCE_INFORMATION：每逻辑核心的 Idle/Kernel/User 时间(100ns)。
    // 该未文档化结构前 5 个字段(Idle/Kernel/User/Dpc/Interrupt)固定，
    // 但尾部字段因版本/芯片不同长度不定，不能按自定义结构大小直接计算核心数，
    // 否则缓冲区过小会导致 NtQuerySystemInformation 返回 STATUS_INFO_LENGTH_MISMATCH。
    // 因此按内核返回的总大小与逻辑核心数推算每条记录步长(stride)。
    // 注意：KernelTime 已包含 IdleTime，故忙碌时间 = (Kernel + User - Idle)。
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
    ULONG len = 0;
    if (NtQuery(8, ba.data(), bufLen, &len) < 0) { FreeLibrary(nt); return result; }
    FreeLibrary(nt);

    // 读取当前每核 {idle, kernel, user}
    QVector<QVector<quint64>> cur(cores);
    for (int i = 0; i < cores; ++i) {
        SPI s;
        memcpy(&s, ba.constData() + static_cast<qint64>(i) * stride, sizeof(SPI));
        cur[i] = { (quint64)s.IdleTime.QuadPart,
                   (quint64)s.KernelTime.QuadPart,
                   (quint64)s.UserTime.QuadPart };
    }

    // 首次采样：仅记录基线，本帧无百分比
    if (!m_hasPrevCpu) {
        m_prevCpuCounters = cur;
        m_hasPrevCpu = true;
        return result;
    }

    if (m_prevCpuCounters.size() != cores)
        m_prevCpuCounters = cur;

    result.reserve(cores);
    for (int i = 0; i < cores; ++i) {
        quint64 dIdle   = cur[i][0] - m_prevCpuCounters[i][0];
        quint64 dKernel = cur[i][1] - m_prevCpuCounters[i][1];
        quint64 dUser   = cur[i][2] - m_prevCpuCounters[i][2];
        quint64 total   = dKernel + dUser;      // 累计差值窗口内总耗时
        if (total == 0) {
            result.append(0.0);
            continue;
        }
        quint64 active = (total > dIdle) ? (total - dIdle) : 0; // 忙碌时间
        double pct = 100.0 * active / total;
        result.append(qBound(0.0, pct, 100.0));
    }

    m_prevCpuCounters = cur;
#endif
    return result;
}

void SystemTab::updateCoreUsage()
{
    if (!m_coreChart || !m_coreStartBtn)
        return;
    auto usages = sampleCoreUsage();
    if (usages.isEmpty())
        return;

    // 核心数变化时重置折线图
    if (m_coreChart->coreCount() != usages.size())
        m_coreChart->clearSamples(usages.size());

    m_coreChart->appendSamples(usages);

    // CPU 总使用率 = 每核心平均
    double sum = 0;
    for (double v : usages) sum += v;
    const double totalPct = sum / usages.size();
    if (m_cpuTotalLabel)
        m_cpuTotalLabel->setText(QString("CPU 总使用率: %1%  (%2 逻辑核心)")
                                     .arg(totalPct, 0, 'f', 1).arg(usages.size()));
}

void SystemTab::onCoreTick()
{
    updateCoreUsage();
}

void SystemTab::setCoreMonitor(bool on)
{
    if (!m_coreTimer || !m_coreStartBtn)
        return;
    if (on) {
        m_coreStartBtn->setText("停止监控");
        // 重新开始监控时重置累计基线，避免沿用旧的长时间跨度造成偏差
        m_hasPrevCpu = false;
        m_prevCpuCounters.clear();
        m_coreTimer->start();
        onCoreTick();
    } else {
        m_coreTimer->stop();
        m_coreStartBtn->setText("开始监控");
    }
}

void SystemTab::exportSystemReport()
{
    if (!m_platform)
        return;
    SystemInfo s = m_platform->getSystemInfo();
    auto fmtSpeed = [](qint64 bps) {
        if (bps <= 0) return QStringLiteral("-");
        const double mbps = bps / 1e6;
        if (mbps >= 1000) return QString::number(mbps / 1000, 'f', 1) + QStringLiteral(" Gbps");
        return QString::number(mbps, 'f', 1) + QStringLiteral(" Mbps");
    };

    QStringList L;
    L << "==================== 系统信息报告 ====================";
    L << "生成时间: " << QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
    L << "";
    L << "--- 操作系统 ---";
    L << QString("系统:      %1 %2").arg(s.osName, s.osVersion);
    L << QString("架构:      %1").arg(s.osArchitecture);
    L << QString("主机名:    %1").arg(s.hostName);
    if (m_winEdition)
        L << QString("Windows:   %1").arg(m_winEdition->text());
    L << "";
    L << "--- CPU ---";
    L << QString("型号:      %1").arg(s.cpuModel);
    L << QString("厂商:      %1").arg(s.cpuManufacturer);
    L << QString("物理核:    %1").arg(s.physicalCores);
    L << QString("逻辑核:    %1").arg(s.logicalCores);
    L << QString("当前频率:  %1 MHz").arg(s.cpuCurrentFreqMHz);
    L << QString("最大频率:  %1 MHz").arg(s.cpuMaxFreqMHz);
    L << "";
    L << "--- 内存 ---";
    L << QString("物理内存:  总 %1  空闲 %2").arg(formatBytes(s.totalMemoryBytes),
                              formatBytes(s.freeMemoryBytes));
    L << QString("虚拟内存:  总 %1  空闲 %2").arg(formatBytes(s.totalVirtualBytes),
                              formatBytes(s.freeVirtualBytes));
    L << QString("页面文件:  总 %1  空闲 %2").arg(formatBytes(s.pageFileTotal),
                              formatBytes(s.pageFileFree));
    L << "";
    L << "--- 磁盘 ---";
    for (const auto &d : s.disks)
        L << QString("%1  (%2)  总 %3  可用 %4")
                 .arg(d.path, d.fsType, formatBytes(d.totalBytes), formatBytes(d.freeBytes));
    L << "";
    L << "--- 显卡 ---";
    for (const auto &g : s.gpus)
        L << QString("%1  [%2]  驱动 %3  (%4)  显存 %5")
                 .arg(g.name,
                      g.chipType.isEmpty() ? "-" : g.chipType,
                      g.driverVersion,
                      g.driverDate.isEmpty() ? "-" : g.driverDate,
                      g.videoMemBytes > 0 ? formatBytes(g.videoMemBytes) : QStringLiteral("-"));
    L << "";
    L << "--- 网卡 ---";
    for (const auto &n : s.networkInterfaces) {
        L << QString("%1  [%2]  状态 %3  速率 %4")
                 .arg(n.name, n.ipAddresses.join(", "),
                      n.configuration.isEmpty() ? "-" : n.configuration, fmtSpeed(n.linkSpeedBps));
        if (!n.macAddress.isEmpty()) L << QString("   MAC: %1").arg(n.macAddress);
        if (!n.gateways.isEmpty())   L << QString("   网关: %1").arg(n.gateways.join(", "));
        if (!n.dnsServers.isEmpty()) L << QString("   DNS: %1").arg(n.dnsServers.join(", "));
    }
    L << "";
    L << "--- BIOS / 主板 ---";
    L << QString("BIOS:  %1 / %2 / %3").arg(s.biosVendor, s.biosVersion, s.biosDate);
    L << QString("主板:  %1 / %2").arg(s.motherboardManufacturer, s.motherboardProduct);
    L << "=====================================================";

    const QString report = L.join("\n");

    QString defaultName = QDir::homePath() + "/system_report_"
                          + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") + ".txt";
    QString file = QFileDialog::getSaveFileName(this, "导出系统报告", defaultName,
                                                "文本 (*.txt);;所有文件 (*)");
    if (file.isEmpty()) return;
    QFile f(file);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream ts(&f);
        ts << report;
        f.close();
        QMessageBox::information(this, "导出系统报告", "已保存到:\n" + file);
    } else {
        QMessageBox::warning(this, "导出系统报告", "写入失败");
    }
}