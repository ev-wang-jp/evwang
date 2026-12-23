#include "serialtab.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QComboBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QLabel>
#include <QTimer>
#include <QDateTime>
#include <QRegularExpression>
#include <QStringList>
#include <QDebug>

SerialTab::SerialTab(QWidget *parent)
    : QWidget(parent)
    , m_serial(new QSerialPort(this))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);

    // 配置区
    auto *cfg = new QGroupBox("串口配置");
    auto *cfgGrid = new QGridLayout(cfg);

    cfgGrid->addWidget(new QLabel("端口:"), 0, 0);
    m_portBox = new QComboBox();
    m_portBox->setMinimumWidth(160);
    cfgGrid->addWidget(m_portBox, 0, 1);

    cfgGrid->addWidget(new QLabel("波特率:"), 0, 2);
    m_baudBox = new QComboBox();
    m_baudBox->addItems({"9600", "19200", "38400", "57600", "115200", "230400"});
    m_baudBox->setCurrentText("115200");
    m_baudBox->setMinimumWidth(100);
    m_baudBox->setEditable(true);
    cfgGrid->addWidget(m_baudBox, 0, 3);

    cfgGrid->addWidget(new QLabel("数据位:"), 0, 4);
    m_dataBox = new QComboBox();
    m_dataBox->addItems({"8", "7", "6", "5"});
    cfgGrid->addWidget(m_dataBox, 0, 5);

    cfgGrid->addWidget(new QLabel("校验:"), 1, 0);
    m_parityBox = new QComboBox();
    m_parityBox->addItems({"无", "偶", "奇"});
    cfgGrid->addWidget(m_parityBox, 1, 1);

    cfgGrid->addWidget(new QLabel("停止位:"), 1, 2);
    m_stopBox = new QComboBox();
    m_stopBox->addItems({"1", "1.5", "2"});
    cfgGrid->addWidget(m_stopBox, 1, 3);

    m_openBtn = new QPushButton("打开串口");
    cfgGrid->addWidget(m_openBtn, 1, 4, 1, 2);
    cfgGrid->setColumnStretch(5, 1);

    layout->addWidget(cfg);

    // 接收区
    m_log = new QPlainTextEdit();
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(10000);
    m_log->document()->setMaximumBlockCount(10000);
    layout->addWidget(m_log, 1);

    m_state = new QLabel("未连接");
    m_state->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_state);

    // 发送区
    auto *txRow = new QHBoxLayout();
    m_hexRx = new QCheckBox("HEX接收");
    m_hexTx = new QCheckBox("HEX发送");
    m_newline = new QCheckBox("追加\\r\\n");
    auto *clearBtn = new QPushButton("清空");
    txRow->addWidget(m_hexRx);
    txRow->addWidget(m_hexTx);
    txRow->addWidget(m_newline);
    txRow->addWidget(clearBtn);
    txRow->addStretch(1);
    layout->addLayout(txRow);

    auto *sendRow = new QHBoxLayout();
    m_txEdit = new QLineEdit();
    m_txEdit->setPlaceholderText("输入要发送的数据");
    m_sendBtn = new QPushButton("发送");
    sendRow->addWidget(m_txEdit, 1);
    sendRow->addWidget(m_sendBtn);
    layout->addLayout(sendRow);

    // 定时刷新端口
    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setInterval(2000);
    connect(m_refreshTimer, &QTimer::timeout, this, &SerialTab::refreshPorts);
    m_refreshTimer->start();

    connect(m_openBtn, &QPushButton::clicked, this, [this]() {
        if (m_serial->isOpen()) closeSerial();
        else openSerial();
    });
    connect(m_sendBtn, &QPushButton::clicked, this, &SerialTab::sendData);
    connect(m_txEdit, &QLineEdit::returnPressed, this, &SerialTab::sendData);
    connect(clearBtn, &QPushButton::clicked, this, &SerialTab::clearRx);

    connect(m_serial, &QSerialPort::readyRead, this, [this]() {
        const QByteArray data = m_serial->readAll();
        appendLog(QString::fromLatin1(data), m_hexRx->isChecked());
    });
    connect(m_serial, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError err) {
        if (err != QSerialPort::NoError) {
            qWarning() << "串口错误:" << m_serial->errorString();
            m_state->setText("错误: " + m_serial->errorString());
        }
    });

    refreshPorts();
}

SerialTab::~SerialTab()
{
    if (m_serial && m_serial->isOpen()) m_serial->close();
}

