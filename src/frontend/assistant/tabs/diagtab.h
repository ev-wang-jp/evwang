#ifndef DIAGTAB_H
#define DIAGTAB_H

#include <QWidget>

class QLineEdit;
class QTextBrowser;
class QPushButton;
class QProcess;
class QSslSocket;
class QLabel;

// 网络诊断聚合台：DNS / ping / 路由 / TLS 证书
class DiagTab : public QWidget
{
    Q_OBJECT
public:
    explicit DiagTab(QWidget *parent = nullptr);
private slots:
    void run();
private:
    void append(const QString &html);
    void doDnsLookup();
    void doPing();
    void doTracert();
    void doSecureProbe();
    void finish(const QString &status);

    QLineEdit *m_hostEdit = nullptr;
    QPushButton *m_runBtn = nullptr;
    QTextBrowser *m_out = nullptr;
    QLabel *m_status = nullptr;
    QProcess *m_proc = nullptr;
    QSslSocket *m_sock = nullptr;
    QString m_host;
};

#endif