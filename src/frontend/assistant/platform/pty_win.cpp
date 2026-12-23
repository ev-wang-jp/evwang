#include "pty.h"

#include <QThread>
#include <QDebug>
#include <QProcessEnvironment>

#define _WIN32_WINNT  0x0A00
#include <windows.h>

typedef void *PseudoConsole;

#ifndef PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE
#define PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE 0x00020016
#endif

typedef HRESULT (WINAPI *PFN_CreatePseudoConsole)(COORD, HANDLE, HANDLE, DWORD, PseudoConsole *);
typedef void    (WINAPI *PFN_ClosePseudoConsole)(PseudoConsole);
typedef HRESULT (WINAPI *PFN_ResizePseudoConsole)(PseudoConsole, COORD);

typedef struct { STARTUPINFOW StartupInfo; void *lpAttributeList; } STARTUPINFOEXW_;

struct ConPtyInfo {
    HANDLE hPipeIn  = nullptr;
    HANDLE hPipeOut = nullptr;
    PseudoConsole hPC = nullptr;
    HANDLE hProcess = nullptr;
    QThread *m_thread = nullptr;
    bool m_running = false;
    class WinConPty *m_self = nullptr;
};

class WinConPty : public IPty
{
    Q_OBJECT

public:
    explicit WinConPty(QObject *parent = nullptr);
    ~WinConPty() override;

    bool start(const QString &program,
               const QStringList &args,
               const QProcessEnvironment &env = QProcessEnvironment(),
               int cols = 80, int rows = 24) override;
    void write(const QByteArray &data) override;
    void resize(int cols, int rows) override;
    bool isRunning() const override { return m_running; }
    void kill() override;

public slots:
    void onOutput(const QByteArray &data);
    void onReaderExit();

private:
    ConPtyInfo m_info;
    bool m_running = false;

    static DWORD WINAPI readerThread(LPVOID param);
};

WinConPty::WinConPty(QObject *parent) : IPty(parent)
{
    m_info.m_self = this;
}

WinConPty::~WinConPty()
{
    kill();
}

