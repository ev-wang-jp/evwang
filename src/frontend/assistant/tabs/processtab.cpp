#include "processtab.h"
#include "platform/platforminfo.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QSplitter>
#include <QHeaderView>
#include <QDialog>
#include <QFileDialog>
#include <QFormLayout>
#include <QMessageBox>
#include <QColor>
#include <QFile>
#include <QTextStream>
#include <QDateTime>
#include <QTimer>
#include <QDebug>
#include <QGuiApplication>
#include <QClipboard>

#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#endif

ProcessTab::ProcessTab(PlatformInfo *platform, QWidget *parent)
    : QWidget(parent)
    , m_platform(platform)
    , m_cpuTimer(new QTimer(this))
{
    setupUI();
    refreshProcessList();
    // CPU 占用每隔 2s 自动刷新——仅当"系统/进程"tab 处于可见状态时运行，
    // 隐藏时由 showEvent/hideEvent 暂停，避免后台持续枚举全进程导致全局卡顿
    connect(m_cpuTimer, &QTimer::timeout, this, &ProcessTab::refreshCpuTop);
}

void ProcessTab::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refreshCpuTop();          // 可见时立即采样一次
    m_cpuTimer->start(2000);  // 再周期刷新
}

void ProcessTab::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    m_cpuTimer->stop();       // 隐藏时不跑，降低后台 CPU 占用与卡顿
}

ProcessTab::~ProcessTab()
{
    m_cpuTimer->stop();
}

void ProcessTab::setupUI()
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(8, 8, 8, 8);

    // ======== 进程列表 ========
    auto *processGroup = new QGroupBox("进程列表");
    auto *processLayout = new QVBoxLayout(processGroup);

    m_processTable = new QTableWidget(0, 9);
    m_processTable->setHorizontalHeaderLabels({
        "PID", "进程名", "线程数", "句柄数", "优先级", "架构", "会话", "命令行", "内存"
    });
    m_processTable->horizontalHeader()->setStretchLastSection(true);
    m_processTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_processTable->horizontalHeader()->setMinimumSectionSize(60);
    m_processTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_processTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_processTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_processTable->setAlternatingRowColors(true);
    m_processTable->verticalHeader()->setVisible(false);
    m_processTable->setSortingEnabled(true);
    connect(m_processTable, &QTableWidget::cellClicked,
            this, &ProcessTab::onProcessClicked);
    connect(m_processTable, &QTableWidget::cellDoubleClicked,
            this, &ProcessTab::onProcessDoubleClicked);

    m_refreshBtn = new QPushButton("刷新进程列表");
    connect(m_refreshBtn, &QPushButton::clicked, this, &ProcessTab::refreshProcessList);

    m_exportBtn = new QPushButton("导出表格(CSV)");
    connect(m_exportBtn, &QPushButton::clicked, this, &ProcessTab::exportTable);

    m_statusLabel = new QLabel;

    processLayout->addWidget(m_processTable);
    auto *bottomRow = new QHBoxLayout();
    bottomRow->addWidget(m_statusLabel);
    bottomRow->addStretch();
    bottomRow->addWidget(m_exportBtn);
    bottomRow->addWidget(m_refreshBtn);
    processLayout->addLayout(bottomRow);

    // ======== CPU 占用 TOP10 ========
    auto *cpuGroup = new QGroupBox("CPU 占用 TOP10 (每 2 秒刷新)");
    auto *cpuLayout = new QVBoxLayout(cpuGroup);
    m_cpuTitle = new QLabel("正在统计…");
    m_cpuTopTable = new QTableWidget(0, 3);
    m_cpuTopTable->setHorizontalHeaderLabels({"排名", "进程名", "CPU 占用"});
    m_cpuTopTable->horizontalHeader()->setStretchLastSection(true);
    m_cpuTopTable->horizontalHeader()->setMinimumSectionSize(70);
    m_cpuTopTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_cpuTopTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_cpuTopTable->setAlternatingRowColors(true);
    m_cpuTopTable->verticalHeader()->setVisible(false);
    m_cpuTopTable->setSortingEnabled(false);
    connect(m_cpuTopTable, &QTableWidget::cellDoubleClicked,
            this, &ProcessTab::onProcessDoubleClicked);
    int topHeights = m_cpuTopTable->horizontalHeader()->height()
                     + 11 * m_cpuTopTable->verticalHeader()->defaultSectionSize();
    m_cpuTopTable->setFixedHeight(topHeights + 20);
    cpuLayout->addWidget(m_cpuTitle);
    cpuLayout->addWidget(m_cpuTopTable);

    mainLayout->addWidget(processGroup, 1);
    mainLayout->addWidget(cpuGroup, 0);
}

