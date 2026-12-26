#include "mainwindow.h"

#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QDateTime>
#include <QDebug>
#include <QSettings>
#include <cstdio>
#include <cstdlib>

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// 定义在文件后部的崩溃上报函数（writeStackBacktrace），这里先声明以便在
// QtFatalMsg（含 Q_ASSERT 失败）处直接抓当前线程调用栈写盘。
static void reportCrash(const char *reason, CONTEXT *ctx);
static void writeStackBacktrace(CONTEXT *ctx, FILE *fp, HANDLE hProc);
#endif

// 崩溃日志目录（启动早期一次性缓存）。
// 关键点：崩溃上报可能发生在 QApplication 已销毁之后（退出过程的二次异常、
// 静态析构阶段异常），此时 QCoreApplication::instance() 已悬垂，"问 qApp 要目录"
// 必然二次崩溃，连日志都写不出来。因此必须绕开 QApplication 生命周期：
// main() 里 QApplication 一构造完成就缓存目录；QApplication 未就绪时（构造期
// Qt 插件打的启动日志）回退到可执行文件所在目录，保证任何时机都能正确落盘。
static QString g_appDir;

static QString crashLogDir()
{
    if (!g_appDir.isEmpty())
        return g_appDir;
#ifdef Q_OS_WIN
    // QApplication 尚未构造/已销毁时，用 GetModuleFileNameW 取可执行文件路径兜底，
    // 不依赖 qApp / QCoreApplication::instance()。
    wchar_t buf[MAX_PATH] = {};
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH)
        return QFileInfo(QString::fromWCharArray(buf, n)).absolutePath();
#else
    (void)0;
#endif
    return QDir::currentPath();
}

// 全局消息处理：把 qFatal / 断言失败的信息显形，并写入日志文件，
// 便于在 Qt Creator 隐藏 stderr 时仍能精确定位退出崩溃(fatal/abort)位置。
static void crashLogHandler(QtMsgType type, const QMessageLogContext &ctx, const QString &msg)
{
    // 忽略 Qt 在 Windows 启动阶段探测遗留 Fixedsys 等宽字体时打出的无害 DirectWrite 告警，
    // 避免每次运行都刷屏（该告警来自 QtGui 内部，与应用代码无关）。
    if (type == QtWarningMsg &&
        (msg.contains(QLatin1String("CreateFontFaceFromHDC")) ||
         msg.contains(QLatin1String("Fixedsys"))))
        return;

    // 忽略 QInputDialog / 小窗口 geometry 探测告警
    if (type == QtWarningMsg && msg.contains(QLatin1String("QWindowsWindow::setGeometry")))
        return;

    // 忽略 Qt Multimedia / FFmpeg 插件初始化的 INFO 日志（每次启动都刷屏）
    if (type == QtInfoMsg && msg.contains(QLatin1String("FFmpeg")))
        return;

    static QFile logFile(crashLogDir() + "/assistant_crash.log");
    if (!logFile.isOpen()) {
        if (logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
            logFile.write(QString("\n===== %1 =====\n")
                              .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz"))
                              .toUtf8());
        }
    }

    const char *level = "INFO";
    if (type == QtWarningMsg)      level = "WARN";
    else if (type == QtCriticalMsg) level = "CRIT";
    else if (type == QtFatalMsg)   level = "FATAL";

    QString line = QString("[%1] %2").arg(level).arg(msg);
    if (ctx.file) {
        line += QString("  (%1:%2)").arg(ctx.file).arg(ctx.line);
        if (ctx.function)
            line += QString(" %1").arg(ctx.function);
    }
    line += "\n";

    // 同时写文件和标准错误，确保两处都能看到
    if (logFile.isOpen())
        logFile.write(line.toUtf8());

    if (logFile.isOpen()) {
        logFile.flush();
    }
    std::fputs(line.toUtf8().constData(), stderr);
    std::fflush(stderr);

    if (type == QtFatalMsg) {
        // 在崩溃线程当场抓调用栈写盘（MSVC 下 abort() 不一定触发 SIGABRT handler，
        // 直接在这里 RtlCaptureContext 能保证拿到 Q_ASSERT 的确切调用点）。
#ifdef Q_OS_WIN
        CONTEXT crashedCtx;
        memset(&crashedCtx, 0, sizeof(crashedCtx));
        RtlCaptureContext(&crashedCtx);
        HANDLE hProc = GetCurrentProcess();
        // 先写文件（openCrashLog 可能因文件被占用而失败，故以 stderr 兜底，
        // stderr 会直接显示在 Qt Creator 的 Application Output 里）
        reportCrash("Q_ASSERT / qFatal 触发", &crashedCtx);
        fprintf(stderr, "\n=== 调用栈(stderr) ===\n");
        writeStackBacktrace(&crashedCtx, stderr, hProc);
        fflush(stderr);
#endif
        // 保持 Qt 的默认 fatal 行为（触发 abort），但消息已落盘
        std::abort();
    }
}

