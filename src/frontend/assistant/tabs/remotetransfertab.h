#ifndef REMOTETRANSFERTAB_H
#define REMOTETRANSFERTAB_H

#include <QWidget>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QPushButton>
#include <QProcess>
#include <QTimer>
#include <QElapsedTimer>
#include <QTreeWidget>
#include <QFileSystemModel>
#include <QTreeView>
#include <QTextEdit>
#include <QByteArray>
#include <QListWidget>
#include <QList>
#include <QVector>
#include "remotectrltab.h"

// 单个并发传输任务：上传/下载各自拥有独立 QProcess，
// 互不阻塞；浏览/远程命令走独立“控制进程”，与传输并发执行。
struct TransferTask {
    int id = 0;
    bool isUpload = true;
    QString label;
    QString askpassFile;
    QByteArray buffer;
    QProcess *proc = nullptr;
    QElapsedTimer start;
    bool finished = false;
    int exitCode = 0;
    enum class Reason { None, User, Watchdog };
    Reason stopReason = Reason::None;

    // 看门狗/速率采样
    qint64 lastCpuTotal = -1;
    qint64 lastIoBytes = -1;
    qint64 speedBytes = 0;
    int idleSecs = 0;

    // 任务行 UI
    QListWidgetItem *rowItem = nullptr;
    QWidget *rowWidget = nullptr;
    QLabel *rowLabel = nullptr;
    QLabel *rowStatus = nullptr;
    QPushButton *rowStop = nullptr;
};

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

protected:
    void showEvent(QShowEvent *event) override;

private slots:
    void connectRemote();
    void onLocalDoubleClicked(const QModelIndex &idx);
    void onRemoteDoubleClicked(QTreeWidgetItem *item, int column);
    void goRemoteUp();
    void refreshRemote();
    void uploadSelected();
    void downloadSelected();
    void stopTransfer();
    void onReadyRead();
    void onProcessFinished(int code, QProcess::ExitStatus status);
    void onProgressTick();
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
    bool busyGuard();
    void updateStopBtn();
    void startProgress();
    bool checkNonInteractiveAuth();
    void runRemoteCmd(const QStringList &args, const QString &desc);

    // 多任务传输引擎
    int startTransfer(const QString &src, const QString &dst, bool isDir,
                      bool isUpload, const QString &label);
    void onTaskRead(TransferTask *t);
    void onTaskFinished(TransferTask *t, int code, QProcess::ExitStatus status);
    void onTaskError(TransferTask *t, QProcess::ProcessError err);
    void stopTask(TransferTask *t);
    void stopAllTasks();
    void syncTaskRows();
    QWidget *makeTaskRow(TransferTask *t);
    void updateTaskRow(TransferTask *t);
    bool hasRunningTasks() const;
    QString formatSize(qint64 bytes) const;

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
    QPushButton *m_stopBtn;
    QTextEdit *m_output;
    QLabel *m_statusBar;

    enum class Op { None, ListDir, RmCmd, MvCmd, MkdirCmd };
    Op m_op = Op::None;
    QString m_pendingDesc;
    QString m_busyHint;

    QByteArray m_buffer;
    QString m_pendingRemotePath;
    QProcess *m_process;

    bool m_processStopped = false;

    // 控制通道 askpass 临时文件（进程结束后清理）
    QString m_askpassFile;
    bool m_controlStopRequested = false;

    QTimer *m_progressTimer;
    QElapsedTimer m_opElapsed;
    bool m_staleHintShown = false;

    // 挂起看门狗：采样子进程 CPU 时间，连续极长时间无活动判定连接死锁
    qint64 m_lastCpuTotal = -1;
    int m_zeroCpuSecs = 0;

    // 多任务并发
    QListWidget *m_tasksList = nullptr;
    QLabel *m_tasksCountLabel = nullptr;
    QPushButton *m_stopAllTasksBtn = nullptr;
    QVector<TransferTask *> m_tasks;
    int m_nextTaskId = 1;
};

#endif // REMOTETRANSFERTAB_H