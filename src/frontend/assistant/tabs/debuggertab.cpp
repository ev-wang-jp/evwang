#define _WIN32_WINNT 0x0A00
#include "debuggertab.h"
#include <QLineEdit>
#include <QPushButton>
#include <QTextEdit>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QMessageBox>
#include <QDateTime>
#include <QDebug>
#include <QRegularExpression>
#include <QMetaObject>
#include <QCoreApplication>
#include <functional>

#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#endif

namespace {

#ifdef Q_OS_WIN
const char *eventKind(DWORD code)
{
    switch (code) {
    case EXCEPTION_DEBUG_EVENT:       return "异常";
    case CREATE_THREAD_DEBUG_EVENT:   return "创建线程";
    case CREATE_PROCESS_DEBUG_EVENT:  return "创建进程";
    case EXIT_THREAD_DEBUG_EVENT:     return "线程退出";
    case EXIT_PROCESS_DEBUG_EVENT:    return "进程退出";
    case LOAD_DLL_DEBUG_EVENT:        return "加载DLL";
    case UNLOAD_DLL_DEBUG_EVENT:      return "卸载DLL";
    case OUTPUT_DEBUG_STRING_EVENT:   return "调试输出";
    case RIP_EVENT:                   return "RIP";
    default:                          return "未知";
    }
}

QString exName(DWORD code)
{
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION:          return "EXCEPTION_ACCESS_VIOLATION(0xC0000005)";
    case EXCEPTION_BREAKPOINT:                return "EXCEPTION_BREAKPOINT(0x80000003)";
    case EXCEPTION_ILLEGAL_INSTRUCTION:       return "ILLEGAL_INSTRUCTION(0xC000001D)";
    case EXCEPTION_PRIV_INSTRUCTION:          return "PRIV_INSTRUCTION(0xC0000096)";
    case EXCEPTION_INT_DIVIDE_BY_ZERO:        return "DIVIDE_BY_ZERO(0xC0000094)";
    case EXCEPTION_SINGLE_STEP:               return "SINGLE_STEP(0x80000004)";
    case EXCEPTION_GUARD_PAGE:                return "GUARD_PAGE(0x80000001)";
    case EXCEPTION_DATATYPE_MISALIGNMENT:     return "DATATYPE_MISALIGNMENT(0x80000002)";
    default:                                  return QString("异常码=0x%1").arg(code, 8, 16, QLatin1Char('0'));
    }
}
#endif

} // namespace

DebuggerTab::DebuggerTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

#ifdef Q_OS_WIN
    root->addWidget(buildControlPanel());

    // 事件日志
    m_log = new QTextEdit();
    m_log->setReadOnly(true);
    m_log->setStyleSheet(
        "QTextEdit{background:#101418;color:#d5dbe3;"
        "font-family:'Consolas','Courier New';font-size:13px;}");
    root->addWidget(m_log, 1);

    logEvent("动态调试器就绪。输入进程 PID 后点击『附加』。");
#else
    auto *l = new QLabel("动态调试功能仅支持 Windows 平台。");
    l->setStyleSheet("color:#c55;font-size:14px;");
    root->addWidget(l);
#endif
}

DebuggerTab::~DebuggerTab()
{
    m_debugging = false;
    if (m_worker.joinable()) m_worker.join();
}

