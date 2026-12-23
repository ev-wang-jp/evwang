#ifndef SERVICETAB_H
#define SERVICETAB_H

#include <QWidget>

class QTableWidget;
class QPlainTextEdit;
class QPushButton;
class QLabel;

// 服务 / 计划任务管理（Windows 服务使用 Win32 API；计划任务用 schtasks）
// 拆分为「服务」「任务」两个子视图，供「系统」Tab 下挂载。
class ServiceTab : public QWidget
{
    Q_OBJECT
public:
    enum Mode { Services, Tasks };
    explicit ServiceTab(Mode mode = Services, QWidget *parent = nullptr);
private slots:
    void refreshServices();
    void startService();
    void stopService();
    void refreshTasks();
private:
    QTableWidget *m_srv = nullptr;
    QTableWidget *m_task = nullptr;
    QPushButton *m_startBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QLabel *m_status = nullptr;
};

#endif