void ProcessTab::refreshProcessList()
{
    int sortCol = -1;
    Qt::SortOrder sortOrder = Qt::AscendingOrder;
    if (m_processTable->horizontalHeader()->sortIndicatorSection() >= 0) {
        sortCol = m_processTable->horizontalHeader()->sortIndicatorSection();
        sortOrder = m_processTable->horizontalHeader()->sortIndicatorOrder();
    }
    m_processTable->setSortingEnabled(false);
    m_processTable->setRowCount(0);

    auto processes = m_platform->getProcessList();
    m_statusLabel->setText(QString("共 %1 个进程    |    双击打开操作窗口").arg(processes.size()));

    for (const auto &proc : processes) {
        int row = m_processTable->rowCount();
        m_processTable->insertRow(row);

        auto *pidItem = new QTableWidgetItem();
        pidItem->setData(Qt::DisplayRole, proc.pid);
        m_processTable->setItem(row, 0, pidItem);

        m_processTable->setItem(row, 1, new QTableWidgetItem(proc.name));

        auto *tcItem = new QTableWidgetItem();
        tcItem->setData(Qt::DisplayRole, proc.threadCount);
        m_processTable->setItem(row, 2, tcItem);

        auto *hcItem = new QTableWidgetItem();
        hcItem->setData(Qt::DisplayRole, proc.handleCount);
        m_processTable->setItem(row, 3, hcItem);

        m_processTable->setItem(row, 4, new QTableWidgetItem(QString::number(proc.priority)));

        m_processTable->setItem(row, 5, new QTableWidgetItem(proc.is64Bit ? "64位" : "32位"));

        m_processTable->setItem(row, 6, new QTableWidgetItem(QString::number(proc.sessionId)));

        m_processTable->setItem(row, 7, new QTableWidgetItem(proc.commandLine));

        auto *memItem = new QTableWidgetItem();
        memItem->setData(Qt::DisplayRole, proc.memoryBytes);
        m_processTable->setItem(row, 8, memItem);
    }

    // 格式化内存列
    for (int r = 0; r < m_processTable->rowCount(); ++r) {
        auto *item = m_processTable->item(r, 8);
        if (!item) continue;
        qint64 bytes = item->data(Qt::DisplayRole).toLongLong();
        if (bytes >= 1024 * 1024 * 1024) {
            item->setText(QString::asprintf("%.2f GB", bytes / (1024.0 * 1024.0 * 1024.0)));
        } else if (bytes >= 1024 * 1024) {
            item->setText(QString::asprintf("%.2f MB", bytes / (1024.0 * 1024.0)));
        } else if (bytes >= 1024) {
            item->setText(QString::asprintf("%.2f KB", bytes / 1024.0));
        } else {
            item->setText(QString("%1 B").arg(bytes));
        }
    }

    m_processTable->setSortingEnabled(true);
    if (sortCol >= 0)
        m_processTable->sortItems(sortCol, sortOrder);

    m_processTable->resizeColumnsToContents();
    // 刷新后也顺带更新 CPU 占用
    refreshCpuTop();
}

// ===================================================================
//  单击：仅作占位（详情已在双击弹窗内，单击无需处理）
// ===================================================================
void ProcessTab::onProcessClicked(int /*row*/, int /*col*/)
{
}

// ===================================================================
//  CPU 占用 TOP10
// ===================================================================
void ProcessTab::refreshCpuTop()
{
    auto list = m_platform->getProcessCpuUsage();
    if (list.isEmpty()) {
        m_cpuTitle->setText("正在统计 CPU 占用…(首次采样，稍后出结果)");
    } else {
        m_cpuTitle->setText(QString("统计到 %1 个进程的 CPU 占用").arg(list.size()));
    }

    const int n = qMin(10, list.size());
    m_cpuTopTable->setRowCount(n);
    for (int i = 0; i < n; ++i) {
        const auto &p = list.at(i);
        auto *rankItem = new QTableWidgetItem(QString::number(i + 1));
        rankItem->setData(Qt::UserRole, p.pid);   // 供双击跳转
        auto *nameItem = new QTableWidgetItem(p.name);
        QTableWidgetItem *cpuItem = new QTableWidgetItem(QString::asprintf("%.1f %%", p.cpuPercent));
        cpuItem->setData(Qt::UserRole, p.pid);
        m_cpuTopTable->setItem(i, 0, rankItem);
        m_cpuTopTable->setItem(i, 1, nameItem);
        m_cpuTopTable->setItem(i, 2, cpuItem);
        if (p.cpuPercent >= 50.0)
            cpuItem->setForeground(QColor(220, 38, 38));
        else if (p.cpuPercent >= 20.0)
            cpuItem->setForeground(QColor(217, 119, 6));
    }
}