bool WinConPty::start(const QString &program,
                      const QStringList &args,
                      const QProcessEnvironment &env,
                      int cols, int rows)
{
    Q_UNUSED(env);
    if (m_running) return false;

    static HMODULE hK32 = GetModuleHandleW(L"kernel32.dll");
    if (!hK32) return false;

    PFN_CreatePseudoConsole  fnCreate  = (PFN_CreatePseudoConsole)GetProcAddress(hK32, "CreatePseudoConsole");
    PFN_ClosePseudoConsole   fnClose   = (PFN_ClosePseudoConsole)GetProcAddress(hK32, "ClosePseudoConsole");

    if (!fnCreate || !fnClose) {
        emit error(QStringLiteral("当前 Windows 版本不支持 ConPTY（需要 Win10 1809+）"));
        return false;
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    FreeConsole();

    HANDLE hPipeInRead  = nullptr, hPipeInWrite  = nullptr;
    HANDLE hPipeOutRead = nullptr, hPipeOutWrite = nullptr;

    if (!CreatePipe(&hPipeInRead,  &hPipeInWrite,  &sa, 0) ||
        !CreatePipe(&hPipeOutRead, &hPipeOutWrite, &sa, 0)) {
        emit error("创建管道失败"); return false;
    }
    SetHandleInformation(hPipeInWrite, HANDLE_FLAG_INHERIT, 0);

    COORD size{(SHORT)qMax(10, cols), (SHORT)qMax(5, rows)};

    PseudoConsole hPC = nullptr;
    HRESULT hr = fnCreate(size, hPipeInRead, hPipeOutWrite, 0, &hPC);

    if (FAILED(hr)) {
        CloseHandle(hPipeInRead); CloseHandle(hPipeInWrite);
        CloseHandle(hPipeOutRead); CloseHandle(hPipeOutWrite);
        emit error(QStringLiteral("CreatePseudoConsole 失败: 0x%1").arg((quint32)hr, 8, 16, QLatin1Char('0')));
        return false;
    }

    m_info.hPipeIn  = hPipeInWrite;
    m_info.hPipeOut = hPipeOutRead;
    m_info.hPC      = hPC;

    QString fullCmd = program;
    if (!args.isEmpty()) {
        fullCmd += " ";
        for (int i = 0; i < args.size(); ++i) {
            if (i > 0) fullCmd += " ";
            QString a = args.at(i);
            if (a.contains(' ') || a.contains('"')) {
                a.replace("\"", "\\\"");
                fullCmd += "\"" + a + "\"";
            } else {
                fullCmd += a;
            }
        }
    }
    QByteArray cmdUtf8 = fullCmd.toUtf8();
    wchar_t *cmdW = new wchar_t[cmdUtf8.size() + 1];
    MultiByteToWideChar(CP_UTF8, 0, cmdUtf8.constData(), -1, cmdW, cmdUtf8.size() + 1);

    typedef BOOL (WINAPI *PFN_InitializeProcThreadAttributeList)(LPPROC_THREAD_ATTRIBUTE_LIST, DWORD, DWORD, PSIZE_T);
    typedef BOOL (WINAPI *PFN_UpdateProcThreadAttribute)(LPPROC_THREAD_ATTRIBUTE_LIST, DWORD, DWORD, PVOID, SIZE_T, PVOID, PSIZE_T);
    typedef void (WINAPI *PFN_DeleteProcThreadAttributeList)(LPPROC_THREAD_ATTRIBUTE_LIST);

    PFN_InitializeProcThreadAttributeList fnInit =
        (PFN_InitializeProcThreadAttributeList)GetProcAddress(hK32, "InitializeProcThreadAttributeList");
    PFN_UpdateProcThreadAttribute fnUpdate =
        (PFN_UpdateProcThreadAttribute)GetProcAddress(hK32, "UpdateProcThreadAttribute");
    PFN_DeleteProcThreadAttributeList fnDel =
        (PFN_DeleteProcThreadAttributeList)GetProcAddress(hK32, "DeleteProcThreadAttributeList");

    if (!fnInit || !fnUpdate || !fnDel) {
        delete[] cmdW;
        fnClose(hPC);
        CloseHandle(hPipeInWrite); CloseHandle(hPipeOutRead);
        emit error("系统不支持进程属性列表 API");
        return false;
    }

    SIZE_T attrSize = 0;
    fnInit(nullptr, 1, 0, &attrSize);
    LPPROC_THREAD_ATTRIBUTE_LIST pAttr =
        (LPPROC_THREAD_ATTRIBUTE_LIST)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, attrSize);
    if (!pAttr || !fnInit(pAttr, 1, 0, &attrSize)) {
        delete[] cmdW;
        fnClose(hPC);
        CloseHandle(hPipeInWrite); CloseHandle(hPipeOutRead);
        emit error("初始化进程属性列表失败");
        return false;
    }
    fnUpdate(pAttr, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
             hPC, sizeof(hPC), nullptr, nullptr);

    STARTUPINFOEXW_ siEx{};
    siEx.StartupInfo.cb = sizeof(siEx);
    siEx.lpAttributeList = pAttr;
    siEx.StartupInfo.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    siEx.StartupInfo.hStdInput  = hPipeInRead;
    siEx.StartupInfo.hStdOutput = hPipeOutWrite;
    siEx.StartupInfo.hStdError  = hPipeOutWrite;
    siEx.StartupInfo.wShowWindow = SW_HIDE;

    PROCESS_INFORMATION pi{};
    bool ok = CreateProcessW(nullptr, cmdW, nullptr, nullptr, FALSE,
                             EXTENDED_STARTUPINFO_PRESENT,
                             nullptr, nullptr,
                             (LPSTARTUPINFOW)&siEx, &pi);

    CloseHandle(hPipeInRead);
    CloseHandle(hPipeOutWrite);
    if (!ok) {
        DWORD err = GetLastError();
        fnDel(pAttr);
        HeapFree(GetProcessHeap(), 0, pAttr);
        delete[] cmdW;
        fnClose(hPC);
        CloseHandle(hPipeInWrite); CloseHandle(hPipeOutRead);
        emit error(QStringLiteral("CreateProcess 失败: %1").arg(err));
        return false;
    }
    fnDel(pAttr);
    HeapFree(GetProcessHeap(), 0, pAttr);
    delete[] cmdW;

    m_info.hProcess = pi.hProcess;
    CloseHandle(pi.hThread);

    m_running = true;
    m_info.m_running = true;
    m_info.m_thread = QThread::create(readerThread, &m_info);
    m_info.m_thread->start();
    return true;
}

