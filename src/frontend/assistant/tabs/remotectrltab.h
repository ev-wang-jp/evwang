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
#include <QScrollBar>
#include <QSettings>

class IPty;
class ANSIParser;
class QPainter;
class QMouseEvent;
class QFocusEvent;
class QPaintEvent;
class QShowEvent;

struct SshConnectionRecord {
    QString host;
    QString user;
    int port = 22;
    QString pass;
    QString keyFile;
};

// 统一连接记录存取：全部读写 remote/history/*（与「工具→设置→远程」、
// 「远程」登录页共享同一份），兼容旧键 remote/ctrl/*、remote/sftp/* 的一次性迁移。
namespace RemoteRecords {

inline QList<SshConnectionRecord> load()
{
    QList<SshConnectionRecord> out;
    QSettings s;
    const int n = s.value("remote/history/count", 0).toInt();
    for (int i = 0; i < n; ++i) {
        SshConnectionRecord r;
        r.host = s.value(QString("remote/history/%1/host").arg(i)).toString();
        r.user = s.value(QString("remote/history/%1/user").arg(i)).toString();
        r.port = s.value(QString("remote/history/%1/port").arg(i), 22).toInt();
        r.pass = s.value(QString("remote/history/%1/pass").arg(i)).toString();
        const int mode = s.value(QString("remote/history/%1/mode").arg(i), 0).toInt();
        r.keyFile = (mode == 1)
                        ? s.value(QString("remote/history/%1/key").arg(i)).toString()
                        : QString();
        if (!r.host.isEmpty())
            out.append(r);
    }
    if (out.isEmpty()) {
        // 旧键一次性迁移：终端 remote/ctrl、传输 remote/sftp
        bool hasLegacy = false;
        QList<SshConnectionRecord> legacy;
        const int cn = s.value("remote/ctrl/count", 0).toInt();
        for (int i = 0; i < cn; ++i) {
            SshConnectionRecord r;
            r.host = s.value(QString("remote/ctrl/%1/host").arg(i)).toString();
            r.user = s.value(QString("remote/ctrl/%1/user").arg(i)).toString();
            r.port = s.value(QString("remote/ctrl/%1/port").arg(i), 22).toInt();
            r.pass = s.value(QString("remote/ctrl/%1/pass").arg(i)).toString();
            r.keyFile = s.value(QString("remote/ctrl/%1/key").arg(i)).toString();
            if (!r.host.isEmpty())
                legacy.append(r);
        }
        const int sn = s.value("remote/sftp/count", 0).toInt();
        for (int i = 0; i < sn; ++i) {
            SshConnectionRecord r;
            r.host = s.value(QString("remote/sftp/%1/host").arg(i)).toString();
            r.user = s.value(QString("remote/sftp/%1/user").arg(i)).toString();
            r.port = s.value(QString("remote/sftp/%1/port").arg(i), 22).toInt();
            r.pass = s.value(QString("remote/sftp/%1/pass").arg(i)).toString();
            if (!r.host.isEmpty())
                legacy.append(r);
        }
        if (!legacy.isEmpty()) {
            hasLegacy = true;
            out = legacy;
            // 去重：按 host+user+port
            QList<SshConnectionRecord> uni;
            for (const auto &r : out) {
                bool dup = false;
                for (const auto &u : uni) {
                    if (u.host == r.host && u.user == r.user && u.port == r.port) {
                        dup = true;
                        break;
                    }
                }
                if (!dup)
                    uni.append(r);
            }
            out = uni;
        }
        if (hasLegacy) {
            QSettings s2;
            s2.setValue("remote/history/count", out.size());
            for (int i = 0; i < out.size(); ++i) {
                const auto &r = out.at(i);
                s2.setValue(QString("remote/history/%1/host").arg(i), r.host);
                s2.setValue(QString("remote/history/%1/user").arg(i), r.user);
                s2.setValue(QString("remote/history/%1/port").arg(i), r.port);
                s2.setValue(QString("remote/history/%1/pass").arg(i), r.pass);
                s2.setValue(QString("remote/history/%1/mode").arg(i), r.keyFile.isEmpty() ? 0 : 1);
                s2.setValue(QString("remote/history/%1/key").arg(i), r.keyFile);
                s2.setValue(QString("remote/history/%1/note").arg(i), QString());
            }
            s2.remove(QStringLiteral("remote/ctrl"));
            s2.remove(QStringLiteral("remote/sftp"));
            s2.sync();
        }
    }
    return out;
}

inline void save(const QList<SshConnectionRecord> &recs)
{
    QSettings s;
    // 保留已有备注（note）：按 host+user+port 匹配旧记录
    QMap<QString, QString> oldNotes;
    const int on = s.value("remote/history/count", 0).toInt();
    for (int i = 0; i < on; ++i) {
        const QString nh = s.value(QString("remote/history/%1/host").arg(i)).toString();
        const QString nu = s.value(QString("remote/history/%1/user").arg(i)).toString();
        const int np = s.value(QString("remote/history/%1/port").arg(i), 22).toInt();
        if (!nh.isEmpty())
            oldNotes.insert(QString("%1|%2|%3").arg(nu, nh).arg(np),
                            s.value(QString("remote/history/%1/note").arg(i)).toString());
    }
    s.setValue("remote/history/count", recs.size());
    for (int i = 0; i < recs.size(); ++i) {
        const auto &r = recs.at(i);
        s.setValue(QString("remote/history/%1/host").arg(i), r.host);
        s.setValue(QString("remote/history/%1/user").arg(i), r.user);
        s.setValue(QString("remote/history/%1/port").arg(i), r.port);
        s.setValue(QString("remote/history/%1/pass").arg(i), r.pass);
        s.setValue(QString("remote/history/%1/mode").arg(i), r.keyFile.isEmpty() ? 0 : 1);
        s.setValue(QString("remote/history/%1/key").arg(i), r.keyFile);
        s.setValue(QString("remote/history/%1/note").arg(i),
                    oldNotes.value(QString("%1|%2|%3").arg(r.user, r.host).arg(r.port)));
    }
    s.remove(QStringLiteral("remote/ctrl"));
    s.remove(QStringLiteral("remote/sftp"));
    s.sync();
}

}  // namespace RemoteRecords

class TermScreen : public QWidget
{
    Q_OBJECT
public:
    explicit TermScreen(QWidget *parent = nullptr);

    void setPty(IPty *pty) { m_pty = pty; }
    void setParser(ANSIParser *parser) { m_parser = parser; }
    void scheduleFlush();
    void setTermFont(const QFont &font);
    QFont termFont() const { return m_font; }
    void recalcGeometry();
    int cols() const { return m_cols; }
    int rows() const { return m_rows; }

    int charWidth() const;
    int lineHeight() const;

signals:
    void geometryChanged(int cols, int rows);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    bool focusNextPrevChild(bool next) override;

private:
    QPoint cellAt(const QPoint &pos) const;
    QString selectedText() const;
    void clearSelection();

    IPty *m_pty = nullptr;
    ANSIParser *m_parser = nullptr;
    QFont m_font;
    bool m_flushPending = false;
    QTimer *m_flushTimer = nullptr;
    int m_cols = 80;
    int m_rows = 24;

    bool m_selecting = false;
    QPoint m_selStart;
    QPoint m_selEnd;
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
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;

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
    void scheduleRender();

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
    bool m_passwordSent = false;
    QString m_pendingPassword;
    QByteArray m_detectBuf;
    bool m_renderPending = false;
    class QTimer *m_renderTimer = nullptr;
};

#endif // REMOTECTRLTAB_H