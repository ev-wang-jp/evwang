#ifndef SERIALTAB_H
#define SERIALTAB_H

#include <QWidget>
#include <QByteArray>

class QSerialPort;
class QComboBox;
class QCheckBox;
class QLineEdit;
class QPushButton;
class QPlainTextEdit;
class QLabel;
class QTimer;

class SerialTab : public QWidget
{
    Q_OBJECT

public:
    explicit SerialTab(QWidget *parent = nullptr);
    ~SerialTab() override;

private:
    void refreshPorts();
    void openSerial();
    void closeSerial();
    void sendData();
    void clearRx();
    void appendLog(const QString &text, bool hex);
    void appendTx(const QByteArray &data);

    QSerialPort *m_serial = nullptr;
    QComboBox *m_portBox = nullptr;
    QComboBox *m_baudBox = nullptr;
    QComboBox *m_dataBox = nullptr;
    QComboBox *m_parityBox = nullptr;
    QComboBox *m_stopBox = nullptr;
    QCheckBox *m_hexRx = nullptr;
    QCheckBox *m_hexTx = nullptr;
    QCheckBox *m_newline = nullptr;
    QLineEdit *m_txEdit = nullptr;
    QPushButton *m_openBtn = nullptr;
    QPushButton *m_sendBtn = nullptr;
    QPlainTextEdit *m_log = nullptr;
    QLabel *m_state = nullptr;
    QTimer *m_refreshTimer = nullptr;
};

#endif // SERIALTAB_H