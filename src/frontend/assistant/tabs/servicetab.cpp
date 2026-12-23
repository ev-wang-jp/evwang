#include "servicetab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTableWidget>
#include <QHeaderView>
#include <QPushButton>
#include <QLabel>
#include <QProcess>
#include <QDateTime>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

static const char* svcState(DWORD s)
{
    switch (s) {
    case SERVICE_STOPPED: return "已停止";
    case SERVICE_START_PENDING: return "启动中";
    case SERVICE_STOP_PENDING: return "停止中";
    case SERVICE_RUNNING: return "运行中";
    case SERVICE_CONTINUE_PENDING: return "继续中";
    case SERVICE_PAUSE_PENDING: return "暂停中";
    case SERVICE_PAUSED: return "已暂停";
    default: return "未知";
    }
}

ServiceTab::ServiceTab(Mode mode, QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    if (mode == Services) {
        root->addWidget(new QLabel("Windows 服务（选择行后可用按钮启停；部分操作需管理员权限）"));

        m_srv = new QTableWidget(0, 3);
        m_srv->setHorizontalHeaderLabels({"服务名", "显示名", "状态"});
        m_srv->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        m_srv->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        m_srv->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        m_srv->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_srv->setSelectionBehavior(QAbstractItemView::SelectRows);
        root->addWidget(m_srv, 2);

        auto *sbar = new QHBoxLayout();
        auto *sref = new QPushButton("刷新服务");
        m_startBtn = new QPushButton("启动所选");
        m_stopBtn = new QPushButton("停止所选");
        sbar->addWidget(sref);
        sbar->addWidget(m_startBtn);
        sbar->addWidget(m_stopBtn);
        sbar->addStretch();
        root->addLayout(sbar);

        connect(sref, &QPushButton::clicked, this, &ServiceTab::refreshServices);
        connect(m_startBtn, &QPushButton::clicked, this, &ServiceTab::startService);
        connect(m_stopBtn, &QPushButton::clicked, this, &ServiceTab::stopService);
    }

    if (mode == Tasks) {
        root->addWidget(new QLabel("计划任务（schtasks）"));
        m_task = new QTableWidget(0, 3);
        m_task->setHorizontalHeaderLabels({"任务名", "下次运行", "状态"});
        m_task->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        m_task->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        m_task->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        m_task->setEditTriggers(QAbstractItemView::NoEditTriggers);
        root->addWidget(m_task, 2);

        auto *tbar = new QHBoxLayout();
        auto *tref = new QPushButton("刷新计划任务");
        tbar->addWidget(tref);
        tbar->addStretch();
        root->addLayout(tbar);

        connect(tref, &QPushButton::clicked, this, &ServiceTab::refreshTasks);
    }

    m_status = new QLabel("就绪");
    root->addWidget(m_status);

    if (mode == Services)
        refreshServices();
    else
        refreshTasks();
}

void ServiceTab::refreshServices()
{
    m_srv->setRowCount(0);
#ifdef Q_OS_WIN
    SC_HANDLE scm = OpenSCManager(nullptr, SERVICES_ACTIVE_DATABASE,
                                  SC_MANAGER_ENUMERATE_SERVICE | SC_MANAGER_CONNECT);
    if (!scm) { m_status->setText("无法访问服务管理器"); return; }
    DWORD needed = 0, count = 0;
    EnumServicesStatusEx(scm, SC_ENUM_PROCESS_INFO, SERVICE_WIN32,
                         SERVICE_STATE_ALL, nullptr, 0, &needed, &count, nullptr, nullptr);
    if (needed == 0) { CloseServiceHandle(scm); return; }
    QVector<BYTE> buf(needed);
    ENUM_SERVICE_STATUS_PROCESS *arr = (ENUM_SERVICE_STATUS_PROCESS*)buf.data();
    if (EnumServicesStatusEx(scm, SC_ENUM_PROCESS_INFO, SERVICE_WIN32,
                             SERVICE_STATE_ALL, buf.data(), needed, &needed,
                             &count, nullptr, nullptr)) {
        for (DWORD i = 0; i < count; ++i) {
            int row = m_srv->rowCount();
            m_srv->insertRow(row);
            auto *n = new QTableWidgetItem(
                QString::fromWCharArray(arr[i].lpServiceName));
            auto *d = new QTableWidgetItem(
                QString::fromWCharArray(arr[i].lpDisplayName));
            auto *st = new QTableWidgetItem(svcState(arr[i].ServiceStatusProcess.dwCurrentState));
            m_srv->setItem(row, 0, n);
            m_srv->setItem(row, 1, d);
            m_srv->setItem(row, 2, st);
        }
    }
    CloseServiceHandle(scm);
    m_status->setText(QString("已加载 %1 个服务").arg(count));
#endif
#ifdef Q_OS_MACOS
    m_srv->setRowCount(1);
    m_srv->setItem(0, 0, new QTableWidgetItem("launchctl"));
    m_srv->setItem(0, 1, new QTableWidgetItem("macOS 下请用 launchctl 管理"));
    m_srv->setItem(0, 2, new QTableWidgetItem("—"));
#endif
}