QWidget *DebuggerTab::buildControlPanel()
{
    auto *panel = new QWidget();
    auto *g = new QGridLayout(panel);
    g->setContentsMargins(0, 0, 0, 0);

    // 行0：附加区
    g->addWidget(new QLabel("PID:"), 0, 0);
    m_pidEdit = new QLineEdit();
    m_pidEdit->setPlaceholderText("目标进程 PID");
    m_pidEdit->setFixedWidth(110);
    g->addWidget(m_pidEdit, 0, 1);
    m_attachBtn = new QPushButton("附加");
    m_detachBtn = new QPushButton("分离");
    m_detachBtn->setEnabled(false);
    m_resumeBtn = new QPushButton("继续");
    m_resumeBtn->setEnabled(false);
    m_stepBtn = new QPushButton("单步");
    m_stepBtn->setEnabled(false);
    g->addWidget(m_attachBtn, 0, 2);
    g->addWidget(m_detachBtn, 0, 3);
    g->addWidget(m_resumeBtn, 0, 4);
    g->addWidget(m_stepBtn, 0, 5);

    // 行1：内存访问
    g->addWidget(new QLabel("地址:"), 1, 0);
    m_addrEdit = new QLineEdit();
    m_addrEdit->setPlaceholderText("0x401000");
    g->addWidget(m_addrEdit, 1, 1);
    m_readBtn = new QPushButton("读内存");
    m_readBtn->setEnabled(false);
    g->addWidget(m_readBtn, 1, 2);
    g->addWidget(new QLabel("字节:"), 1, 3);
    m_valueEdit = new QLineEdit();
    m_valueEdit->setPlaceholderText("CC(软断点)或字节串");
    g->addWidget(m_valueEdit, 1, 4);
    m_writeBtn = new QPushButton("写内存");
    m_writeBtn->setEnabled(false);
    m_bpBtn = new QPushButton("设断点");
    m_bpBtn->setEnabled(false);
    m_unbpBtn = new QPushButton("恢复断点");
    m_unbpBtn->setEnabled(false);
    g->addWidget(m_writeBtn, 1, 5);
    g->addWidget(m_bpBtn, 1, 6);
    g->addWidget(m_unbpBtn, 1, 7);

    connect(m_attachBtn, &QPushButton::clicked, this, &DebuggerTab::attachProcess);
    connect(m_detachBtn, &QPushButton::clicked, this, &DebuggerTab::detachProcess);
    connect(m_resumeBtn, &QPushButton::clicked, this, &DebuggerTab::resumeDebug);
    connect(m_stepBtn, &QPushButton::clicked, this, &DebuggerTab::stepDebug);
    connect(m_readBtn, &QPushButton::clicked, this, &DebuggerTab::readMemory);
    connect(m_writeBtn, &QPushButton::clicked, this, &DebuggerTab::writeMemory);
    connect(m_bpBtn, &QPushButton::clicked, this, &DebuggerTab::setBreakpoint);
    connect(m_unbpBtn, &QPushButton::clicked, this, &DebuggerTab::clearBreakpoint);
    return panel;
}

void DebuggerTab::logEvent(const QString &line)
{
    if (!m_log) return;
    QString ts = QDateTime::currentDateTime().toString("HH:mm:ss.zzz");
    m_log->append(QString("[%1] %2").arg(ts, line));
}

#ifdef Q_OS_WIN
namespace {
// 后台调试循环：阻塞式等待调试事件
void debugLoop(DWORD pid, std::atomic<bool> &running,
               const std::function<void(const QString &)> &emitLine)
{
    DEBUG_EVENT de;
    bool first = true;
    while (running && WaitForDebugEvent(&de, 1000)) {
        QString line;
        if (first) {
            line = QString("== 已附加进程 %1 (PID=%2) ==").arg(de.dwProcessId, 0, 10);
            first = false;
        }
        switch (de.dwDebugEventCode) {
        case CREATE_PROCESS_DEBUG_EVENT: {
            line += QString("创建进程 PID=%1").arg(de.dwProcessId, 0, 10);
            if (de.u.CreateProcessInfo.hFile)
                CloseHandle(de.u.CreateProcessInfo.hFile);
            break;
        }
        case CREATE_THREAD_DEBUG_EVENT:
            line += QString("创建线程 TID=%1").arg(de.dwThreadId, 0, 10);
            break;
        case LOAD_DLL_DEBUG_EVENT: {
            line += QString("加载DLL @0x%1")
                        .arg(quintptr(de.u.LoadDll.lpBaseOfDll), 8, 16, QLatin1Char('0'));
            break;
        }
        case UNLOAD_DLL_DEBUG_EVENT:
            line += QString("卸载DLL @0x%1")
                        .arg(quintptr(de.u.UnloadDll.lpBaseOfDll), 8, 16, QLatin1Char('0'));
            break;
        case EXCEPTION_DEBUG_EVENT: {
            auto record = de.u.Exception.ExceptionRecord;
            line += QString("异常 %1 (地址=0x%2)")
                        .arg(exName(record.ExceptionCode))
                        .arg(quintptr(record.ExceptionAddress), 8, 16, QLatin1Char('0'));
            break;
        }
        case EXIT_PROCESS_DEBUG_EVENT:
            line += QString("进程退出 code=%1").arg((unsigned)de.u.ExitProcess.dwExitCode);
            running = false;
            break;
        case EXIT_THREAD_DEBUG_EVENT:
            line += QString("线程退出 TID=%1").arg(de.dwThreadId, 0, 10);
            break;
        case OUTPUT_DEBUG_STRING_EVENT:
            line += QString("调试输出 @0x%1")
                        .arg(quintptr(de.u.DebugString.lpDebugStringData), 8, 16, QLatin1Char('0'));
            break;
        case RIP_EVENT:
            line += "RIP 事件";
            break;
        default:
            line += eventKind(de.dwDebugEventCode);
        }

        if (emitLine) emitLine(line);

        // 恢复运行
        ContinueDebugEvent(de.dwProcessId, de.dwThreadId, DBG_CONTINUE);
    }
    running = false;
}
}
#endif

