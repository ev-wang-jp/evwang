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

class IPty;
class ANSIParser;
class QPainter;
class QMouseEvent;
class QFocusEvent;
class QPaintEvent;

struct SshConnectionRecord {
    QString host;
    QString user;
    int port = 22;
    QString pass;
    QString keyFile;
};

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