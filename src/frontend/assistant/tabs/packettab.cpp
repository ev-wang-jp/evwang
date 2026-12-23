#include "packettab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTableWidget>
#include <QHeaderView>
#include <QPushButton>
#include <QCheckBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProcess>
#include <QDir>
#include <QFileInfo>

#ifdef Q_OS_WIN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>
#include <tlhelp32.h>
#endif

static QString tcpState(DWORD s)
{
    switch (s) {
    case 1: return "CLOSED";
    case 2: return "LISTEN";
    case 3: return "SYN_SENT";
    case 4: return "SYN_RCVD";
    case 5: return "ESTABLISHED";
    case 6: return "FIN_WAIT1";
    case 7: return "FIN_WAIT2";
    case 8: return "CLOSE_WAIT";
    case 9: return "CLOSING";
    case 10: return "LAST_ACK";
    case 11: return "TIME_WAIT";
    case 12: return "DELETE_TCB";
    default: return QString::number(s);
    }
}

static QString ipDword(DWORD d)
{
    return QString("%1.%2.%3.%4")
        .arg(d & 0xff).arg((d >> 8) & 0xff)
        .arg((d >> 16) & 0xff).arg((d >> 24) & 0xff);
}

static QString fmtPort(DWORD ncPort)
{
    WORD p = (WORD)((ncPort >> 8) | (ncPort << 8)); // 网络序转主机序
    return QString::number(p);
}

PacketTab::PacketTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    auto *bar = new QHBoxLayout();
    m_refresh = new QPushButton("手动刷新");
    m_auto = new QCheckBox("自动刷新(2s)");
    m_cap = new QPushButton("开始抓包(netsh)");
    bar->addWidget(m_refresh);
    bar->addWidget(m_auto);
    bar->addStretch();
    bar->addWidget(m_cap);
    auto *clean = new QPushButton("清空日志");
    bar->addWidget(clean);
    root->addLayout(bar);

    m_table = new QTableWidget(0, 6);
    m_table->setHorizontalHeaderLabels(
        {"协议", "本地地址:端口", "远端地址:端口", "状态", "PID", "进程"});
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
    for (int i = 0; i < m_table->columnCount(); ++i)
        m_table->horizontalHeader()->setSectionResizeMode(i, QHeaderView::ResizeToContents);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    root->addWidget(m_table, 1);

    m_status = new QLabel("就绪");
    root->addWidget(m_status);

    m_log = new QPlainTextEdit();
    m_log->setReadOnly(true);
    m_log->setMaximumHeight(150);
    root->addWidget(m_log);

    connect(m_refresh, &QPushButton::clicked, this, &PacketTab::refresh);
    connect(m_auto, &QCheckBox::toggled, this, &PacketTab::toggleAuto);
    connect(m_cap, &QPushButton::clicked, this, &PacketTab::toggleCapture);
    connect(clean, &QPushButton::clicked, m_log, &QPlainTextEdit::clear);
    connect(&m_timer, &QTimer::timeout, this, &PacketTab::refresh);

    refresh();
}

PacketTab::~PacketTab()
{
    if (m_proc) m_proc->deleteLater();
}

void PacketTab::toggleAuto(bool on)
{
    if (on) { m_timer.start(2000); }
    else { m_timer.stop(); }
}