void DebuggerTab::attachProcess()
{
#ifdef Q_OS_WIN
    if (m_debugging) return;
    bool ok = false;
    DWORD pid = m_pidEdit->text().trimmed().toUInt(&ok, 10);
    if (!ok || pid == 0) {
        QMessageBox::warning(this, "附加", "请输入有效的进程 PID。");
        return;
    }
    if (!DebugActiveProcess(pid)) {
        QMessageBox::warning(this, "附加",
                             QString("附加失败，错误码=%1（可能权限不足或进程不存在）")
                                 .arg(GetLastError()));
        return;
    }
    m_debugging = true;
    m_worker = std::thread(debugLoop, pid, std::ref(m_debugging),
                           [this](const QString &line) {
        QMetaObject::invokeMethod(this, [this, line] {
            logEvent(line);
        }, Qt::QueuedConnection);
    });
    m_attachBtn->setEnabled(false);
    m_detachBtn->setEnabled(true);
    m_resumeBtn->setEnabled(true);
    m_stepBtn->setEnabled(true);
    m_readBtn->setEnabled(true);
    m_writeBtn->setEnabled(true);
    m_bpBtn->setEnabled(true);
    m_unbpBtn->setEnabled(true);
    logEvent("已请求附加进程 " + QString::number(pid));
#else
    logEvent("当前平台不支持动态调试。");
#endif
}

void DebuggerTab::detachProcess()
{
#ifdef Q_OS_WIN
    if (!m_debugging) return;
    bool ok = false;
    DWORD pid = m_pidEdit->text().trimmed().toUInt(&ok, 10);
    m_debugging = false;
    if (m_worker.joinable()) m_worker.join();
    if (ok && pid) DebugActiveProcessStop(pid);
    m_attachBtn->setEnabled(true);
    m_detachBtn->setEnabled(false);
    m_resumeBtn->setEnabled(false);
    m_stepBtn->setEnabled(false);
    m_readBtn->setEnabled(false);
    m_writeBtn->setEnabled(false);
    m_bpBtn->setEnabled(false);
    m_unbpBtn->setEnabled(false);
    logEvent("已分离进程。");
#else
    logEvent("当前平台不支持动态调试。");
#endif
}

void DebuggerTab::resumeDebug()
{
#ifdef Q_OS_WIN
    // 当前实现中事件已自动 DBG_CONTINUE 恢复，此处仅提示
    logEvent("继续运行（事件默认自动恢复，Ctrl 无等待）");
#else
    Q_UNUSED(this);
#endif
}

void DebuggerTab::stepDebug()
{
#ifdef Q_OS_WIN
    // 单步依赖设置 TF 标志后再继续；此处给出提示占位
    logEvent("单步：请结合所在线程上下文实现（当前为自动继续模型）。");
#else
    Q_UNUSED(this);
#endif
}

void DebuggerTab::readMemory()
{
#ifdef Q_OS_WIN
    bool ok = false;
    bool pidOk = false;
    quintptr addr = m_addrEdit->text().trimmed().toULongLong(&ok, 0);
    DWORD pid = m_pidEdit->text().trimmed().toUInt(&pidOk, 10);
    if (!ok || !pidOk) { logEvent("读内存：地址或 PID 无效。"); return; }
    HANDLE hp = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!hp) { logEvent(QString("读内存：OpenProcess 失败=%1").arg(GetLastError())); return; }
    unsigned char buf[16] = {};
    SIZE_T read = 0;
    if (ReadProcessMemory(hp, LPCVOID(addr), buf, sizeof(buf), &read)) {
        QString hex;
        for (SIZE_T i = 0; i < read; ++i)
            hex += QString("%1 ").arg(buf[i], 2, 16, QLatin1Char('0'));
        logEvent(QString("读 0x%1 (%2字节): %3")
                     .arg(addr, 8, 16, QLatin1Char('0')).arg(read).arg(hex.trimmed()));
    } else {
        logEvent(QString("读 0x%1 失败，错误=%2").arg(addr, 8, 16, QLatin1Char('0')).arg(GetLastError()));
    }
    CloseHandle(hp);
