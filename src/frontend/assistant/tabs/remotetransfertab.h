#ifndef REMOTETRANSFERTAB_H
#define REMOTETRANSFERTAB_H

#include <QWidget>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QPushButton>
#include <QProcess>
#include <QTreeWidget>
#include <QFileSystemModel>
#include <QTreeView>
#include <QTextEdit>
#include <QByteArray>
#include <QListWidget>
#include <QList>
#include "remotectrltab.h"

class RemoteTransferTab : public QWidget
{
    Q_OBJECT

public:
    explicit RemoteTransferTab(QWidget *parent = nullptr);
    ~RemoteTransferTab() override;

    void shutdown();

    void connectTo(const QString &host, const QString &user, int port,
                   const QString &pass, const QString &keyFile = QString());

    void enterEmbeddedMode();

private slots:
    void connectRemote();
    void onLocalDoubleClicked(const QModelIndex &idx);
    void onRemoteDoubleClicked(QTreeWidgetItem *item, int column);
    void goRemoteUp();
    void refreshRemote();
    void uploadSelected();
    void downloadSelected();
    void onReadyRead();
    void onProcessFinished(int code, QProcess::ExitStatus status);
    void onRecordSelected();
    void onRecordDoubleClicked();
    void removeCurrentRecord();
    void onRemoteContextMenu(const QPoint &pos);
    void onLocalContextMenu(const QPoint &pos);
    void newRemoteFolder();
    void deleteRemoteItem();
    void renameRemoteItem();
    void onRemoteSelectionChanged();

private:
    void appendText(const QString &text);
    QString targetSpec() const;
    void parseRemoteListing(const QString &text);
    void saveRecord();
    void loadRecords();
    void refreshRecordList();
    QString remoteAbsPath(const QString &name) const;
    void runRemoteCmd(const QStringList &args, const QString &desc);

    QLineEdit *m_hostEdit;
    QLineEdit *m_userEdit;
    QSpinBox *m_portBox;
    QLineEdit *m_passEdit;
    QString m_keyFile;
    QPushButton *m_connectBtn;

    QListWidget *m_recordList;
    QList<SshConnectionRecord> m_sessions;

    QWidget *m_leftPanel = nullptr;
    QWidget *m_connBox = nullptr;

    QFileSystemModel *m_localModel;
    QTreeView *m_localView;
    QLineEdit *m_localPathEdit;
    QPushButton *m_localJumpBtn;
    QPushButton *m_localUpBtn;
    QLineEdit *m_remotePath;
    QPushButton *m_upBtn;
    QTreeWidget *m_remoteView;

    QPushButton *m_uploadBtn;
    QPushButton *m_downloadBtn;
    QTextEdit *m_output;
    QLabel *m_statusBar;

    enum class Op { None, ListDir, Upload, Download, RmCmd, MvCmd, MkdirCmd };
    Op m_op = Op::None;
    QString m_pendingDesc;

    QByteArray m_buffer;
    QString m_pendingRemotePath;
    QProcess *m_process;

    bool m_processStopped = false;
};

#endif // REMOTETRANSFERTAB_H