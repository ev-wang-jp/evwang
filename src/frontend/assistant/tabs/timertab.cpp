#include "timertab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDateTimeEdit>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QPlainTextEdit>
#include <QTimer>
#include <QDateTime>
#include <QProcess>
#include <QApplication>
#include <QMessageBox>

TimerTab::TimerTab(QWidget *parent)
    : QWidget(parent)
    , m_shutdownSeq(0)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    auto *bar = new QHBoxLayout();
    bar->addWidget(new QLabel("目标时间:"));
    m_time = new QDateTimeEdit(QDateTime::currentDateTime().addSecs(60));
    m_time->setDisplayFormat("yyyy-MM-dd HH:mm:ss");
    m_time->setCalendarPopup(true);
    bar->addWidget(m_time);
    m_beep = new QCheckBox("到点提示音");
    m_shutdown = new QCheckBox("到点关机");
    bar->addWidget(m_beep);
    bar->addWidget(m_shutdown);
    root->addLayout(bar);

    auto *r2 = new QHBoxLayout();
    r2->addWidget(new QLabel("到点执行命令(可空):"));
    m_cmd = new QLineEdit();
    m_cmd->setPlaceholderText("e.g. C:\\script.bat  或  powershell -Command ...");
    r2->addWidget(m_cmd, 1);
    m_startBtn = new QPushButton("开始计时");
    auto *stopBtn = new QPushButton("停止");
    r2->addWidget(m_startBtn);
    r2->addWidget(stopBtn);
    root->addLayout(r2);

    m_log = new QPlainTextEdit();
    m_log->setReadOnly(true);
    root->addWidget(m_log, 1);

    auto *timer = new QTimer(this);
    timer->setInterval(500);

    connect(m_startBtn, &QPushButton::clicked, this, &TimerTab::start);
    connect(stopBtn, &QPushButton::clicked, this, &TimerTab::stop);
    connect(timer, &QTimer::timeout, this, &TimerTab::check);
    timer->start();
}

void TimerTab::start()
{
    QDateTime target = m_time->dateTime();
    QDateTime now = QDateTime::currentDateTime();
    qint64 diff = now.secsTo(target);
    m_shutdownSeq = diff; // 用作偏移倒计时（这里存剩余秒，check 里转 epoch）
    m_log->appendPlainText(QString("已设定目标 %1（%2 后触发）")
        .arg(target.toString("yyyy-MM-dd HH:mm:ss"))
        .arg(diff > 0 ? QString::number(diff) + " 秒" : "立即"));
    m_startBtn->setEnabled(false);
}

void TimerTab::stop()
{
    m_shutdownSeq = 0;
    m_startBtn->setEnabled(true);
    m_log->appendPlainText("已停止计时");
}

void TimerTab::check()
{
    QDateTime target = m_time->dateTime();
    if (m_startBtn->isEnabled()) return; // 未启动不触发
    qint64 left = QDateTime::currentDateTime().secsTo(target);
    if (left > 0) return;
    // 到点！
    m_startBtn->setEnabled(true);
    m_log->appendPlainText("⏰ 时间到: " + target.toString("yyyy-MM-dd HH:mm:ss"));
    if (m_beep->isChecked())
        QApplication::beep();
    if (!m_cmd->text().trimmed().isEmpty()) {
        QProcess::startDetached(m_cmd->text().trimmed());
        m_log->appendPlainText("已执行命令: " + m_cmd->text().trimmed());
    }
    if (m_shutdown->isChecked()) {
        m_log->appendPlainText("即将关机…");
        QProcess::startDetached("shutdown", {"-s", "-t", "30"});
    }
}