#else
    logEvent("当前平台不支持动态调试。");
#endif
}

void DebuggerTab::writeMemory()
{
#ifdef Q_OS_WIN
    bool ok = false;
    bool pidOk = false;
    quintptr addr = m_addrEdit->text().trimmed().toULongLong(&ok, 0);
    DWORD pid = m_pidEdit->text().trimmed().toUInt(&pidOk, 10);
    if (!ok || !pidOk) { logEvent("写内存：地址或 PID 无效。"); return; }
    // 解析 "CC" 或 "CC BB AA" 类型字节串
    QStringList parts = m_valueEdit->text().trimmed().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    if (parts.isEmpty()) { logEvent("写内存：未提供字节。"); return; }
    QVector<unsigned char> bytes;
    for (const QString &p : parts) {
        bool b = false;
        unsigned v = p.toUInt(&b, 16);
        if (!b || v > 0xFF) { logEvent("写内存：字节格式错误（16进制，如 CC CC）。"); return; }
        bytes.append((unsigned char)v);
    }
    HANDLE hp = OpenProcess(PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!hp) { logEvent(QString("写内存：OpenProcess 失败=%1").arg(GetLastError())); return; }
    SIZE_T wrote = 0;
    if (WriteProcessMemory(hp, LPVOID(addr), bytes.constData(), bytes.size(), &wrote)) {
        logEvent(QString("写 0x%1 (%2字节) 成功。").arg(addr, 8, 16, QLatin1Char('0')).arg(wrote));
    } else {
        logEvent(QString("写 0x%1 失败，错误=%2").arg(addr, 8, 16, QLatin1Char('0')).arg(GetLastError()));
    }
    CloseHandle(hp);
#else
    logEvent("当前平台不支持动态调试。");
#endif
}

void DebuggerTab::setBreakpoint()
{
#ifdef Q_OS_WIN
    bool ok = false;
    bool pidOk = false;
    quintptr addr = m_addrEdit->text().trimmed().toULongLong(&ok, 0);
    DWORD pid = m_pidEdit->text().trimmed().toUInt(&pidOk, 10);
    if (!ok || !pidOk) { logEvent("设断点：地址或 PID 无效。"); return; }
    HANDLE hp = OpenProcess(PROCESS_VM_WRITE | PROCESS_VM_READ | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!hp) { logEvent(QString("设断点：OpenProcess 失败=%1").arg(GetLastError())); return; }
    // 软断点：0xCC；先备份原字节到 QSettings-less（进程重附加后需手动恢复）
    unsigned char orig = 0;
    SIZE_T n = 0;
    ReadProcessMemory(hp, LPCVOID(addr), &orig, 1, &n);
    if (n == 1 && WriteProcessMemory(hp, LPVOID(addr), "\xCC", 1, &n) && n == 1)
        logEvent(QString("断点已设置 @0x%1（原字节 0x%2，停机时请手动恢复）。")
                     .arg(addr, 8, 16, QLatin1Char('0'))
                     .arg(orig, 2, 16, QLatin1Char('0')));
    else
        logEvent(QString("设断点 @0x%1 失败，错误=%2")
                     .arg(addr, 8, 16, QLatin1Char('0')).arg(GetLastError()));
    CloseHandle(hp);
#else
    logEvent("当前平台不支持动态调试。");
#endif
}

void DebuggerTab::clearBreakpoint()
{
#ifdef Q_OS_WIN
    bool ok = false;
    bool pidOk = false;
    quintptr addr = m_addrEdit->text().trimmed().toULongLong(&ok, 0);
    DWORD pid = m_pidEdit->text().trimmed().toUInt(&pidOk, 10);
    if (!ok || !pidOk) { logEvent("恢复断点：地址或 PID 无效。"); return; }
    HANDLE hp = OpenProcess(PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!hp) { logEvent(QString("恢复断点：OpenProcess 失败=%1").arg(GetLastError())); return; }
    SIZE_T n = 0;
    if (WriteProcessMemory(hp, LPVOID(addr), "\x00", 1, &n) && n == 1)
        logEvent(QString("已将 0x%1 的首字节恢复为 0x00（若原字节非00请重新写回）。")
                     .arg(addr, 8, 16, QLatin1Char('0')));
    else
        logEvent(QString("恢复断点 @0x%1 失败，错误=%2")
                     .arg(addr, 8, 16, QLatin1Char('0')).arg(GetLastError()));
    CloseHandle(hp);
#else
    logEvent("当前平台不支持动态调试。");
#endif
}