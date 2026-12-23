#ifndef TIMERTAB_H
#define TIMERTAB_H

#include <QWidget>

class QDateTimeEdit;
class QLineEdit;
class QLabel;
class QPushButton;
class QCheckBox;
class QPlainTextEdit;

// 定时任务 / 倒计时：到点响铃、执行命令、关机
class TimerTab : public QWidget
{
    Q_OBJECT
public:
    explicit TimerTab(QWidget *parent = nullptr);
private slots:
    void start();
    void stop();
    void check();
private:
    QDateTimeEdit *m_time = nullptr;
    QCheckBox *m_beep = nullptr;
    QCheckBox *m_shutdown = nullptr;
    QLineEdit *m_cmd = nullptr;
    QPlainTextEdit *m_log = nullptr;
    QPushButton *m_startBtn = nullptr;
    qint64 m_shutdownSeq = 0;
};

#endif