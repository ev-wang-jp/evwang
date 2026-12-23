#ifndef DEBUGGERTAB_H
#define DEBUGGERTAB_H

#include <QWidget>
#include <QVector>
#include <atomic>
#include <thread>
#include <memory>

class QLabel;
class QLineEdit;
class QPushButton;
class QTextEdit;
class QListWidget;

// 动态调试：附加到正在运行的进程，通过 Windows Debug API 捕获调试事件。
// 提供：附加/分离、继续运行、单步、读写内存、软件断点（0xCC）、仅 Windows。
class DebuggerTab : public QWidget
{
    Q_OBJECT

public:
    explicit DebuggerTab(QWidget *parent = nullptr);
    ~DebuggerTab() override;

private slots:
    void attachProcess();
    void detachProcess();
    void resumeDebug();       // 继续运行
    void stepDebug();         // 单步执行
    void readMemory();
    void writeMemory();
    void setBreakpoint();
    void clearBreakpoint();

private:
    void logEvent(const QString &line);
    QWidget *buildControlPanel();

    // 与调试 worker 通信
    std::thread m_worker;
    std::atomic<bool> m_debugging{false};
    std::atomic<bool> m_step{false};

    // UI
    QLineEdit *m_pidEdit = nullptr;
    QPushButton *m_attachBtn = nullptr;
    QPushButton *m_detachBtn = nullptr;
    QPushButton *m_resumeBtn = nullptr;
    QPushButton *m_stepBtn = nullptr;
    QLineEdit *m_addrEdit = nullptr;
    QLineEdit *m_valueEdit = nullptr;
    QPushButton *m_readBtn = nullptr;
    QPushButton *m_writeBtn = nullptr;
    QPushButton *m_bpBtn = nullptr;
    QPushButton *m_unbpBtn = nullptr;
    QTextEdit *m_log = nullptr;
};

#endif // DEBUGGERTAB_H