#ifdef Q_OS_WIN
#include <dbghelp.h>
#include <csignal>
#include <exception>
#pragma comment(lib, "dbghelp.lib")

// 把调用栈（函数名 + 源文件 + 行号）写到日志文件，Debug 构建带 PDB 所以能显示行号。
static FILE *openCrashLog()
{
    // 使用与 crashLogDir() 相同的缓存目录（依赖 g_appDir，不碰已销毁的 qApp）。
    // openCrashLog 可能因文件被占用而失败，失败时返回空，由调用方以 stderr 兜底。
    QString logPath = crashLogDir() + QStringLiteral("/assistant_crash.log");
    FILE *fp = nullptr;
    if (fopen_s(&fp, logPath.toLocal8Bit().constData(), "a") == 0) return fp;
    return nullptr;
}

static void writeStackBacktrace(CONTEXT *ctx, FILE *fp, HANDLE hProc)
{
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_LOAD_LINES | SYMOPT_DEFERRED_LOADS);
    if (!SymInitialize(hProc, nullptr, TRUE)) return;

    STACKFRAME64 sf;
    memset(&sf, 0, sizeof(sf));
    DWORD imageType;
#ifdef _M_X64
    imageType = IMAGE_FILE_MACHINE_AMD64;
    sf.AddrPC.Offset = ctx->Rip;
    sf.AddrStack.Offset = ctx->Rsp;
    sf.AddrFrame.Offset = ctx->Rbp;
#else
    imageType = IMAGE_FILE_MACHINE_I386;
    sf.AddrPC.Offset = ctx->Eip;
    sf.AddrStack.Offset = ctx->Esp;
    sf.AddrFrame.Offset = ctx->Ebp;
#endif
    sf.AddrPC.Mode = AddrModeFlat;
    sf.AddrStack.Mode = AddrModeFlat;
    sf.AddrFrame.Mode = AddrModeFlat;

    fprintf(fp, "调用栈:\n");
    for (int i = 0; i < 48; ++i) {
        if (!StackWalk64(imageType, hProc, GetCurrentThread(), &sf, ctx,
                         nullptr, nullptr, nullptr, nullptr))
            break;
        if (sf.AddrPC.Offset == 0)
            break;

        BYTE buffer[sizeof(SYMBOL_INFO) + 1024];
        PSYMBOL_INFO pSym = (PSYMBOL_INFO)buffer;
        pSym->SizeOfStruct = sizeof(SYMBOL_INFO);
        pSym->MaxNameLen = 1024;
        DWORD64 symDisplacement = 0;
        const char *name = nullptr;
        if (SymFromAddr(hProc, sf.AddrPC.Offset, &symDisplacement, pSym))
            name = pSym->Name;

        IMAGEHLP_LINE64 line;
        line.SizeOfStruct = sizeof(line);
        DWORD lineDisplacement = 0;
        if (name) {
            fprintf(fp, "  0x%08llX  %s", (unsigned long long)sf.AddrPC.Offset, name);
        } else {
            HMODULE mod = nullptr;
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                       GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   (LPCSTR)sf.AddrPC.Offset, &mod) && mod) {
                char mbuf[MAX_PATH] = {};
                GetModuleFileNameA(mod, mbuf, sizeof(mbuf));
                fprintf(fp, "  0x%08llX  %s+0x%llX",
                        (unsigned long long)sf.AddrPC.Offset, mbuf,
                        (unsigned long long)((char *)sf.AddrPC.Offset - (char *)mod));
            } else {
                fprintf(fp, "  0x%08llX", (unsigned long long)sf.AddrPC.Offset);
            }
        }
        if (SymGetLineFromAddr64(hProc, sf.AddrPC.Offset, &lineDisplacement, &line))
            fprintf(fp, "  %s(行 %lu)", line.FileName, line.LineNumber);
        fprintf(fp, "\n");
    }
    SymCleanup(hProc);
}