void PacketTab::fillConnections()
{
#ifdef Q_OS_WIN
    m_table->setRowCount(0);
    // UDP
    ULONG ulen = 0;
    GetExtendedUdpTable(nullptr, &ulen, TRUE, AF_INET, UDP_TABLE_OWNER_PID, 0);
    QVector<BYTE> ubuf(ulen);
    MIB_UDPTABLE_OWNER_PID *utbl = (MIB_UDPTABLE_OWNER_PID*)ubuf.data();
    if (GetExtendedUdpTable(utbl, &ulen, TRUE, AF_INET, UDP_TABLE_OWNER_PID, 0) == NO_ERROR) {
        for (DWORD i = 0; i < utbl->dwNumEntries; ++i) {
            MIB_UDPROW_OWNER_PID &r = utbl->table[i];
            int row = m_table->rowCount();
            m_table->insertRow(row);
            m_table->setItem(row, 0, new QTableWidgetItem("UDP"));
            m_table->setItem(row, 1, new QTableWidgetItem(
                ipDword(r.dwLocalAddr) + ":" + fmtPort(r.dwLocalPort)));
            m_table->setItem(row, 2, new QTableWidgetItem("*:*"));
            m_table->setItem(row, 3, new QTableWidgetItem("—"));
            m_table->setItem(row, 4, new QTableWidgetItem(QString::number(r.dwOwningPid)));
            m_table->setItem(row, 5, new QTableWidgetItem(pidToName(r.dwOwningPid)));
        }
    }
    // TCP
    ULONG tlen = 0;
    GetExtendedTcpTable(nullptr, &tlen, TRUE, AF_INET, TCP_TABLE_OWNER_PID_ALL, 0);
    QVector<BYTE> tbuf(tlen);
    MIB_TCPTABLE_OWNER_PID *ttbl = (MIB_TCPTABLE_OWNER_PID*)tbuf.data();
    if (GetExtendedTcpTable(ttbl, &tlen, TRUE, AF_INET, TCP_TABLE_OWNER_PID_ALL, 0) == NO_ERROR) {
        for (DWORD i = 0; i < ttbl->dwNumEntries; ++i) {
            MIB_TCPROW_OWNER_PID &r = ttbl->table[i];
            int row = m_table->rowCount();
            m_table->insertRow(row);
            m_table->setItem(row, 0, new QTableWidgetItem("TCP"));
            m_table->setItem(row, 1, new QTableWidgetItem(
                ipDword(r.dwLocalAddr) + ":" + fmtPort(r.dwLocalPort)));
            m_table->setItem(row, 2, new QTableWidgetItem(
                ipDword(r.dwRemoteAddr) + ":" + fmtPort(r.dwRemotePort)));
            m_table->setItem(row, 3, new QTableWidgetItem(tcpState(r.dwState)));
            m_table->setItem(row, 4, new QTableWidgetItem(QString::number(r.dwOwningPid)));
            m_table->setItem(row, 5, new QTableWidgetItem(pidToName(r.dwOwningPid)));
        }
    }
    m_status->setText(QString("共 %1 个 TCP/UDP 连接").arg(m_table->rowCount()));
#else
    m_status->setText("实时连接监控仅支持 Windows");
#endif
}

void PacketTab::refresh()
{
    fillConnections();
}

QString PacketTab::pidToName(qint64 pid)
{
#ifdef Q_OS_WIN
    static QHash<qint64, QString> cache;
    if (cache.contains(pid)) return cache.value(pid);
    QString name;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
    if (h) {
        wchar_t buf[MAX_PATH] = {};
        DWORD sz = MAX_PATH;
        if (QueryFullProcessImageNameW(h, 0, buf, &sz))
            name = QFileInfo(QString::fromWCharArray(buf)).fileName();
        CloseHandle(h);
    }
    if (name.isEmpty()) name = QString::number(pid);
    cache.insert(pid, name);
    if (cache.size() > 512) cache.clear();
    return name;
#else
    return QString::number(pid);
#endif
}

void PacketTab::toggleCapture()
{
#ifdef Q_OS_WIN
    if (!m_capturing) {
        QString tracefile = QDir::tempPath() + "/assistant_capture.etl";
        if (m_proc) { m_proc->deleteLater(); m_proc = nullptr; }
        m_proc = new QProcess(this);
        connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, &PacketTab::toggleCaptureFinished);
        connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
            log("抓包进程错误（可能缺少管理员权限）");
            m_capturing = false;
            m_cap->setText("开始抓包(netsh)");
        });
        m_proc->start("netsh", QStringList{"trace", "start",
                       "capture=yes", "tracefile=" + tracefile});
        if (!m_proc->waitForStarted(1500)) {
            log("无法启动 netsh trace（需管理员权限运行本程序）");
            return;
        }
        m_capturing = true;
        m_cap->setText("停止抓包");
        log("已开始抓包，写入 " + tracefile + "（netsh 需管理员权限）");
    } else {
        if (m_proc) {
            m_proc->deleteLater();
            m_proc = nullptr;
        }
        m_proc = new QProcess(this);
        connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, &PacketTab::toggleCaptureFinished);
        m_proc->start("netsh", QStringList{"trace", "stop"});
        if (m_proc->waitForStarted(1500)) {
            m_capturing = false;
            m_cap->setText("开始抓包(netsh)");
            log("已发送停止抓包指令，等待 netsh 生成报告…");
        }
    }
#endif
}

void PacketTab::toggleCaptureFinished(int, bool)
{
#ifdef Q_OS_WIN
    if (!m_proc) return;
    QByteArray out = m_proc->readAllStandardOutput() + m_proc->readAllStandardError();
    log(QString::fromUtf8(out).trimmed());
    m_proc->deleteLater();
    m_proc = nullptr;
#endif
}

void PacketTab::log(const QString &msg)
{
    m_log->appendPlainText(msg);
}