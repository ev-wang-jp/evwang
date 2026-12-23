#include "sysreporttab.h"
#include "platform/platforminfo.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QLabel>
#include <QGuiApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>
#include <QMessageBox>
#include <QDateTime>
#include <QTimer>

QString formatBytes(qint64 bytes); // 前向声明

SysReportTab::SysReportTab(PlatformInfo *platform, QWidget *parent)
    : QWidget(parent), m_platform(platform)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    auto *bar = new QHBoxLayout();
    bar->addWidget(new QLabel("系统信息汇总:"));
    bar->addStretch();
    m_refreshBtn = new QPushButton("刷新");
    m_copyBtn = new QPushButton("复制报告");
    m_saveBtn = new QPushButton("导出到文件…");
    bar->addWidget(m_refreshBtn);
    bar->addWidget(m_copyBtn);
    bar->addWidget(m_saveBtn);
    root->addLayout(bar);

    m_view = new QPlainTextEdit();
    m_view->setReadOnly(true);
    m_view->setStyleSheet("font-family:Consolas;font-size:13px;");
    root->addWidget(m_view, 1);

    connect(m_refreshBtn, &QPushButton::clicked, this, &SysReportTab::refreshReport);
    connect(m_copyBtn, &QPushButton::clicked, this, &SysReportTab::copyReport);
    connect(m_saveBtn, &QPushButton::clicked, this, &SysReportTab::saveReport);

    refreshReport();
}

void SysReportTab::refreshSummary()
{
    if (!m_platform) return;
    SystemInfo s = m_platform->getSystemInfo();

    QStringList L;
    L << "==================== 系统信息汇总 ====================";
    L << "生成时间: " << QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
    L << "";
    L << "--- 操作系统 ---";
    L << QString("系统:      %1 %2").arg(s.osName, s.osVersion);
    L << QString("架构:      %1").arg(s.osArchitecture);
    L << QString("主机名:    %1").arg(s.hostName);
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
    for (const auto &d : s.disks) {
        L << QString("%1  (%2)  总 %3  可用 %4  型号 %5")
                 .arg(d.path, d.fsType, formatBytes(d.totalBytes), formatBytes(d.freeBytes), d.model);
    }
    L << "";
    L << "--- 显卡 ---";
    for (const auto &g : s.gpus) {
        L << QString("%1  [%2]\n   驱动: %3  (%4)\n   显存: %5")
                 .arg(g.name,
                      g.chipType.isEmpty() ? "-" : g.chipType,
                      g.driverVersion,
                      g.driverDate.isEmpty() ? "-" : g.driverDate,
                      g.videoMemBytes > 0 ? formatBytes(g.videoMemBytes) : QStringLiteral("-"));
    }
    L << "";
    L << "--- 网卡 ---";
    for (const auto &n : s.networkInterfaces) {
        L << QString("%1  [%2]  状态: %3")
                 .arg(n.name, n.ipAddresses.join(", "),
                      n.configuration.isEmpty() ? "-" : n.configuration);
        if (!n.macAddress.isEmpty())
            L << QString("   MAC: %1").arg(n.macAddress);
        if (!n.gateways.isEmpty())
            L << QString("   网关: %1").arg(n.gateways.join(", "));
        if (!n.dnsServers.isEmpty())
            L << QString("   DNS: %1").arg(n.dnsServers.join(", "));
    }
    L << "";
    L << "--- BIOS / 主板 ---";
    L << QString("BIOS:  %1 / %2 / %3").arg(s.biosVendor, s.biosVersion, s.biosDate);
    L << QString("主板:  %1 / %2").arg(s.motherboardManufacturer, s.motherboardProduct);
    L << "=====================================================";

    m_report = L.join("\n");
}

void SysReportTab::refreshReport()
{
    refreshSummary();
    m_view->setPlainText(m_report);
}

void SysReportTab::copyReport()
{
    if (m_report.isEmpty()) refreshReport();
    QGuiApplication::clipboard()->setText(m_report);
    m_copyBtn->setText("已复制");
    QTimer::singleShot(1500, this, [this] { m_copyBtn->setText("复制报告"); });
}

void SysReportTab::saveReport()
{
    if (m_report.isEmpty()) refreshReport();
    QString file = QFileDialog::getSaveFileName(this, "导出系统报告", "system_report.txt",
                                                "文本 (*.txt);;所有文件 (*)");
    if (file.isEmpty()) return;
    QFile f(file);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream ts(&f);
        ts << m_report;
        f.close();
        QMessageBox::information(this, "导出", "已保存到:\n" + file);
    } else {
        QMessageBox::warning(this, "导出", "写入失败");
    }
}

QString formatBytes(qint64 bytes) // at file scope
{
    double v = bytes;
    const char *units[] = {"B", "KB", "MB", "GB", "TB"};
    int i = 0;
    while (v >= 1024 && i < 4) { v /= 1024; ++i; }
    return QString("%1 %2").arg(v, 0, 'f', i == 0 ? 0 : 1).arg(units[i]);
}