// 统一的崩溃上报：写原因 + 捕获调用栈
static void reportCrash(const char *reason, CONTEXT *ctx)
{
    FILE *fp = openCrashLog();
    if (!fp) return;
    fprintf(fp, "\n===== 崩溃原因: %s =====\n", reason);
    HANDLE hProc = GetCurrentProcess();
    if (ctx)
        writeStackBacktrace(ctx, fp, hProc);
    fflush(fp);
    fclose(fp);
}

// 1) 未处理的 Windows 异常（访问违例 / 栈溢出 / 非法指令等）
static LONG WINAPI nativeCrashHandler(EXCEPTION_POINTERS *ep)
{
    char buf[128];
    snprintf(buf, sizeof(buf), "Windows 异常 code=0x%08lX addr=%p",
             (unsigned long)ep->ExceptionRecord->ExceptionCode,
             ep->ExceptionRecord->ExceptionAddress);
    reportCrash(buf, ep->ContextRecord);
    return EXCEPTION_CONTINUE_SEARCH;
}

// 2) 未捕获的 C++ 异常 → std::terminate
static void cppTerminateHandler()
{
    CONTEXT ctx;
    memset(&ctx, 0, sizeof(ctx));
    RtlCaptureContext(&ctx);
    reportCrash("std::terminate（未捕获的 C++ 异常）", &ctx);
    // 避免二次进入逻辑后无限循环
    ExitProcess(1);
}

