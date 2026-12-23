#ifndef PACKETTAB_H
#define PACKETTAB_H

#include <QWidget>
#include <QTimer>

class QTableWidget;
class QPushButton;
class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QProcess;

// 网络抓包 / 流量分析
// Windows: 实时连接监控(iphlpapi) + netsh trace 抓包
class PacketTab : public QWidget
{
    Q_OBJECT
public:
    explicit PacketTab(QWidget *parent = nullptr);
    ~PacketTab() override;
private slots:
    void refresh();
    void toggleAuto(bool on);
    void toggleCapture();
private:
    void fillConnections();
    void toggleCaptureFinished(int, bool);
    void log(const QString &msg);
    QString pidToName(qint64 pid);

    QTableWidget *m_table = nullptr;
    QPushButton *m_refresh = nullptr;
    QCheckBox *m_auto = nullptr;
    QPushButton *m_cap = nullptr;
    QLabel *m_status = nullptr;
    QPlainTextEdit *m_log = nullptr;
    QTimer m_timer;
    QProcess *m_proc = nullptr;
    bool m_capturing = false;
};

#endif