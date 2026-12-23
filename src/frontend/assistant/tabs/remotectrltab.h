#ifndef REMOTECTRLTAB_H
#define REMOTECTRLTAB_H

#include <QWidget>
#include <QLineEdit>
#include <QSpinBox>
#include <QPushButton>
#include <QTextEdit>
#include <QListWidget>
#include <QLabel>
#include <QKeyEvent>
#include <QWheelEvent>

class IPty;
class ANSIParser;

struct SshConnectionRecord {
    QString host;
    QString user;
    int port = 22;
    QString pass;
    QString keyFile;
};

class TermScreen : public QTextEdit
{
    Q_OBJECT
public:
    explicit TermScreen(QWidget *parent = nullptr)
        : QTextEdit(parent) {}

    void setPty(IPty *pty) { m_pty = pty; }

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void wheelEvent(QWheelEvent *e) override { e->accept(); }

private:
    IPty *m_pty = nullptr;
};

class RemoteCtrlTab : public QWidget
{
    Q_OBJECT

public:
    explicit RemoteCtrlTab(QWidget *parent = nullptr);
    ~RemoteCtrlTab() override;

    void shutdown();

    void connectTo(const QString &host, const QString &user, int port,
                   const QString &pass, const QString &keyFile = QString());
    void enterEmbeddedMode();

protected:
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void connectRemote();
    void disconnectRemote();
    void onOutput(const QByteArray &data);
    void onPtyFinished(int exitCode);
    void onPtyError(const QString &msg);
    void onRepaint();
    void onRecordSelected();
    void onRecordDoubleClicked();
    void removeCurrentRecord();

private:
    void setConnected(bool connected);
    void saveRecord();
    void loadRecords();
    void refreshRecordList();
    int computeCols() const;
    int computeRows() const;

    IPty *m_pty = nullptr;
    ANSIParser *m_parser = nullptr;

    QLineEdit *m_hostEdit;
    QLineEdit *m_userEdit;
    QSpinBox  *m_portBox;
    QLineEdit *m_passEdit;
    QString    m_keyFile;

    TermScreen *m_screen;

    QPushButton *m_connectBtn;
    QPushButton *m_disconnectBtn;

    QWidget *m_leftPanel = nullptr;
    QWidget *m_connBox   = nullptr;

    QListWidget *m_recordList;
    QList<SshConnectionRecord> m_records;

    QLabel *m_statusLabel;

    int m_rows = 24;
    int m_cols = 80;
    bool m_processStopped = false;
    bool m_sentHostkey = false;
    QString m_pendingPassword;
    QByteArray m_detectBuf;
};

#endif // REMOTECTRLTAB_H