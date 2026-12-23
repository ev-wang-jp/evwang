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

private:
    void appendText(const QString &text);
    QString targetSpec() const;
    void parseRemoteListing(const QString &text);
    void updateBreadcrumb(const QString &path);
    void updateLocalBreadcrumb(const QString &path);
    void saveRecord();
    void loadRecords();
    void refreshRecordList();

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
    QLabel *m_localBreadcrumb;
    QPushButton *m_localJumpBtn;
    QPushButton *m_localUpBtn;
    QLineEdit *m_remotePath;
    QLabel *m_remoteBreadcrumb;
    QPushButton *m_upBtn;
    QTreeWidget *m_remoteView;

    QPushButton *m_uploadBtn;
    QPushButton *m_downloadBtn;
    QTextEdit *m_output;

    QByteArray m_buffer;
    QString m_pendingRemotePath;
    QProcess *m_process;

    bool m_processStopped = false;
};

#endif // REMOTETRANSFERTAB_H