#include "netporttab.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QTextEdit>
#include <QLabel>
#include <QCheckBox>
#include <QTcpSocket>
#include <QTcpServer>
#include <QUdpSocket>
#include <QDateTime>
#include <QRegularExpression>
#include <QHostAddress>

NetPortTab::NetPortTab(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);

    // 配置区
    auto *cfg = new QGroupBox("连接配置");
    auto *fg = new QGridLayout(cfg);

    fg->addWidget(new QLabel("类型:"), 0, 0);
    m_modeBox = new QComboBox();
    m_modeBox->addItems({"TCP客户端", "TCP服务端", "UDP"});
    fg->addWidget(m_modeBox, 0, 1);

    fg->addWidget(new QLabel("目标IP:"), 0, 2);
    m_hostEdit = new QLineEdit();
    m_hostEdit->setPlaceholderText("127.0.0.1");
    m_hostEdit->setFixedWidth(150);
    fg->addWidget(m_hostEdit, 0, 3);

    fg->addWidget(new QLabel("端口:"), 0, 4);
    m_portEdit = new QLineEdit();
    m_portEdit->setPlaceholderText("8080");
    m_portEdit->setFixedWidth(90);
    fg->addWidget(m_portEdit, 0, 5);

    m_startBtn = new QPushButton("连接/启动");
    fg->addWidget(m_startBtn, 0, 6);

    fg->setColumnStretch(7, 1);
    layout->addWidget(cfg);

    // 日志区
    m_log = new QTextEdit();
    m_log->setReadOnly(true);
    m_log->document()->setMaximumBlockCount(10000);
    layout->addWidget(m_log, 1);

    m_state = new QLabel("未连接");
    m_state->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_state);

    // 发送区
    auto *sendRow = new QHBoxLayout();
    m_hexTx = new QCheckBox("HEX发送");
    m_txEdit = new QLineEdit();
    m_txEdit->setPlaceholderText("输入要发送的数据");
    m_sendBtn = new QPushButton("发送");
    sendRow->addWidget(m_hexTx);
    sendRow->addWidget(m_txEdit, 1);
    sendRow->addWidget(m_sendBtn);
    layout->addLayout(sendRow);

    connect(m_startBtn, &QPushButton::clicked, this, [this]() {
        if (m_tcp && m_tcp->state() == QAbstractSocket::ConnectedState || m_server && m_server->isListening()) {
            stopAll();
            return;
        }
        m_mode = (Mode)m_modeBox->currentIndex();
        if (m_mode == Mode::UDP) {
            m_udp = new QUdpSocket(this);
            m_udp->bind(QHostAddress::AnyIPv4, m_portEdit->text().toUShort(), QUdpSocket::ShareAddress);
            connect(m_udp, &QUdpSocket::readyRead, this, [this]() {
                while (m_udp->hasPendingDatagrams()) {
                    QByteArray datagram;
                    datagram.resize(int(m_udp->pendingDatagramSize()));
                    m_udp->readDatagram(datagram.data(), datagram.size());
                    log("RX", datagram.size() > 0 ? QString::fromLatin1(datagram) : QString());
                }
            });
            m_startBtn->setText("停止");
            m_state->setText("UDP 已绑定端口 " + m_portEdit->text());
            return;
        }
        if (m_mode == Mode::TCPServer) startServer();
        else startClient();
    });

    connect(m_sendBtn, &QPushButton::clicked, this, &NetPortTab::sendData);
    connect(m_txEdit, &QLineEdit::returnPressed, this, &NetPortTab::sendData);

    // 本地 TCP 客户端对象
    m_tcp = new QTcpSocket(this);
    connect(m_tcp, &QTcpSocket::connected, this, [this]() {
        m_startBtn->setText("停止");
        m_state->setText("TCP 已连接 " + m_hostEdit->text() + ":" + m_portEdit->text());
    });
    connect(m_tcp, &QTcpSocket::disconnected, this, [this]() {
        m_startBtn->setText("连接/启动");
        m_state->setText("TCP 连接已断开");
    });
    connect(m_tcp, &QTcpSocket::readyRead, this, [this]() {
        log("RX", QString::fromUtf8(m_tcp->readAll()));
    });
    connect(m_tcp, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        m_state->setText("TCP 错误: " + m_tcp->errorString());
    });
}

NetPortTab::~NetPortTab()
{
    stopAll();
}

void NetPortTab::startClient()
{
    if (m_tcp->state() != QAbstractSocket::ConnectedState) {
        m_tcp->connectToHost(m_hostEdit->text(), m_portEdit->text().toUShort());
        m_state->setText("正在连接 " + m_hostEdit->text() + ":" + m_portEdit->text());
    }
}

void NetPortTab::startServer()
{
    m_server = new QTcpServer(this);
    if (!m_server->listen(QHostAddress::AnyIPv4, m_portEdit->text().toUShort())) {
        m_state->setText("监听失败: " + m_server->errorString());
        return;
    }
    connect(m_server, &QTcpServer::newConnection, this, [this]() {
        QTcpSocket *conn = m_server->nextPendingConnection();
        log("SYS", QString("收到连接 %1:%2").arg(conn->peerAddress().toString()).arg(conn->peerPort()));
        connect(conn, &QTcpSocket::readyRead, this, [this, conn]() {
            log("RX", QString::fromUtf8(conn->readAll()));
        });
        connect(conn, &QTcpSocket::disconnected, conn, &QObject::deleteLater);
        m_tcp = conn;
    });
    m_startBtn->setText("停止");
    m_state->setText("TCP 服务端监听 " + m_portEdit->text());
}

void NetPortTab::stopAll()
{
    if (m_tcp) m_tcp->disconnectFromHost();
    if (m_udp) { m_udp->close(); m_udp->deleteLater(); m_udp = nullptr; }
    if (m_server) { m_server->close(); m_server->deleteLater(); m_server = nullptr; }
    m_startBtn->setText("连接/启动");
    m_state->setText("已停止");
}

void NetPortTab::sendData()
{
    QString text = m_txEdit->text();
    if (text.isEmpty()) return;

    QByteArray data;
    bool ok = true;
    if (m_hexTx->isChecked()) {
        QStringList parts = text.split(QRegularExpression("[\\s,;]+"), Qt::SkipEmptyParts);
        for (const QString &p : parts) {
            int v = p.toInt(&ok, 16);
            if (!ok || v < 0 || v > 255) { ok = false; break; }
            data.append(char(v));
        }
        if (!ok) { m_state->setText("HEX 数据格式错误"); return; }
    } else {
        data = text.toUtf8();
    }

    if (m_udp) {
        m_udp->writeDatagram(data, QHostAddress(m_hostEdit->text()), m_portEdit->text().toUShort());
    } else if (m_tcp && m_tcp->state() == QAbstractSocket::ConnectedState) {
        m_tcp->write(data);
    } else {
        m_state->setText("未连接，无法发送");
        return;
    }
    log("TX", m_hexTx->isChecked() ? "HEX" : QString::fromUtf8(data));
    m_txEdit->clear();
}

void NetPortTab::log(const QString &kind, const QString &text)
{
    QString stamp = QDateTime::currentDateTime().toString("hh:mm:ss.zzz");
    m_log->append("[" + stamp + "] " + kind + ": " + text);
}