DWORD WINAPI WinConPty::readerThread(LPVOID param)
{
    auto *info = (ConPtyInfo *)param;
    BYTE buf[4096];
    DWORD bytesRead;

    QByteArray pending;
    auto flushPending = [&]() {
        if (!pending.isEmpty()) {
            QMetaObject::invokeMethod(info->m_self, "onOutput", Qt::QueuedConnection,
                                      Q_ARG(QByteArray, pending));
            pending.clear();
        }
    };

    while (info->m_running && info->hPipeOut) {
        BOOL ok = ReadFile(info->hPipeOut, buf, sizeof(buf), &bytesRead, nullptr);
        if (!ok) break;
        if (!bytesRead) break;

        pending.append((char *)buf, bytesRead);

        if (pending.size() >= 1024) {
            flushPending();
        } else {
            Sleep(2);
            flushPending();
        }
    }

    flushPending();
    QMetaObject::invokeMethod(info->m_self, "onReaderExit", Qt::QueuedConnection);
    return 0;
}

void WinConPty::onOutput(const QByteArray &data)
{
    if (!data.isEmpty())
        emit output(data);
}

void WinConPty::onReaderExit()
{
    if (!m_running) return;
    m_running = false;

    PFN_ClosePseudoConsole fnClose =
        (PFN_ClosePseudoConsole)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "ClosePseudoConsole");

    DWORD exitCode = 0;
    if (m_info.hProcess) {
        GetExitCodeProcess(m_info.hProcess, &exitCode);
        TerminateProcess(m_info.hProcess, 0);
        WaitForSingleObject(m_info.hProcess, 1000);
        CloseHandle(m_info.hProcess);
        m_info.hProcess = nullptr;
    }
    if (m_info.hPipeIn)  { CloseHandle(m_info.hPipeIn);  m_info.hPipeIn  = nullptr; }
    if (m_info.hPipeOut) { CloseHandle(m_info.hPipeOut); m_info.hPipeOut = nullptr; }
    if (m_info.hPC) {
        if (fnClose) fnClose(m_info.hPC);
        m_info.hPC = nullptr;
    }
    if (m_info.m_thread) {
        delete m_info.m_thread;
        m_info.m_thread = nullptr;
    }
    emit finished((int)exitCode);
}

void WinConPty::write(const QByteArray &data)
{
    if (!m_info.hPipeIn || !m_running) return;
    DWORD written = 0;
    WriteFile(m_info.hPipeIn, data.constData(), data.size(), &written, nullptr);
}

void WinConPty::resize(int cols, int rows)
{
    if (!m_info.hPC) return;
    PFN_ResizePseudoConsole fnResize =
        (PFN_ResizePseudoConsole)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "ResizePseudoConsole");
    if (fnResize) {
        COORD c{(SHORT)cols, (SHORT)rows};
        fnResize(m_info.hPC, c);
    }
}

void WinConPty::kill()
{
    if (!m_running) return;
    m_running = false;
    m_info.m_running = false;

    if (m_info.hProcess) {
        TerminateProcess(m_info.hProcess, 0);
    }
    if (m_info.hPipeIn) { WriteFile(m_info.hPipeIn, nullptr, 0, nullptr, nullptr); }

    if (m_info.hPipeOut) { CloseHandle(m_info.hPipeOut); m_info.hPipeOut = nullptr; }

    if (m_info.m_thread) {
        m_info.m_thread->wait(100);
        delete m_info.m_thread;
        m_info.m_thread = nullptr;
    }

    PFN_ClosePseudoConsole fnClose =
        (PFN_ClosePseudoConsole)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "ClosePseudoConsole");

    if (m_info.hProcess) { CloseHandle(m_info.hProcess); m_info.hProcess = nullptr; }
    if (m_info.hPipeIn)  { CloseHandle(m_info.hPipeIn);  m_info.hPipeIn  = nullptr; }
    if (m_info.hPC) {
        if (fnClose) fnClose(m_info.hPC);
        m_info.hPC = nullptr;
    }
    emit finished(0);
}

#include "pty_win.moc"

IPty *createPty(QObject *parent)
{
    return new WinConPty(parent);
}