// 3) 直接 abort() / assert
static void sigAbortHandler(int)
{
    CONTEXT ctx;
    memset(&ctx, 0, sizeof(ctx));
    RtlCaptureContext(&ctx);
    reportCrash("abort() 或断言失败", &ctx);
}
#endif

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);

    // 应用目录在 QApplication 构造完成后立刻缓存到静态变量，崩溃日志路径不再依赖 qApp
    // 生命周期（退出期二次异常时 QApplication 已销毁，QCoreApplication::instance() 悬垂）。
    g_appDir = QCoreApplication::applicationDirPath();

    // 统一设置应用名，并将默认 QSettings 格式切换为 INI，
    // 使所有无参 QSettings 读写本地配置文件，而非 Windows 注册表。
    a.setApplicationName(QStringLiteral("assistant"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    // 配置写到运行目录下的 assistant.ini，与其它本地数据文件（aisessions.json 等）保持一致，
    // 不往 %APPDATA% 等系统目录乱放。
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                       QCoreApplication::applicationDirPath());

#ifdef Q_OS_WIN
    SetUnhandledExceptionFilter(nativeCrashHandler);
    std::set_terminate(cppTerminateHandler);
    signal(SIGABRT, sigAbortHandler);
#endif

    // 安装崩溃日志处理器，捕获断言 / qFatal
    qInstallMessageHandler(crashLogHandler);

    // 关闭最后一个窗口时不退出程序（隐藏到托盘后程序继续运行）
    a.setQuitOnLastWindowClosed(false);

    // ===================================================
    // 全局深色主题 —— 统一整个应用的视觉风格，提高可读性
    // ===================================================
    a.setStyleSheet(QStringLiteral(
        // ---- 全局默认 ----
        "QWidget{background:#1c1f24;color:#cfd6df;font-family:'Segoe UI','Microsoft YaHei';}"

        // ---- 主窗口 ----
        "QMainWindow{background:#181b20;}"

        // ---- 标签 ----
        "QLabel{color:#cfd6df;background:transparent;}"

        // ---- 按钮 ----
        "QPushButton{background:#2d333b;color:#cfd6df;border:1px solid #3a4149;"
        "border-radius:5px;padding:6px 16px;font-size:13px;}"
        "QPushButton:hover{background:#3a4149;border-color:#4a9eff;}"
        "QPushButton:pressed{background:#26466e;}"
        "QPushButton:disabled{color:#6a6f77;background:#23272e;border-color:#2a2e36;}"

        // ---- 输入框 ----
        "QLineEdit{background:#23272e;color:#cfd6df;border:1px solid #3a4149;"
        "border-radius:5px;padding:5px 8px;font-size:13px;}"
        "QLineEdit:focus{border-color:#4a9eff;}"
        "QLineEdit:disabled{color:#6a6f77;background:#1c1f24;}"

        // ---- 多行编辑 ----
        "QPlainTextEdit,QTextEdit,QTextBrowser{background:#23272e;color:#cfd6df;"
        "border:1px solid #3a4149;border-radius:5px;padding:4px;font-size:13px;}"
        "QPlainTextEdit:focus,QTextEdit:focus{border-color:#4a9eff;}"

        // ---- 下拉框 ----
        "QComboBox{background:#23272e;color:#cfd6df;border:1px solid #3a4149;"
        "border-radius:5px;padding:5px 8px;font-size:13px;}"
        "QComboBox:hover{border-color:#4a9eff;}"
        "QComboBox::drop-down{border:none;}"
        "QComboBox QAbstractItemView{background:#23272e;color:#cfd6df;"
        "border:1px solid #3a4149;selection-background-color:#26466e;}"
        "QComboBox QAbstractItemView::item{padding:4px 8px;}"
        "QComboBox QAbstractItemView::item:selected{background:#26466e;color:#ffffff;}"

        // ---- 复选框 / 单选框 ----
        "QCheckBox,QRadioButton{color:#cfd6df;background:transparent;spacing:6px;font-size:13px;}"
        "QCheckBox::indicator{width:16px;height:16px;border:1px solid #5a6270;"
        "border-radius:3px;background:#23272e;}"
        "QCheckBox::indicator:hover{border-color:#4a9eff;}"
        "QCheckBox::indicator:checked{background:#4a9eff;border-color:#4a9eff;}"
        "QRadioButton::indicator{width:16px;height:16px;border:1px solid #5a6270;"
        "border-radius:8px;background:#23272e;}"
        "QRadioButton::indicator:hover{border-color:#4a9eff;}"
        "QRadioButton::indicator:checked{background:#4a9eff;border-color:#4a9eff;}"

        // ---- 分组框 ----
        "QGroupBox{color:#cfd6df;border:1px solid #3a4149;border-radius:6px;"
        "margin-top:8px;padding-top:14px;font-size:13px;}"
        "QGroupBox::title{subcontrol-origin:margin;left:12px;padding:0 6px;}"

        // ---- 表格 ----
        "QTableWidget,QTableView{background:#1c1f24;color:#cfd6df;"
        "border:1px solid #3a4149;gridline-color:#2a2e36;selection-background-color:#26466e;}"
        "QTableWidget::item,QTableView::item{padding:4px 8px;}"
        "QTableWidget::item:selected,QTableView::item:selected{background:#26466e;color:#ffffff;}"
        "QHeaderView::section{background:#2d333b;color:#cfd6df;border:1px solid #3a4149;"
        "padding:5px 8px;font-size:12px;font-weight:bold;}"

        // ---- 树形控件 / 列表 ----
        "QTreeWidget,QTreeView,QListWidget,QListView{background:#1c1f24;color:#cfd6df;"
        "border:1px solid #3a4149;selection-background-color:#26466e;}"
        "QTreeWidget::item,QTreeView::item,QListWidget::item{padding:3px 6px;}"
        "QTreeWidget::item:selected,QTreeView::item:selected,QListWidget::item:selected"
        "{background:#26466e;color:#ffffff;}"
        "QTreeWidget::item:hover,QTreeView::item:hover,QListWidget::item:hover"
        "{background:#2d333b;}"

        // ---- Tab 控件 ----
        "QTabWidget::pane{border:1px solid #3a4149;background:#181b20;}"
        "QTabBar::tab{background:#1c1f24;color:#9aa3b0;border:1px solid #2a2e36;"
        "border-bottom:none;padding:7px 16px;font-size:13px;"
        "border-top-left-radius:5px;border-top-right-radius:5px;}"
        "QTabBar::tab:hover{background:#2d333b;color:#cfd6df;}"
        "QTabBar::tab:selected{background:#181b20;color:#ffffff;font-weight:bold;"
        "border-bottom:2px solid #181b20;}"

        // ---- 进度条 ----
        "QProgressBar{background:#23272e;border:1px solid #3a4149;border-radius:4px;"
        "text-align:center;color:#cfd6df;font-size:12px;}"
        "QProgressBar::chunk{background:#4a9eff;border-radius:3px;}"

        // ---- 滚动条 ----
        "QScrollBar:vertical{background:#1c1f24;width:10px;border:none;margin:0;}"
        "QScrollBar::handle:vertical{background:#3a4149;border-radius:5px;min-height:24px;}"
        "QScrollBar::handle:vertical:hover{background:#4a5565;}"
        "QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}"
        "QScrollBar:horizontal{background:#1c1f24;height:10px;border:none;margin:0;}"
        "QScrollBar::handle:horizontal{background:#3a4149;border-radius:5px;min-width:24px;}"
        "QScrollBar::handle:horizontal:hover{background:#4a5565;}"
        "QScrollBar::add-line:horizontal,QScrollBar::sub-line:horizontal{width:0;}"

        // ---- 菜单 ----
        "QMenu{background:#23272e;color:#cfd6df;border:1px solid #3a4149;padding:4px;}"
        "QMenu::item{padding:6px 28px 6px 10px;border-radius:3px;}"
        "QMenu::item:selected{background:#26466e;color:#ffffff;}"
        "QMenu::separator{height:1px;background:#3a4149;margin:4px 8px;}"

        // ---- 菜单栏 ----
        "QMenuBar{background:#181b20;color:#cfd6df;border-bottom:1px solid #2a2e36;}"
        "QMenuBar::item:selected{background:#26466e;}"

        // ---- 状态栏 ----
        "QStatusBar{background:#181b20;color:#9aa3b0;border-top:1px solid #2a2e36;}"

        // ---- 滑块 ----
        "QSlider::groove:horizontal{background:#2a2e36;height:4px;border-radius:2px;}"
        "QSlider::handle:horizontal{background:#4a9eff;width:14px;height:14px;"
        "border-radius:7px;margin:-5px 0;}"
        "QSlider::handle:horizontal:hover{background:#6eb4ff;}"

        // ---- 分割器 ----
        "QSplitter::handle{background:#2a2e36;}"
        "QSplitter::handle:horizontal{width:3px;}"
        "QSplitter::handle:vertical{height:3px;}"

        // ---- 工具提示 ----
        "QToolTip{background:#2d333b;color:#cfd6df;border:1px solid #4a5565;"
        "border-radius:4px;padding:4px 8px;font-size:12px;}"

        // ---- 微调框 ----
        "QSpinBox,QDoubleSpinBox{background:#23272e;color:#cfd6df;border:1px solid #3a4149;"
        "border-radius:5px;padding:4px 6px;font-size:13px;}"
        "QSpinBox::up-button,QDoubleSpinBox::up-button{border:none;"
        "subcontrol-origin:border;subcontrol-position:top right;width:20px;}"
        "QSpinBox::down-button,QDoubleSpinBox::down-button{border:none;"
        "subcontrol-origin:border;subcontrol-position:bottom right;width:20px;}"
        "QSpinBox:focus,QDoubleSpinBox:focus{border-color:#4a9eff;}"
    ));

    MainWindow w;
    // 启动即显示主窗口，避免静默驻留托盘被误认为"打开软件即卡住"。
    // 用户仍可通过关闭按钮隐藏到托盘，用 F5 / 托盘双击调出。
    w.show();
    return QApplication::exec();
}