void SerialTab::refreshPorts()
{
    QString cur = m_portBox->currentText();
    m_portBox->clear();
    const auto ports = QSerialPortInfo::availablePorts();
    for (const auto &info : ports) {
        QString name = info.portName();
        if (!info.description().isEmpty()) name += " (" + info.description() + ")";
        m_portBox->addItem(name, info.portName());
    }
    if (cur.isEmpty() && m_portBox->count() > 0) m_portBox->setCurrentIndex(0);
    else {
        int idx = m_portBox->findText(cur);
        if (idx >= 0) m_portBox->setCurrentIndex(idx);
    }
}

void SerialTab::openSerial()
{
    const QString realName = m_portBox->currentData().toString();
    if (realName.isEmpty()) {
        m_state->setText("未检测到串口");
        return;
    }
    m_serial->setPortName(realName);
    m_serial->setBaudRate(m_baudBox->currentText().toInt());

    int dataBits = m_dataBox->currentText().toInt();
    switch (dataBits) {
        case 5: m_serial->setDataBits(QSerialPort::Data5); break;
        case 6: m_serial->setDataBits(QSerialPort::Data6); break;
        case 7: m_serial->setDataBits(QSerialPort::Data7); break;
        default: m_serial->setDataBits(QSerialPort::Data8); break;
    }
    switch (m_parityBox->currentIndex()) {
        case 1: m_serial->setParity(QSerialPort::EvenParity); break;
        case 2: m_serial->setParity(QSerialPort::OddParity); break;
        default: m_serial->setParity(QSerialPort::NoParity); break;
    }
    switch (m_stopBox->currentIndex()) {
        case 1: m_serial->setStopBits(QSerialPort::OneAndHalfStop); break;
        case 2: m_serial->setStopBits(QSerialPort::TwoStop); break;
        default: m_serial->setStopBits(QSerialPort::OneStop); break;
    }
    m_serial->setFlowControl(QSerialPort::NoFlowControl);

    if (!m_serial->open(QIODevice::ReadWrite)) {
        m_state->setText("打开失败: " + m_serial->errorString());
        return;
    }
    m_openBtn->setText("关闭串口");
    m_state->setText("已连接 " + realName + " @ " + m_baudBox->currentText());
}

void SerialTab::closeSerial()
{
    if (m_serial->isOpen()) m_serial->close();
    m_openBtn->setText("打开串口");
    m_state->setText("未连接");
}

void SerialTab::sendData()
{
    if (!m_serial->isOpen()) {
        m_state->setText("请先打开串口");
        return;
    }
    QString text = m_txEdit->text();
    if (text.isEmpty()) return;

    QByteArray data;
    if (m_hexTx->isChecked()) {
        QByteArray hex = text.toLatin1();
        hex.replace(',', ' ').replace(';', ' ').replace(' ', ' ');
        QByteArray parsed;
        QStringList parts = QString::fromLatin1(hex).trimmed().split(QRegularExpression("[\\s,;]+"), Qt::SkipEmptyParts);
        bool ok = true;
        for (const QString &p : parts) {
            int v = p.toInt(&ok, 16);
            if (!ok || v < 0 || v > 255) { ok = false; break; }
            parsed.append(char(v));
        }
        if (!ok) {
            m_state->setText("HEX 数据格式错误");
            return;
        }
        data = parsed;
    } else {
        data = text.toUtf8();
    }

    if (m_newline->isChecked()) data += "\r\n";

    qint64 written = m_serial->write(data);
    if (written < 0) {
        m_state->setText("写入失败: " + m_serial->errorString());
    } else {
        appendTx(data);
        m_txEdit->clear();
    }
}

void SerialTab::appendLog(const QString &text, bool hex)
{
    if (text.isEmpty()) return;
    QString stamp = QDateTime::currentDateTime().toString("hh:mm:ss.zzz");
    if (hex) {
        QByteArray arr = text.toLatin1();
        QString out;
        for (int i = 0; i < arr.size(); ++i)
            out += QString::asprintf("%02X ", (unsigned char)arr.at(i));
        m_log->appendPlainText("[" + stamp + "] RX: " + out.trimmed());
    } else {
        m_log->appendPlainText("[" + stamp + "] RX: " + text);
    }
}

void SerialTab::appendTx(const QByteArray &data)
{
    QString stamp = QDateTime::currentDateTime().toString("hh:mm:ss.zzz");
    if (m_hexTx->isChecked()) {
        QString out;
        for (int i = 0; i < data.size(); ++i)
            out += QString::asprintf("%02X ", (unsigned char)data.at(i));
        m_log->appendPlainText("[" + stamp + "] TX: " + out.trimmed());
    } else {
        m_log->appendPlainText("[" + stamp + "] TX: " + QString::fromUtf8(data));
    }
}

void SerialTab::clearRx()
{
    m_log->clear();
}