// ===================================================================
//  导出进程表格为 CSV
// ===================================================================
void ProcessTab::exportTable()
{
    const QString defaultName =
        QDateTime::currentDateTime().toString("进程列表_yyyyMMdd_hhmmss.csv");
    const QString fileName = QFileDialog::getSaveFileName(
        this, "导出进程表格", defaultName, "CSV 文件 (*.csv);;所有文件 (*.*)");
    if (fileName.isEmpty())
        return;

    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "导出失败",
                             QString("无法写入文件:\n%1").arg(file.errorString()));
        return;
    }

    QTextStream out(&file);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    out.setCodec("UTF-8");
#endif
    // 用 BOM 标记，方便 Excel 直接打开中文不乱码
    out << QChar(0xFEFF);

    // 表头
    QStringList headers;
    for (int c = 0; c < m_processTable->columnCount(); ++c)
        headers << m_processTable->horizontalHeaderItem(c)->text();
    out << headers.join(",") << "\n";

    // 数据
    auto escape = [](const QString &s) -> QString {
        QString t = s;
        t.replace("\"", "\"\"");
        if (t.contains(',') || t.contains('"') || t.contains('\n'))
            return "\"" + t + "\"";
        return t;
    };

    for (int r = 0; r < m_processTable->rowCount(); ++r) {
        QStringList row;
        for (int c = 0; c < m_processTable->columnCount(); ++c) {
            QTableWidgetItem *item = m_processTable->item(r, c);
            row << escape(item ? item->text() : QString());
        }
        out << row.join(",") << "\n";
    }

    file.close();
    m_statusLabel->setText(QString("已导出 %1 行到:\n%2")
                               .arg(m_processTable->rowCount()).arg(fileName));
}

// ===================================================================
//  双击：打开进程操作窗口
// ===================================================================
void ProcessTab::onProcessDoubleClicked(int row, int /*col*/)
{
    QTableWidget *table = qobject_cast<QTableWidget*>(sender());
    if (!table)
        table = m_processTable;

    QTableWidgetItem *pidItem = table->item(row, 0);
    if (!pidItem) return;

    int pid = 0;
    QString name;
    if (table == m_cpuTopTable) {
        // CPU 表：PID 存在 UserRole
        pid = pidItem->data(Qt::UserRole).toInt();
        QTableWidgetItem *nameItem = table->item(row, 1);
        name = nameItem ? nameItem->text() : QString("PID %1").arg(pid);
    } else {
        pid = pidItem->data(Qt::DisplayRole).toInt();
        QTableWidgetItem *nameItem = table->item(row, 1);
        name = nameItem ? nameItem->text() : QString("PID %1").arg(pid);
    }
    showProcessDialog(pid, name);
}

