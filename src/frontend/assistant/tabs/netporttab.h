#ifndef NETPORTTAB_H
#define NETPORTTAB_H

#include <QWidget>
#include <QByteArray>

class QTcpSocket;
class QUdpSocket;
class QTcpServer;
class QComboBox;
class QLineEdit;
class QPushButton;
class QTextEdit;
class QLabel;
class QCheckBox;

class NetPortTab : public QWidget
{
    Q_OBJECT

public:
    explicit NetPortTab(QWidget *parent = nullptr);
    ~NetPortTab() override;

private:
    void startClient();
    void startServer();
    void stopAll();
    void sendData();
    void log(const QString &kind, const QString &text);

    enum class Mode { TCPClient, TCPServer, UDP } m_mode = Mode::TCPClient;

    QTcpSocket *m_tcp = nullptr;
    QUdpSocket *m_udp = nullptr;
    QTcpServer *m_server = nullptr;

    QComboBox *m_modeBox = nullptr;
    QLineEdit *m_hostEdit = nullptr;
    QLineEdit *m_portEdit = nullptr;
    QPushButton *m_startBtn = nullptr;
    QPushButton *m_sendBtn = nullptr;
    QLineEdit *m_txEdit = nullptr;
    QTextEdit *m_log = nullptr;
    QLabel *m_state = nullptr;
    QCheckBox *m_hexTx = nullptr;
};

#endif // NETPORTTAB_H