void ServiceTab::startService()
{
    int row = m_srv->currentRow();
    if (row < 0) { m_status->setText("请先选择服务"); return; }
    QString name = m_srv->item(row, 0)->text();
#ifdef Q_OS_WIN
    SC_HANDLE scm = OpenSCManager(nullptr, SERVICES_ACTIVE_DATABASE, SC_MANAGER_CONNECT);
    if (!scm) { m_status->setText("无法访问服务管理器"); return; }
    SC_HANDLE svc = OpenServiceW(scm, (const wchar_t*)name.utf16(), SERVICE_START);
    if (!svc) {
        m_status->setText("打开服务失败（可能需要管理员权限）");
    } else {
        if (StartServiceW(svc, 0, nullptr))
            m_status->setText("已发送启动请求: " + name);
        else
            m_status->setText("启动失败，错误码 " + QString::number(GetLastError()));
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    refreshServices();
#endif
}

void ServiceTab::stopService()
{
    int row = m_srv->currentRow();
    if (row < 0) { m_status->setText("请先选择服务"); return; }
    QString name = m_srv->item(row, 0)->text();
#ifdef Q_OS_WIN
    SC_HANDLE scm = OpenSCManager(nullptr, SERVICES_ACTIVE_DATABASE, SC_MANAGER_CONNECT);
    if (!scm) { m_status->setText("无法访问服务管理器"); return; }
    SC_HANDLE svc = OpenServiceW(scm, (const wchar_t*)name.utf16(),
                                 SERVICE_STOP | SERVICE_QUERY_STATUS);
    if (!svc) {
        m_status->setText("打开服务失败（可能需要管理员权限）");
    } else {
        SERVICE_STATUS ss;
        if (ControlService(svc, SERVICE_CONTROL_STOP, &ss))
            m_status->setText("已发送停止请求: " + name);
        else
            m_status->setText("停止失败，错误码 " + QString::number(GetLastError()));
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    refreshServices();
#endif
}

void ServiceTab::refreshTasks()
{
    m_task->setRowCount(0);
    QProcess p;
    p.start("schtasks", {"/query", "/fo", "csv", "/nh"});
    if (!p.waitForFinished(5000)) { m_status->setText("schtasks 查询失败"); return; }
    QStringList lines = QString::fromLocal8Bit(p.readAllStandardOutput()).split('\n',
                                                 Qt::SkipEmptyParts);
    for (QString line : lines) {
        line = line.trimmed();
        if (line.startsWith('"')) line = line.mid(1);
        if (line.endsWith('"')) line.chop(1);
        QStringList f = line.split("\",\"");
        if (f.size() < 3) continue;
        int row = m_task->rowCount();
        m_task->insertRow(row);
        m_task->setItem(row, 0, new QTableWidgetItem(f.value(0)));
        m_task->setItem(row, 1, new QTableWidgetItem(f.value(1)));
        m_task->setItem(row, 2, new QTableWidgetItem(f.value(2)));
    }
    m_status->setText(QString("计划任务共 %1 条").arg(m_task->rowCount()));
}