void ProcessTab::showProcessDialog(int pid, const QString &procName)
{
    auto *dlg = new QDialog(this);
    dlg->setWindowTitle(QString("进程操作 — %1 (PID: %2)").arg(procName).arg(pid));
    dlg->setMinimumSize(550, 450);
    dlg->setAttribute(Qt::WA_DeleteOnClose);

    auto *mainLayout = new QVBoxLayout(dlg);

    // ── 基本信息 ──
    auto *infoGroup = new QGroupBox("基本信息");
    auto *infoForm = new QFormLayout(infoGroup);

    // 可选中复制的标签（鼠标+键盘均可选中）
    QVector<QPair<QString, QLabel *>> infoValues;
    auto mk = [&](const QString &key, const QString &text) {
        auto *l = new QLabel(text);
        l->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        l->setFocusPolicy(Qt::StrongFocus);
        l->setWordWrap(true);
        infoValues.append({key, l});
        return l;
    };

    auto findProc = [&]() -> ProcessInfo {
        for (const auto &p : m_platform->getProcessList())
            if (p.pid == pid) return p;
        return {};
    };
    ProcessInfo proc = findProc();

    infoForm->addRow("PID:",     mk("PID", QString::number(pid)));
    infoForm->addRow("进程名:",   mk("进程名", procName));
    infoForm->addRow("命令行:",   mk("命令行", proc.commandLine));
    infoForm->addRow("线程数:",   mk("线程数", QString::number(proc.threadCount)));
    infoForm->addRow("句柄数:",   mk("句柄数", QString::number(proc.handleCount)));
    infoForm->addRow("优先级:",   mk("优先级", QString::number(proc.priority)));
    infoForm->addRow("架构:",     mk("架构", proc.is64Bit ? "64 位" : "32 位"));
    infoForm->addRow("会话ID:",   mk("会话ID", QString::number(proc.sessionId)));

    QString memStr;
    qint64 bytes = proc.memoryBytes;
    if (bytes >= 1024 * 1024 * 1024)
        memStr = QString::asprintf("%.2f GB", bytes / (1024.0 * 1024.0 * 1024.0));
    else if (bytes >= 1024 * 1024)
        memStr = QString::asprintf("%.2f MB", bytes / (1024.0 * 1024.0));
    else
        memStr = QString::asprintf("%.2f KB", bytes / 1024.0);
    infoForm->addRow("内存:",     mk("内存", memStr));

    mainLayout->addWidget(infoGroup);

    // ── 复制全部 ──
    auto *copyRow = new QHBoxLayout();
    auto *copyAllBtn = new QPushButton("复制全部信息");
    copyRow->addWidget(copyAllBtn);
    copyRow->addStretch();
    mainLayout->addLayout(copyRow);
    connect(copyAllBtn, &QPushButton::clicked, this, [procName, pid, infoValues]() {
        QStringList lines;
        lines << QString("进程: %1 (PID: %2)").arg(procName).arg(pid);
        for (const auto &kv : infoValues)
            lines << kv.first + ": " + kv.second->text();
        QGuiApplication::clipboard()->setText(lines.join("\n"));
    });

    // ── 操作按钮 ──
    auto *actionGroup = new QGroupBox("进程操作");
    auto *actionLayout = new QHBoxLayout(actionGroup);

    auto *killBtn = new QPushButton("结束进程");
    killBtn->setStyleSheet("QPushButton { color: #dc2626; font-weight: bold; }");
    auto *injectBtn = new QPushButton("注入 DLL");
    auto *refreshDetailBtn = new QPushButton("刷新信息");

    actionLayout->addWidget(killBtn);
    actionLayout->addWidget(injectBtn);
    actionLayout->addWidget(refreshDetailBtn);
    actionLayout->addStretch();
    mainLayout->addWidget(actionGroup);

    // ── 线程 & 模块 Tab ──
    auto *detailTabs = new QTabWidget();

    // 线程
    auto *dThreadTable = new QTableWidget(0, 3);
    dThreadTable->setHorizontalHeaderLabels({"线程ID", "优先级", "状态"});
    dThreadTable->horizontalHeader()->setStretchLastSection(true);
    dThreadTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    dThreadTable->setAlternatingRowColors(true);
    dThreadTable->verticalHeader()->setVisible(false);
    detailTabs->addTab(dThreadTable, "线程");

    // 模块
    auto *dModuleTable = new QTableWidget(0, 3);
    dModuleTable->setHorizontalHeaderLabels({"模块名", "路径", "大小"});
    dModuleTable->horizontalHeader()->setStretchLastSection(true);
    dModuleTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    dModuleTable->setAlternatingRowColors(true);
    dModuleTable->verticalHeader()->setVisible(false);
    detailTabs->addTab(dModuleTable, "模块");

    mainLayout->addWidget(detailTabs);

    auto loadDetails = [=]() {
        dThreadTable->setRowCount(0);
        for (const auto &t : m_platform->getProcessThreads(pid)) {
            int r = dThreadTable->rowCount();
            dThreadTable->insertRow(r);
            auto *ti = new QTableWidgetItem();
            ti->setData(Qt::DisplayRole, t.threadId);
            dThreadTable->setItem(r, 0, ti);
            auto *pi = new QTableWidgetItem();
            pi->setData(Qt::DisplayRole, t.priority);
            dThreadTable->setItem(r, 1, pi);
            dThreadTable->setItem(r, 2, new QTableWidgetItem(t.state));
        }
        dThreadTable->resizeColumnsToContents();

        dModuleTable->setRowCount(0);
        for (const auto &m : m_platform->getProcessModules(pid)) {
            int r = dModuleTable->rowCount();
            dModuleTable->insertRow(r);
            dModuleTable->setItem(r, 0, new QTableWidgetItem(m.name));
            dModuleTable->setItem(r, 1, new QTableWidgetItem(m.path));
            QString sz;
            if (m.sizeBytes >= 1024 * 1024)
                sz = QString::asprintf("%.2f MB", m.sizeBytes / (1024.0 * 1024.0));
            else
                sz = QString::asprintf("%.2f KB", m.sizeBytes / 1024.0);
            dModuleTable->setItem(r, 2, new QTableWidgetItem(sz));
        }
        dModuleTable->resizeColumnsToContents();
    };
    loadDetails();

    // ── 关闭按钮 ──
    auto *closeBtn = new QPushButton("关闭");
    mainLayout->addWidget(closeBtn, 0, Qt::AlignRight);

    // ── 信号连接 ──
    connect(closeBtn, &QPushButton::clicked, dlg, &QDialog::close);

    connect(killBtn, &QPushButton::clicked, [=]() {
        auto reply = QMessageBox::question(dlg, "确认",
            QString("确定要结束进程 %1 (PID: %2) 吗？").arg(procName).arg(pid));
        if (reply != QMessageBox::Yes) return;
#ifdef Q_OS_WIN
        HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
        if (hProc) {
            if (TerminateProcess(hProc, 1)) {
                QMessageBox::information(dlg, "成功", "进程已结束。");
                dlg->close();
                refreshProcessList();
            } else {
                QMessageBox::warning(dlg, "失败", "无法结束该进程 (权限不足或被保护)。");
            }
            CloseHandle(hProc);
        } else {
            QMessageBox::warning(dlg, "失败", "无法打开进程 (权限不足)。");
        }
#endif
    });

    connect(injectBtn, &QPushButton::clicked, [=]() {
        QString dllPath = QFileDialog::getOpenFileName(dlg, "选择要注入的 DLL",
            QString(), "DLL 文件 (*.dll);;所有文件 (*.*)");
        if (dllPath.isEmpty()) return;

#ifdef Q_OS_WIN
        std::wstring wPath = dllPath.toStdWString();
        SIZE_T pathSize = (wPath.size() + 1) * sizeof(WCHAR);

        HANDLE hProc = OpenProcess(
            PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
            PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ,
            FALSE, pid);
        if (!hProc) {
            QMessageBox::warning(dlg, "失败", "无法打开目标进程。");
            return;
        }

        LPVOID remoteMem = VirtualAllocEx(hProc, nullptr, pathSize,
                                          MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!remoteMem) {
            QMessageBox::warning(dlg, "失败", "无法在目标进程中分配内存。");
            CloseHandle(hProc);
            return;
        }

        if (!WriteProcessMemory(hProc, remoteMem, wPath.c_str(), pathSize, nullptr)) {
            QMessageBox::warning(dlg, "失败", "无法写入 DLL 路径到目标进程。");
            VirtualFreeEx(hProc, remoteMem, 0, MEM_RELEASE);
            CloseHandle(hProc);
            return;
        }

        // 获取 kernel32!LoadLibraryW 地址（所有进程地址相同）
        auto *pLoadLibrary = (LPTHREAD_START_ROUTINE)GetProcAddress(
            GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW");
        if (!pLoadLibrary) {
            QMessageBox::warning(dlg, "失败", "无法找到 LoadLibraryW 地址。");
            VirtualFreeEx(hProc, remoteMem, 0, MEM_RELEASE);
            CloseHandle(hProc);
            return;
        }

        HANDLE hThread = CreateRemoteThread(hProc, nullptr, 0,
                                            pLoadLibrary, remoteMem, 0, nullptr);
        if (!hThread) {
            QMessageBox::warning(dlg, "失败", "无法创建远程线程。");
            VirtualFreeEx(hProc, remoteMem, 0, MEM_RELEASE);
            CloseHandle(hProc);
            return;
        }

        WaitForSingleObject(hThread, 5000);
        DWORD exitCode = 0;
        GetExitCodeThread(hThread, &exitCode);

        CloseHandle(hThread);
        VirtualFreeEx(hProc, remoteMem, 0, MEM_RELEASE);
        CloseHandle(hProc);

        if (exitCode)
            QMessageBox::information(dlg, "成功",
                QString("DLL 注入成功！\n\nLoadLibrary 返回: 0x%1").arg(exitCode, 8, 16, QChar('0')));
        else
            QMessageBox::warning(dlg, "失败", "DLL 注入失败 (LoadLibraryW 返回 NULL)。");
#endif
    });

    connect(refreshDetailBtn, &QPushButton::clicked, loadDetails);

    dlg->exec();
}