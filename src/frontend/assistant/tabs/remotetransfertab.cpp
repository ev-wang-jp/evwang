#include "remotetransfertab.h"
#include "common/sshclient.h"

#include <QTimer>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QHeaderView>
#include <QTextCursor>
#include <QSplitter>
#include <QFileInfo>
#include <QRegularExpression>
#include <QFont>
#include <QFontMetrics>
#include <QStyle>
#include <QDebug>
#include <QSettings>
#include <QMenu>
#include <QMessageBox>
#include <QInputDialog>
#include <QDir>
#include <QFile>
#include <QCoreApplication>
#include <QSizePolicy>
#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
// 读取指定进程的用户态+内核态累计 CPU 时间（毫秒）。失败返回 false。
static bool winProcessCpuMs(qint64 pid, qint64 *outTotalMs)
{
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
    if (!h)
        return false;
    FILETIME ct, et, kt, ut;
    const BOOL ok = GetProcessTimes(h, &ct, &et, &kt, &ut);
    CloseHandle(h);
    if (!ok)
        return false;
    const auto ftToMs = [](const FILETIME &f) -> qint64 {
        ULARGE_INTEGER u;
        u.LowPart = f.dwLowDateTime;
        u.HighPart = f.dwHighDateTime;
        return (qint64)(u.QuadPart / 10000);
    };
    *outTotalMs = ftToMs(kt) + ftToMs(ut);
    return true;
}

// 读取指定进程累计 IO 字节数（读/写）。失败返回 false。
static bool winProcessIoBytes(qint64 pid, qint64 *outRead, qint64 *outWrite)
{
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
    if (!h)
        return false;
    IO_COUNTERS io;
    const BOOL ok = GetProcessIoCounters(h, &io);
    CloseHandle(h);
    if (!ok)
        return false;
    *outRead = (qint64)io.ReadTransferCount;
    *outWrite = (qint64)io.WriteTransferCount;
    return true;
}
#endif

// 并发传输任务上限（对标 XFTP 的多线程传输）
static constexpr int kMaxConcurrentTasks = 4;
// 挂起看门狗阈值：在线传输时 CPU 与 IO 都在持续变化；
// 只有两者在同一采样期内都完全静止才累计，满 90 秒才判定挂起。
static constexpr int kControlWatchdogIdleSecs = 90;
static constexpr int kTaskWatchdogIdleSecs = 90;

RemoteTransferTab::RemoteTransferTab(QWidget *parent)
    : QWidget(parent)
    , m_process(new QProcess(this))
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(8, 8, 8, 8);

    auto *leftPanel = new QWidget();
    leftPanel->setFixedWidth(230);
    m_leftPanel = leftPanel;
    auto *leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setContentsMargins(0, 0, 6, 0);
    auto *recordTitle = new QLabel("连接记录");
    recordTitle->setStyleSheet("font-weight:bold; color:#cfd6df;");
    m_recordList = new QListWidget();
    m_recordList->setContextMenuPolicy(Qt::CustomContextMenu);
    m_recordList->setStyleSheet(
        "QListWidget::item{padding:6px;} "
        "QListWidget::item:selected{background:#4a90d9;color:white;}");
    leftLayout->addWidget(recordTitle);

    auto *addRecordBtn = new QPushButton("➕ 添加记录");
    addRecordBtn->setFixedHeight(26);
    leftLayout->addWidget(addRecordBtn);
    leftLayout->addWidget(m_recordList);
    connect(addRecordBtn, &QPushButton::clicked, this, [this]() {
        if (m_hostEdit->text().trimmed().isEmpty() || m_userEdit->text().trimmed().isEmpty()) {
            QMessageBox::information(this, "添加记录", "请先填写主机和用户名。");
            return;
        }
        saveRecord();
        QMessageBox::information(this, "添加记录", "已保存当前参数到连接记录。");
    });
    leftLayout->addStretch();

    auto *rightPanel = new QWidget();
    auto *rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setContentsMargins(0, 0, 0, 0);

    auto *connBox = new QWidget();
    m_connBox = connBox;
    auto *connLayout = new QHBoxLayout(connBox);
    connLayout->setContentsMargins(0, 0, 0, 0);
    connLayout->addWidget(new QLabel("主机:"));
    m_hostEdit = new QLineEdit("192.168.1.1");
    m_hostEdit->setFixedWidth(150);
    connLayout->addWidget(m_hostEdit);

    connLayout->addWidget(new QLabel("用户:"));
    m_userEdit = new QLineEdit("root");
    m_userEdit->setFixedWidth(80);
    connLayout->addWidget(m_userEdit);

    connLayout->addWidget(new QLabel("端口:"));
    m_portBox = new QSpinBox();
    m_portBox->setRange(1, 65535);
    m_portBox->setValue(22);
    m_portBox->setFixedWidth(65);
    connLayout->addWidget(m_portBox);

    connLayout->addWidget(new QLabel("密码:"));
    m_passEdit = new QLineEdit();
    m_passEdit->setEchoMode(QLineEdit::Password);
    m_passEdit->setFixedWidth(110);
    m_passEdit->setPlaceholderText("留空=用密钥");
    connLayout->addWidget(m_passEdit);

    m_connectBtn = new QPushButton("连接");
    connLayout->addWidget(m_connectBtn);
    connLayout->addStretch();
    rightLayout->addWidget(connBox);

    auto *splitter = new QSplitter(Qt::Horizontal);

    auto *localBox = new QWidget();
    auto *localLayout = new QVBoxLayout(localBox);
    localLayout->setContentsMargins(0, 0, 0, 0);
    localLayout->setSpacing(4);

    auto *localPathRow = new QHBoxLayout();
    localPathRow->setSpacing(4);
    QStyle *st = this->style();
    m_localUpBtn = new QPushButton();
    m_localUpBtn->setIcon(st->standardIcon(QStyle::SP_FileDialogBack));
    m_localUpBtn->setIconSize(QSize(16, 16));
    m_localUpBtn->setFixedSize(32, 28);
    m_localUpBtn->setToolTip("返回上级目录");
    m_localUpBtn->setStyleSheet(
        "QPushButton{background:#3b3b3b;border:1px solid #4a4a4a;color:#cfd6df;border-radius:4px;}"
        "QPushButton:hover{background:#4a90d9;border-color:#4a90d9;color:white;}"
        "QPushButton:disabled{color:#484f58;background:#21262d;border-color:#30363d;}");
    localPathRow->addWidget(m_localUpBtn);

    m_localPathEdit = new QLineEdit(QDir::homePath());
    m_localPathEdit->setPlaceholderText("输入本地完整路径后回车跳转");
    m_localPathEdit->setStyleSheet("QLineEdit{color:#cfd6df;background:#23272e;"
        "border:1px solid #4a90d9;padding:4px 8px;border-radius:4px;}");
    localPathRow->addWidget(m_localPathEdit, 1);

    m_localJumpBtn = new QPushButton();
    m_localJumpBtn->setIcon(st->standardIcon(QStyle::SP_BrowserReload));
    m_localJumpBtn->setIconSize(QSize(16, 16));
    m_localJumpBtn->setFixedSize(28, 28);
    m_localJumpBtn->setToolTip("刷新本地目录");
    m_localJumpBtn->setStyleSheet(
        "QPushButton{background:#3b3b3b;border:1px solid #4a4a4a;color:#cfd6df;border-radius:4px;}"
        "QPushButton:hover{background:#4a90d9;border-color:#4a90d9;color:white;}");
    localPathRow->addWidget(m_localJumpBtn);
    localLayout->addLayout(localPathRow);

    m_localModel = new QFileSystemModel(this);
    m_localModel->setRootPath(QDir::homePath());
    m_localModel->setFilter(QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot);

    m_localView = new QTreeView();
    m_localView->setModel(m_localModel);
    m_localView->setRootIndex(m_localModel->index(QDir::homePath()));
    m_localView->header()->setSectionResizeMode(QHeaderView::Interactive);
    m_localView->header()->setStretchLastSection(false);
    m_localView->header()->setMinimumSectionSize(50);
    m_localView->header()->resizeSection(0, 340);
    m_localView->header()->resizeSection(1, 90);
    m_localView->header()->resizeSection(2, 110);
    m_localView->header()->resizeSection(3, 150);
    connect(m_localModel, &QFileSystemModel::directoryLoaded,
            this, [this](const QString &) {
        QFontMetrics fm(m_localView->font());
        int w = 340;
        const QModelIndex root = m_localView->rootIndex();
        for (int row = 0, n = m_localModel->rowCount(root); row < n; ++row) {
            w = qMax(w, fm.horizontalAdvance(m_localModel->index(row, 0, root).data().toString()) + 28);
        }
        m_localView->header()->resizeSection(0, qMin(w, 900));
        m_localView->viewport()->update();
    });
    m_localView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_localView->setStyleSheet(
        "QTreeView{color:#cfd6df;background:#1c1f24;border:1px solid #3a4149;}"
        "QTreeView::item{padding:2px 4px;}"
        "QTreeView::item:selected{background:#4a90d9;color:white;}");
    localLayout->addWidget(m_localView);
    splitter->addWidget(localBox);
    localBox->setMinimumWidth(220);

    auto *actionBar = new QWidget();
    actionBar->setFixedWidth(48);
    auto *actionLayout = new QVBoxLayout(actionBar);
    actionLayout->setContentsMargins(2, 4, 2, 4);
    actionLayout->setSpacing(8);
    actionLayout->addStretch();
    m_uploadBtn = new QPushButton();
    m_uploadBtn->setIcon(st->standardIcon(QStyle::SP_ArrowRight));
    m_uploadBtn->setIconSize(QSize(22, 22));
    m_uploadBtn->setFixedSize(40, 36);
    m_uploadBtn->setCursor(Qt::PointingHandCursor);
    m_uploadBtn->setToolTip("上传: 本地 → 远程");
    m_uploadBtn->setStyleSheet(
        "QPushButton{background:#3b3b3b;border:1px solid #4a4a4a;color:#cfd6df;border-radius:4px;}"
        "QPushButton:hover{background:#4a90d9;border-color:#4a90d9;color:white;}");
    m_downloadBtn = new QPushButton();
    m_downloadBtn->setIcon(st->standardIcon(QStyle::SP_ArrowLeft));
    m_downloadBtn->setIconSize(QSize(22, 22));
    m_downloadBtn->setFixedSize(40, 36);
    m_downloadBtn->setCursor(Qt::PointingHandCursor);
    m_downloadBtn->setToolTip("下载: 远程 → 本地");
    m_downloadBtn->setStyleSheet(
        "QPushButton{background:#3b3b3b;border:1px solid #4a4a4a;color:#cfd6df;border-radius:4px;}"
        "QPushButton:hover{background:#4a90d9;border-color:#4a90d9;color:white;}");
    m_stopBtn = new QPushButton();
    m_stopBtn->setIcon(st->standardIcon(QStyle::SP_MediaStop));
    m_stopBtn->setIconSize(QSize(20, 20));
    m_stopBtn->setFixedSize(40, 36);
    m_stopBtn->setCursor(Qt::PointingHandCursor);
    m_stopBtn->setToolTip("停止全部任务（传输 + 浏览命令）");
    m_stopBtn->setStyleSheet(
        "QPushButton{background:#5a2d2d;border:1px solid #7a3b3b;color:#ffd7d7;border-radius:4px;}"
        "QPushButton:hover{background:#c0392b;border-color:#c0392b;color:white;}");
    m_stopBtn->setEnabled(false);
    connect(m_stopBtn, &QPushButton::clicked, this, &RemoteTransferTab::stopTransfer);
    actionLayout->addWidget(m_uploadBtn);
    actionLayout->addWidget(m_downloadBtn);
    actionLayout->addWidget(m_stopBtn);
    actionLayout->addStretch();
    splitter->addWidget(actionBar);

    auto *remoteBox = new QWidget();
    auto *remoteLayout = new QVBoxLayout(remoteBox);
    remoteLayout->setContentsMargins(0, 0, 0, 0);
    remoteLayout->setSpacing(4);

    auto *remotePathRow = new QHBoxLayout();
    remotePathRow->setSpacing(4);
    m_upBtn = new QPushButton();
    m_upBtn->setIcon(st->standardIcon(QStyle::SP_FileDialogBack));
    m_upBtn->setIconSize(QSize(16, 16));
    m_upBtn->setFixedSize(32, 28);
    m_upBtn->setToolTip("返回上级目录");
    m_upBtn->setStyleSheet(
        "QPushButton{background:#3b3b3b;border:1px solid #4a4a4a;color:#cfd6df;border-radius:4px;}"
        "QPushButton:hover{background:#4a90d9;border-color:#4a90d9;color:white;}"
        "QPushButton:disabled{color:#484f58;background:#21262d;border-color:#30363d;}");
    remotePathRow->addWidget(m_upBtn);

    m_remotePath = new QLineEdit("/");
    m_remotePath->setPlaceholderText("输入远程完整路径后回车跳转");
    m_remotePath->setStyleSheet("QLineEdit{color:#cfd6df;background:#23272e;"
        "border:1px solid #4a90d9;padding:4px 8px;border-radius:4px;}");
    remotePathRow->addWidget(m_remotePath, 1);

    auto *refreshBtn = new QPushButton();
    refreshBtn->setIcon(st->standardIcon(QStyle::SP_BrowserReload));
    refreshBtn->setIconSize(QSize(16, 16));
    refreshBtn->setFixedSize(28, 28);
    refreshBtn->setToolTip("刷新当前目录");
    refreshBtn->setStyleSheet(
        "QPushButton{background:#3b3b3b;border:1px solid #4a4a4a;color:#cfd6df;border-radius:4px;}"
        "QPushButton:hover{background:#4a90d9;border-color:#4a90d9;color:white;}");
    remotePathRow->addWidget(refreshBtn);
    remoteLayout->addLayout(remotePathRow);

    m_remoteView = new QTreeWidget();
    m_remoteView->setHeaderLabels({"名称", "类型", "大小", "修改时间"});
    m_remoteView->header()->setSectionResizeMode(QHeaderView::Interactive);
    m_remoteView->header()->setStretchLastSection(true);
    m_remoteView->header()->setMinimumSectionSize(50);
    m_remoteView->header()->resizeSection(0, 340);
    m_remoteView->header()->resizeSection(1, 70);
    m_remoteView->header()->resizeSection(2, 90);
    m_remoteView->header()->resizeSection(3, 150);
    m_remoteView->setRootIsDecorated(true);
    m_remoteView->setIconSize(QSize(16, 16));
    m_remoteView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_remoteView->setStyleSheet(
        "QTreeWidget{color:#cfd6df;background:#1c1f24;border:1px solid #3a4149;}"
        "QTreeWidget::item{padding:2px 4px;}"
        "QTreeWidget::item:selected{background:#4a90d9;color:white;}");
    remoteLayout->addWidget(m_remoteView);
    splitter->addWidget(remoteBox);
    remoteBox->setMinimumWidth(220);

    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(2, 1);
    splitter->setSizes({360, 64, 360});
    rightLayout->addWidget(splitter, 1);

    // 多任务传输栏：每个上传/下载一行，可同时跑多个任务，也可随时单个停止
    auto *tasksBox = new QWidget();
    tasksBox->setStyleSheet("QWidget{background:#161b22;border:1px solid #30363d;border-radius:4px;}");
    auto *tasksLay = new QVBoxLayout(tasksBox);
    tasksLay->setContentsMargins(0, 0, 0, 0);
    tasksLay->setSpacing(0);
    auto *tasksHeaderLay = new QHBoxLayout();
    tasksHeaderLay->setContentsMargins(6, 2, 6, 0);
    auto *tasksTitle = new QLabel("🚚 传输任务");
    tasksTitle->setStyleSheet("color:#8b949e;background:transparent;font-size:11px;font-weight:bold;");
    m_tasksCountLabel = new QLabel("0");
    m_tasksCountLabel->setStyleSheet("color:#8b949e;background:transparent;font-size:11px;");
    m_stopAllTasksBtn = new QPushButton("全部停止");
    m_stopAllTasksBtn->setFixedSize(64, 22);
    m_stopAllTasksBtn->setEnabled(false);
    m_stopAllTasksBtn->setCursor(Qt::PointingHandCursor);
    m_stopAllTasksBtn->setStyleSheet(
        "QPushButton{background:#3b3b3b;border:1px solid #4a4a4a;color:#cfd6df;border-radius:3px;font-size:11px;}"
        "QPushButton:hover{background:#c0392b;border-color:#c0392b;color:white;}"
        "QPushButton:disabled{color:#484f58;background:#21262d;border-color:#30363d;}");
    connect(m_stopAllTasksBtn, &QPushButton::clicked, this, &RemoteTransferTab::stopAllTasks);
    tasksHeaderLay->addWidget(tasksTitle);
    tasksHeaderLay->addWidget(m_tasksCountLabel);
    tasksHeaderLay->addStretch();
    tasksHeaderLay->addWidget(m_stopAllTasksBtn);
    tasksLay->addLayout(tasksHeaderLay);

    m_tasksList = new QListWidget();
    m_tasksList->setMaximumHeight(150);
    m_tasksList->setMinimumHeight(48);
    m_tasksList->setSelectionMode(QAbstractItemView::NoSelection);
    m_tasksList->setFocusPolicy(Qt::NoFocus);
    m_tasksList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_tasksList->setStyleSheet(
        "QListWidget{background:#0d1117;color:#c9d1d9;border:none;border-top:1px solid #30363d;}"
        "QListWidget::item{padding:1px 2px;border:none;}");
    tasksLay->addWidget(m_tasksList, 1);
    rightLayout->addWidget(tasksBox);

    auto *logBox = new QWidget();
    logBox->setStyleSheet("QWidget{background:#161b22;border:1px solid #30363d;border-radius:4px;}");
    auto *logLay = new QVBoxLayout(logBox);
    logLay->setContentsMargins(0, 0, 0, 0);
    logLay->setSpacing(0);
    auto *logHeader = new QLabel("  传输日志");
    logHeader->setFixedHeight(22);
    logHeader->setStyleSheet("color:#8b949e;background:#21262d;border-bottom:1px solid #30363d;font-size:11px;font-weight:bold;");
    logLay->addWidget(logHeader);
    m_output = new QTextEdit();
    m_output->setReadOnly(true);
    m_output->setMinimumHeight(100);
    m_output->setStyleSheet(
        "QTextEdit{background:#0d1117;color:#c9d1d9;font-family:'Consolas';font-size:12px;border:none;padding:4px;}"
        "QScrollBar:vertical{background:#161b22;width:10px;}"
        "QScrollBar::handle:vertical{background:#30363d;border-radius:4px;min-height:20px;}"
        "QScrollBar::handle:vertical:hover{background:#484f58;}"
        "QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}");
    logLay->addWidget(m_output, 1);
    rightLayout->addWidget(logBox, 1);

    m_statusBar = new QLabel("就绪");
    m_statusBar->setFixedHeight(22);
    m_statusBar->setStyleSheet(
        "color:#8b949e;background:#161b22;border-top:1px solid #30363d;"
        "padding:2px 8px;font-size:11px;");
    rightLayout->addWidget(m_statusBar);

    auto *outerSplitter = new QSplitter(Qt::Horizontal);
    outerSplitter->addWidget(leftPanel);
    outerSplitter->addWidget(rightPanel);
    outerSplitter->setStretchFactor(1, 1);
    outerSplitter->setSizes({230, 800});
    mainLayout->addWidget(outerSplitter, 1);

    connect(m_recordList, &QListWidget::itemClicked,
            this, &RemoteTransferTab::onRecordSelected);
    connect(m_recordList, &QListWidget::itemDoubleClicked,
            this, &RemoteTransferTab::onRecordDoubleClicked);
    connect(m_recordList, &QListWidget::customContextMenuRequested, this,
            [this](const QPoint &pos) {
                QMenu menu(this);
                menu.addAction("删除该记录", this, &RemoteTransferTab::removeCurrentRecord);
                menu.exec(m_recordList->viewport()->mapToGlobal(pos));
            });

    connect(m_connectBtn, &QPushButton::clicked, this, &RemoteTransferTab::connectRemote);
    connect(refreshBtn, &QPushButton::clicked, this, &RemoteTransferTab::refreshRemote);
    connect(m_remotePath, &QLineEdit::returnPressed, this, &RemoteTransferTab::refreshRemote);
    connect(m_upBtn, &QPushButton::clicked, this, &RemoteTransferTab::goRemoteUp);
    connect(m_localView, &QTreeView::doubleClicked,
            this, &RemoteTransferTab::onLocalDoubleClicked);
    connect(m_remoteView, &QTreeWidget::itemDoubleClicked,
            this, &RemoteTransferTab::onRemoteDoubleClicked);
    connect(m_uploadBtn, &QPushButton::clicked, this, &RemoteTransferTab::uploadSelected);
    connect(m_downloadBtn, &QPushButton::clicked, this, &RemoteTransferTab::downloadSelected);

    connect(m_remoteView, &QTreeWidget::customContextMenuRequested,
            this, &RemoteTransferTab::onRemoteContextMenu);
    connect(m_localView, &QTreeView::customContextMenuRequested,
            this, &RemoteTransferTab::onLocalContextMenu);
    connect(m_localView, &QTreeView::clicked,
            this, [this](const QModelIndex &idx) {
                if (!idx.isValid()) return;
                const QString path = m_localModel->filePath(idx);
                if (m_statusBar) m_statusBar->setText(QString("本地: %1").arg(path));
            });

    connect(m_localUpBtn, &QPushButton::clicked, this, [this]() {
        QModelIndex idx = m_localView->rootIndex();
        if (idx.parent().isValid()) {
            m_localView->setRootIndex(idx.parent());
            const QString parentPath = m_localModel->filePath(idx.parent());
            m_localPathEdit->setText(parentPath);
        }
    });
    connect(m_localJumpBtn, &QPushButton::clicked, this, [this]() {
        QString path = m_localModel->filePath(m_localView->rootIndex());
        m_localModel->setRootPath("");
        m_localModel->setRootPath(path);
        m_localView->setRootIndex(m_localModel->index(path));
        appendText("[刷新] 本地目录已更新\n");
    });

    connect(m_localPathEdit, &QLineEdit::returnPressed, this, [this]() {
        QString path = m_localPathEdit->text().trimmed();
        if (path.isEmpty()) return;
        QModelIndex idx = m_localModel->index(path);
        if (idx.isValid()) {
            m_localView->setRootIndex(idx);
            m_localPathEdit->setText(path);
        } else {
            appendText(QString("[无效路径] %1\n").arg(path));
        }
    });

    connect(m_process, &QProcess::readyReadStandardOutput, this, &RemoteTransferTab::onReadyRead);
    connect(m_process, &QProcess::readyReadStandardError, this, &RemoteTransferTab::onReadyRead);
    connect(m_process, SIGNAL(finished(int, QProcess::ExitStatus)),
            this, SLOT(onProcessFinished(int, QProcess::ExitStatus)));
    m_progressTimer = new QTimer(this);
    m_progressTimer->setInterval(1000);
    connect(m_progressTimer, &QTimer::timeout, this, &RemoteTransferTab::onProgressTick);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError err) {
        // 主动停止/看门狗终止时的 Crashed 提示由结束流程统一处理，避免误报
        if (m_controlStopRequested)
            return;
        const QString msg = m_process->errorString();
        appendText(QString("\n[启动失败] %1（错误码 %2）\n")
                       .arg(msg.isEmpty() ? QStringLiteral("无法启动外部程序") : msg)
                       .arg(int(err)));
    });

    m_localPathEdit->setText(QDir::homePath());
    m_remotePath->setText("/");

    loadRecords();
    refreshRecordList();
}

void RemoteTransferTab::shutdown()
{
    if (m_processStopped)
        return;
    m_processStopped = true;
    if (m_process && m_process->state() != QProcess::NotRunning)
        m_process->kill();
    if (!m_askpassFile.isEmpty()) {
        QFile::remove(m_askpassFile);
        m_askpassFile.clear();
    }
    for (TransferTask *t : m_tasks) {
        if (!t->askpassFile.isEmpty())
            QFile::remove(t->askpassFile);
        if (t->proc) {
            t->proc->disconnect(this);
            t->proc->kill();
            t->proc->deleteLater();
        }
    }
    for (TransferTask *t : m_tasks)
        delete t;
    m_tasks.clear();
}

RemoteTransferTab::~RemoteTransferTab()
{
    shutdown();
}

void RemoteTransferTab::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    // 每次显示都重读共享连接记录：在「工具 → 设置 → 远程」新增/删除后立即可见
    loadRecords();
    refreshRecordList();
}

QString RemoteTransferTab::targetSpec() const
{
    return m_userEdit->text().trimmed() + "@" + m_hostEdit->text().trimmed();
}

void RemoteTransferTab::connectRemote()
{
    if (m_hostEdit->text().trimmed().isEmpty() || m_userEdit->text().trimmed().isEmpty()) {
        appendText("请填写主机和用户名。\n");
        return;
    }
    appendText("正在连接 " + targetSpec() + " ...\n");
    saveRecord();
    refreshRemote();
}

void RemoteTransferTab::connectTo(const QString &host, const QString &user, int port,
                                  const QString &pass, const QString &keyFile)
{
    m_hostEdit->setText(host);
    m_userEdit->setText(user);
    m_portBox->setValue(port);
    m_passEdit->setText(pass);
    m_keyFile = keyFile;
    connectRemote();
}

void RemoteTransferTab::enterEmbeddedMode()
{
    if (m_leftPanel)
        m_leftPanel->hide();
    if (m_connBox)
        m_connBox->hide();
}

static const SshClient::Client &sshClient()
{
    static SshClient::Client c = SshClient::detect();
    return c;
}

static QStringList baseSshArgs(const QString &user, const QString &host, int port,
                              const QString &pass, const QString &keyFile)
{
    QStringList args = SshClient::sshArgs(sshClient(), user, host, port, keyFile, /*tty=*/false);
    return SshClient::appendPlinkPassword(sshClient(), args, pass);
}

bool RemoteTransferTab::checkNonInteractiveAuth()
{
    const QString pass = m_passEdit->text();
    const QString err = SshClient::nonInteractiveAuthCheck(sshClient(), m_keyFile, pass);
    if (!err.isEmpty()) {
        appendText(QString("\n[认证检查] %1\n").arg(err));
        return false;
    }
    return true;
}

void RemoteTransferTab::refreshRemote()
{
    const QString host = m_hostEdit->text().trimmed();
    const QString user = m_userEdit->text().trimmed();
    if (host.isEmpty() || user.isEmpty()) {
        appendText("请先填写主机和用户名。\n");
        return;
    }
    if (busyGuard())
        return;
    if (!checkNonInteractiveAuth())
        return;

    const QString path = m_remotePath->text().trimmed();
    m_pendingRemotePath = path;
    m_buffer.clear();
    m_op = Op::ListDir;
    m_busyHint = QString("刷新目录 %1").arg(path);
    updateStopBtn();

    QStringList args = baseSshArgs(user, host, m_portBox->value(),
                                   m_passEdit->text(), m_keyFile);
    args << "ls" << "-la" << path;

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    m_askpassFile = SshClient::applyPasswordEnv(sshClient(), env, m_passEdit->text());
    m_process->setProcessEnvironment(env);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_process->start(sshClient().sshExe, args);
    startProgress();
}

void RemoteTransferTab::goRemoteUp()
{
    QString path = m_remotePath->text().trimmed();
    int pos = path.lastIndexOf('/');
    if (pos <= 0)
        path = "/";
    else
        path = path.left(pos);
    m_remotePath->setText(path);
    refreshRemote();
}

void RemoteTransferTab::onLocalDoubleClicked(const QModelIndex &idx)
{
    if (!idx.isValid())
        return;
    const QString path = m_localModel->filePath(idx);
    const QFileInfo fi(path);
    if (fi.isDir()) {
        m_localView->setRootIndex(idx);
        m_localPathEdit->setText(path);
        QFontMetrics fm(m_localView->font());
        int w = 340;
        for (int row = 0, n = m_localModel->rowCount(idx); row < n; ++row) {
            w = qMax(w, fm.horizontalAdvance(m_localModel->index(row, 0, idx).data().toString()) + 28);
        }
        m_localView->header()->resizeSection(0, qMin(w, 900));
        m_localView->viewport()->update();
    }
}

void RemoteTransferTab::onRemoteDoubleClicked(QTreeWidgetItem *item, int column)
{
    Q_UNUSED(column);
    if (!item)
        return;
    const QString type = item->text(1);
    if (type == "目录") {
        const QString name = item->text(0);
        QString path = m_remotePath->text().trimmed();
        if (!path.endsWith('/'))
            path += "/";
        m_remotePath->setText(path + name);
        refreshRemote();
    }
}

void RemoteTransferTab::uploadSelected()
{
    const QModelIndex idx = m_localView->currentIndex();
    if (!idx.isValid()) {
        appendText("请在左侧选中一个本地文件或目录后上传。\n");
        return;
    }
    const QString localPath = m_localModel->filePath(idx);
    const QString localName = m_localModel->fileName(idx);
    const bool isDir = m_localModel->isDir(idx);
    const QString remoteDir = m_remotePath->text().trimmed();
    const QString label = QString("上传 %1%2 → %3")
                              .arg(localName, isDir ? "/" : "", remoteDir);
    startTransfer(localPath, remoteDir + "/", isDir, true, label);
}

void RemoteTransferTab::downloadSelected()
{
    QTreeWidgetItem *item = m_remoteView->currentItem();
    if (!item) {
        appendText("请在右侧选中一个远程文件或目录后下载。\n");
        return;
    }
    const bool isDir = (item->text(1) == "目录");
    const QString remoteName = item->text(0);
    const QString localDir = m_localModel->filePath(m_localView->rootIndex());
    const QString remoteAbs = m_remotePath->text().trimmed()
            + (m_remotePath->text().endsWith('/') ? "" : "/")
            + remoteName;
    const QString label = QString("下载 %1%2 → %3")
                              .arg(remoteName, isDir ? "/" : "", localDir);
    startTransfer(remoteAbs, localDir, isDir, false, label);
}

void RemoteTransferTab::onReadyRead()
{
    const QByteArray data = m_process->readAllStandardOutput();
    if (!data.isEmpty())
        m_buffer += data;
}

void RemoteTransferTab::parseRemoteListing(const QString &text)
{
    m_remoteView->clear();

    QStyle *style = this->style();
    const QIcon dirIcon = style->standardIcon(QStyle::SP_DirIcon);
    const QIcon fileIcon = style->standardIcon(QStyle::SP_FileIcon);

    const QStringList lines = text.split('\n');
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty())
            continue;
        if (line.startsWith("total ", Qt::CaseInsensitive))
            continue;
        if (line.startsWith('-') || line.startsWith('d') || line.startsWith('l')) {
            const bool isDir = line.startsWith('d');
            const QStringList parts = line.split(QRegularExpression("\\s+"));
            QString name;
            if (parts.size() >= 9)
                name = parts.mid(8).join(" ");
            if (name.isEmpty() || name == "." || name == "..")
                continue;

            QString size;
            if (parts.size() >= 5)
                size = parts[4];

            QString time;
            if (parts.size() >= 8)
                time = QString("%1 %2 %3").arg(parts[5], parts[6], parts[7]);

            auto *item = new QTreeWidgetItem({name, isDir ? "目录" : "文件", size, time});
            item->setIcon(0, isDir ? dirIcon : fileIcon);
            if (isDir) {
                QFont f = item->font(0);
                f.setBold(true);
                item->setFont(0, f);
            }
            m_remoteView->addTopLevelItem(item);
        }
    }

    QFontMetrics rfm(m_remoteView->font());
    int rw = 340;
    for (int i = 0, n = m_remoteView->topLevelItemCount(); i < n; ++i) {
        const QTreeWidgetItem *it = m_remoteView->topLevelItem(i);
        if (it)
            rw = qMax(rw, rfm.horizontalAdvance(it->text(0)) + 28);
    }
    m_remoteView->header()->resizeSection(0, qMin(rw, 900));
    m_remoteView->viewport()->update();

    m_remotePath->setText(m_pendingRemotePath);
}

void RemoteTransferTab::onProcessFinished(int code, QProcess::ExitStatus status)
{
    const QString text = QString::fromUtf8(m_buffer).trimmed();

    if (m_op == Op::RmCmd || m_op == Op::MvCmd || m_op == Op::MkdirCmd) {
        if (code == 0) {
            appendText(QString("✓ %1完成\n").arg(m_pendingDesc));
            QTimer::singleShot(200, this, &RemoteTransferTab::refreshRemote);
        } else {
            appendText(QString("✗ %1失败 (exit=%2)\n").arg(m_pendingDesc).arg(code));
            if (!text.isEmpty())
                appendText("  " + text + "\n");
        }
    } else if (code == 0 && (text.contains("total ") || text.contains("\n-") || text.contains("\nd"))) {
        parseRemoteListing(text);
        appendText(QString("✓ 已加载 %1 (%2 字节输出)\n")
                       .arg(m_pendingRemotePath).arg(text.size()));
    } else if (text.contains("Permission denied", Qt::CaseInsensitive)) {
        parseRemoteListing("");
        appendText("⛔ 认证失败 " + m_pendingRemotePath + "\n");
        appendText("  " + text + "\n");
    } else if (code != 0) {
        appendText(QString("✗ 失败 (exit=%1)\n").arg(code));
        if (!text.isEmpty())
            appendText("  " + text + "\n");
    } else if (!text.isEmpty()) {
        appendText(text + "\n");
    } else {
        appendText("(无输出)\n");
    }

    if (!m_askpassFile.isEmpty()) {
        QFile::remove(m_askpassFile);
        m_askpassFile.clear();
    }
    m_buffer.clear();
    m_op = Op::None;
    m_pendingDesc.clear();
    m_busyHint.clear();
    m_lastCpuTotal = -1;
    m_zeroCpuSecs = 0;
    m_controlStopRequested = false;
    if (m_progressTimer && !hasRunningTasks())
        m_progressTimer->stop();
    m_statusBar->setText("就绪");
    updateStopBtn();
}

int RemoteTransferTab::startTransfer(const QString &src, const QString &dst, bool isDir,
                                     bool isUpload, const QString &label)
{
    if (!checkNonInteractiveAuth())
        return -1;
    if (m_tasks.size() - int(std::count_if(m_tasks.cbegin(), m_tasks.cend(),
                                           [](TransferTask *t) { return t->finished; }))
        >= kMaxConcurrentTasks) {
        appendText(QString("⚠ 同时最多 %1 个传输任务，请等待现有任务完成。\n")
                       .arg(kMaxConcurrentTasks));
        return -1;
    }

    auto *t = new TransferTask;
    t->id = m_nextTaskId++;
    t->isUpload = isUpload;
    t->label = label;
    t->proc = new QProcess(this);
    t->proc->setProcessChannelMode(QProcess::MergedChannels);
    t->start.start();
    t->rowItem = new QListWidgetItem();
    t->rowWidget = makeTaskRow(t);
    t->rowItem->setSizeHint(t->rowWidget->sizeHint());
    m_tasksList->addItem(t->rowItem);
    m_tasksList->setItemWidget(t->rowItem, t->rowWidget);
    m_tasks.append(t);
    appendText(QString("%1 ...\n").arg(label));
    updateStopBtn();

    const QString user = m_userEdit->text().trimmed();
    const QString host = m_hostEdit->text().trimmed();
    QStringList args = SshClient::scpArgs(
        sshClient(), user, host, m_portBox->value(), m_keyFile,
        src, dst, isDir, isUpload);
    args = SshClient::appendPlinkPassword(sshClient(), args, m_passEdit->text());

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    t->askpassFile = SshClient::applyPasswordEnv(sshClient(), env, m_passEdit->text());
    t->proc->setProcessEnvironment(env);
    connect(t->proc, &QProcess::readyRead, this, [this, t] { onTaskRead(t); });
    connect(t->proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, t](int c, QProcess::ExitStatus s) { onTaskFinished(t, c, s); });
    connect(t->proc, &QProcess::errorOccurred, this,
            [this, t](QProcess::ProcessError e) { onTaskError(t, e); });

    t->proc->start(sshClient().scpExe.isEmpty() ? sshClient().sshExe : sshClient().scpExe, args);
    if (!m_progressTimer)
        m_progressTimer = new QTimer(this);
    if (!m_progressTimer->isActive()) {
        m_progressTimer->setInterval(1000);
        m_progressTimer->start();
    }
    updateTaskRow(t);
    return t->id;
}

void RemoteTransferTab::onTaskRead(TransferTask *t)
{
    if (!t || !t->proc || t->finished)
        return;
    const QByteArray data = t->proc->readAllStandardOutput();
    if (!data.isEmpty()) {
        // 输出即活动：重置看门狗静默计时 + 刷新速率显示
        t->idleSecs = 0;
        appendText(QString::fromUtf8(data));
    }
}

void RemoteTransferTab::onTaskFinished(TransferTask *t, int code, QProcess::ExitStatus status)
{
    if (!t || t->finished)
        return;
    t->finished = true;
    t->exitCode = code;
    appendText(QString("%1: %2 (exit=%3, 耗时 %4s)\n")
                   .arg(t->label)
                   .arg(code == 0 ? QStringLiteral("完成") : QStringLiteral("失败"))
                   .arg(code)
                   .arg(t->start.elapsed() / 1000));
    if (code == 0 && t->isUpload)
        QTimer::singleShot(300, this, &RemoteTransferTab::refreshRemote);
    if (!t->askpassFile.isEmpty()) {
        QFile::remove(t->askpassFile);
        t->askpassFile.clear();
    }
    updateTaskRow(t);
    updateStopBtn();
    QTimer::singleShot(2500, this, [this] { syncTaskRows(); });
    if (!hasRunningTasks() && m_progressTimer)
        m_progressTimer->stop();
}

void RemoteTransferTab::onTaskError(TransferTask *t, QProcess::ProcessError err)
{
    if (!t || t->finished || t->stopReason != TransferTask::Reason::None)
        return;
    if (err != QProcess::Crashed) {
        const QString msg = t->proc->errorString();
        appendText(QString("[启动失败] %1（错误码 %2）\n")
                       .arg(msg.isEmpty() ? QStringLiteral("无法启动外部程序") : msg)
                       .arg(int(err)));
    }
    if (err == QProcess::FailedToStart) {
        // 启动失败时不会发出 finished 信号，手动收尾
        onTaskFinished(t, -1, QProcess::NormalExit);
    }
}

void RemoteTransferTab::stopTask(TransferTask *t)
{
    if (!t || t->finished)
        return;
    t->stopReason = TransferTask::Reason::User;
    if (t->proc && t->proc->state() != QProcess::NotRunning)
        t->proc->kill();
    t->finished = true;
    appendText(QString("⏹ %1 已停止。\n").arg(t->label));
    if (!t->askpassFile.isEmpty()) {
        QFile::remove(t->askpassFile);
        t->askpassFile.clear();
    }
    updateTaskRow(t);
    updateStopBtn();
    QTimer::singleShot(2500, this, [this] { syncTaskRows(); });
    if (!hasRunningTasks() && m_progressTimer)
        m_progressTimer->stop();
}

void RemoteTransferTab::stopAllTasks()
{
    for (TransferTask *t : m_tasks)
        stopTask(t);
}

bool RemoteTransferTab::hasRunningTasks() const
{
    for (const TransferTask *t : m_tasks)
        if (!t->finished)
            return true;
    return false;
}

QString RemoteTransferTab::formatSize(qint64 bytes) const
{
    if (bytes < 1024)
        return QString("%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return QString("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    if (bytes < 1024LL * 1024 * 1024)
        return QString("%1 MB").arg(bytes / (1024.0 * 1024), 0, 'f', 1);
    return QString("%1 GB").arg(bytes / (1024.0 * 1024 * 1024), 0, 'f', 2);
}

QWidget *RemoteTransferTab::makeTaskRow(TransferTask *t)
{
    auto *row = new QWidget();
    auto *lay = new QHBoxLayout(row);
    lay->setContentsMargins(4, 2, 4, 2);
    lay->setSpacing(8);
    t->rowLabel = new QLabel(t->label);
    t->rowLabel->setStyleSheet("background:transparent;color:#d0d7de;font-size:11px;");
    t->rowLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    t->rowStatus = new QLabel("⏳ 进行中");
    t->rowStatus->setStyleSheet("background:transparent;color:#58a6ff;font-size:11px;");
    t->rowStatus->setMinimumWidth(110);
    t->rowStatus->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    t->rowStop = new QPushButton("停止");
    t->rowStop->setFixedSize(48, 22);
    t->rowStop->setCursor(Qt::PointingHandCursor);
    t->rowStop->setStyleSheet(
        "QPushButton{background:#3b3b3b;border:1px solid #4a4a4a;color:#cfd6df;border-radius:3px;font-size:11px;}"
        "QPushButton:hover{background:#c0392b;border-color:#c0392b;color:white;}");
    connect(t->rowStop, &QPushButton::clicked, this, [this, t] { stopTask(t); });
    lay->addWidget(t->rowLabel, 1);
    lay->addWidget(t->rowStatus);
    lay->addWidget(t->rowStop);
    return row;
}

void RemoteTransferTab::updateTaskRow(TransferTask *t)
{
    if (!t || !t->rowStatus || !t->rowStop || !t->rowItem)
        return;
    if (t->finished) {
        const bool ok = (t->exitCode == 0);
        t->rowStatus->setText(ok ? "✓ 完成" : QString("✗ 失败 (%1)").arg(t->exitCode));
        t->rowStatus->setStyleSheet(ok ? "background:transparent;color:#3fb950;font-size:11px;"
                                       : "background:transparent;color:#f85149;font-size:11px;");
        t->rowStop->setEnabled(false);
        t->rowStop->setText("停止");
        return;
    }
    const qint64 secs = t->start.elapsed() / 1000;
    const QString dur = QString("%1:%2").arg(secs / 60, 2, 10, QLatin1Char('0'))
                            .arg(secs % 60, 2, 10, QLatin1Char('0'));
    t->rowStatus->setText(QString("%1  %2").arg(dur, (t->speedBytes > 0
                                    ? formatSize(t->speedBytes) + "/s"
                                    : QStringLiteral("传输中"))));
    t->rowStatus->setStyleSheet("background:transparent;color:#58a6ff;font-size:11px;");
    t->rowStop->setEnabled(true);
    t->rowStop->setText("停止");
    if (t->rowWidget && t->rowItem)
        t->rowItem->setSizeHint(t->rowWidget->sizeHint());
}

void RemoteTransferTab::syncTaskRows()
{
    // 移除所有已结束的任务行；行 widget 需要显式删除，QListWidgetItem 不负责
    for (int i = m_tasksList->count() - 1; i >= 0; --i) {
        QListWidgetItem *it = m_tasksList->item(i);
        if (!it)
            continue;
        TransferTask *t = nullptr;
        for (TransferTask *c : m_tasks) {
            if (c->rowItem == it) {
                t = c;
                break;
            }
        }
        if (t && t->finished) {
            QWidget *w = m_tasksList->itemWidget(it);
            m_tasksList->removeItemWidget(it);
            delete it;
            delete w;
            t->rowItem = nullptr;
            t->rowWidget = nullptr;
            t->rowLabel = nullptr;
            t->rowStatus = nullptr;
            t->rowStop = nullptr;
        }
    }
    updateStopBtn();
}

void RemoteTransferTab::appendText(const QString &text)
{
    if (!text.isEmpty()) {
        m_output->moveCursor(QTextCursor::End);
        m_output->insertPlainText(text);
        m_output->moveCursor(QTextCursor::End);
    }
}

void RemoteTransferTab::loadRecords()
{
    m_sessions = RemoteRecords::load();
}

void RemoteTransferTab::refreshRecordList()
{
    m_recordList->clear();
    for (const auto &r : m_sessions)
        m_recordList->addItem(QString("%1@%2:%3").arg(r.user, r.host).arg(r.port));
}

void RemoteTransferTab::saveRecord()
{
    const QString host = m_hostEdit->text().trimmed();
    const QString user = m_userEdit->text().trimmed();
    if (host.isEmpty() || user.isEmpty())
        return;
    const int port = m_portBox->value();
    const QString pass = m_passEdit->text();

    SshConnectionRecord nr;
    nr.host = host; nr.user = user; nr.port = port; nr.pass = pass; nr.keyFile = m_keyFile;

    QList<SshConnectionRecord> rest;
    for (const SshConnectionRecord &r : m_sessions)
        if (!(r.host == host && r.port == port))
            rest.append(r);
    m_sessions.clear();
    m_sessions.append(nr);
    m_sessions.append(rest);

    RemoteRecords::save(m_sessions);
    refreshRecordList();
}

void RemoteTransferTab::onRecordSelected()
{
    const int row = m_recordList->currentRow();
    if (row < 0 || row >= m_sessions.size())
        return;
    const SshConnectionRecord &r = m_sessions.at(row);
    m_hostEdit->setText(r.host);
    m_userEdit->setText(r.user);
    m_portBox->setValue(r.port);
    m_passEdit->setText(r.pass);
}

void RemoteTransferTab::onRecordDoubleClicked()
{
    onRecordSelected();
    connectRemote();
}

void RemoteTransferTab::removeCurrentRecord()
{
    const int row = m_recordList->currentRow();
    if (row < 0 || row >= m_sessions.size())
        return;
    m_sessions.removeAt(row);

    RemoteRecords::save(m_sessions);
    refreshRecordList();
}

QString RemoteTransferTab::remoteAbsPath(const QString &name) const
{
    const QString base = m_remotePath->text().trimmed();
    return base + (base.endsWith('/') ? "" : "/") + name;
}

void RemoteTransferTab::stopTransfer()
{
    stopAllTasks();
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_controlStopRequested = true;
        m_process->kill();
        appendText("⏹ 已停止所有传输任务与浏览命令。\n");
    } else {
        appendText("⏹ 已停止所有传输任务。\n");
    }
    updateStopBtn();
}

bool RemoteTransferTab::busyGuard()
{
    if (m_process && m_process->state() != QProcess::NotRunning) {
        if (m_busyHint.isEmpty())
            appendText("当前有任务在运行，请等待完成或点击「停止」。\n");
        else
            appendText(QString("当前有任务在运行：%1。请等待完成，或点击「停止」中断。\n")
                           .arg(m_busyHint));
        return true;
    }
    return false;
}

void RemoteTransferTab::updateStopBtn()
{
    const bool hasControl = m_process && m_process->state() != QProcess::NotRunning;
    const bool hasTasks = hasRunningTasks();
    if (m_stopBtn) {
        m_stopBtn->setEnabled(hasControl || hasTasks);
        if (hasControl && hasTasks)
            m_stopBtn->setToolTip("停止全部（传输任务 + 浏览命令）");
        else if (hasControl)
            m_stopBtn->setToolTip("停止当前浏览/远程命令");
        else if (hasTasks)
            m_stopBtn->setToolTip("停止全部传输任务");
        else
            m_stopBtn->setToolTip("当前没有正在运行的任务");
    }
    if (m_stopAllTasksBtn)
        m_stopAllTasksBtn->setEnabled(hasTasks);
    if (m_tasksCountLabel) {
        int running = 0;
        for (const TransferTask *t : m_tasks)
            if (!t->finished)
                ++running;
        m_tasksCountLabel->setText(QString("%1/%2").arg(running).arg(kMaxConcurrentTasks));
    }
}

void RemoteTransferTab::startProgress()
{
    m_opElapsed.start();
    m_staleHintShown = false;
    m_lastCpuTotal = -1;
    m_zeroCpuSecs = 0;
    if (m_progressTimer)
        m_progressTimer->start();
}

void RemoteTransferTab::onProgressTick()
{
    // 任务通道：速率统计 + 挂起看门狗（CPU 与 IO 都静止才累计，容错合法慢传输）
    for (TransferTask *t : m_tasks) {
        if (t->finished || !t->proc || t->proc->state() == QProcess::NotRunning)
            continue;
#ifdef Q_OS_WIN
        qint64 cpu = 0;
        qint64 r = 0, w = 0;
        const bool hasCpu = winProcessCpuMs(t->proc->processId(), &cpu);
        const bool hasIo = winProcessIoBytes(t->proc->processId(), &r, &w);
        qint64 sumIo = hasIo ? (r + w) : -1;
        if (hasCpu) {
            const qint64 deltaIo = (t->lastIoBytes >= 0 && sumIo >= 0)
                    ? (sumIo - t->lastIoBytes) : 0;
            t->speedBytes = deltaIo;
            if (t->lastCpuTotal >= 0 && t->lastCpuTotal == cpu && deltaIo == 0) {
                if (++t->idleSecs >= kTaskWatchdogIdleSecs) {
                    appendText(QString("⛔ [看门狗] %1 已连续 %2 秒无任何传输活动，判定连接挂起，自动终止。\n")
                                   .arg(t->label).arg(kTaskWatchdogIdleSecs));
                    stopTask(t);
                }
            } else {
                t->idleSecs = 0;
            }
            t->lastCpuTotal = cpu;
        }
        if (hasIo)
            t->lastIoBytes = sumIo;
#endif
        updateTaskRow(t);
    }

    // 控制通道：目录浏览 / 远程命令
    if (!m_process || m_process->state() == QProcess::NotRunning) {
        if (!hasRunningTasks() && m_progressTimer)
            m_progressTimer->stop();
        return;
    }
    const qint64 secs = m_opElapsed.elapsed() / 1000;
    const QString dur = QString("%1:%2")
                            .arg(secs / 60, 2, 10, QLatin1Char('0'))
                            .arg(secs % 60, 2, 10, QLatin1Char('0'));
    m_statusBar->setText(QString("⏳ %1（已运行 %2）")
                             .arg(m_busyHint.isEmpty() ? QStringLiteral("任务进行中") : m_busyHint,
                                  dur));
    // 静默超过 30 秒且从未提示过，提醒用户任务仍在运行而非卡死
    if (!m_staleHintShown && secs > 30) {
        m_staleHintShown = true;
        appendText(QString("（任务运行已 %1，%2 仍无新增输出，可能正在静默传输大目录；"
                           "若长时间无进展可点击「停止」。）\n")
                       .arg(dur, m_busyHint.isEmpty() ? QStringLiteral("该任务") : m_busyHint));
    }

#ifdef Q_OS_WIN
    // 控制命令死锁判定：仅当 CPU 完全静止且满阈值才终止，避免误杀传输
    {
        qint64 total = 0;
        if (winProcessCpuMs(m_process->processId(), &total)) {
            if (m_lastCpuTotal >= 0) {
                if (m_lastCpuTotal == total) {
                    if (++m_zeroCpuSecs >= kControlWatchdogIdleSecs) {
                        appendText(QString("⛔ [看门狗] %1 已连续 %2 秒无任何 CPU 活动，判定连接挂起，自动终止。"
                                           "请重试；若频繁出现，请检查服务器磁盘、SFTP 子系统和网络。\n")
                                       .arg(m_busyHint.isEmpty() ? QStringLiteral("控制命令") : m_busyHint)
                                       .arg(kControlWatchdogIdleSecs));
                        m_controlStopRequested = true;
                        m_process->kill();
                        m_lastCpuTotal = -1;
                        m_zeroCpuSecs = 0;
                    }
                } else {
                    m_zeroCpuSecs = 0;
                }
            }
            m_lastCpuTotal = total;
        }
    }
#endif
    updateStopBtn();
}

void RemoteTransferTab::runRemoteCmd(const QStringList &args, const QString &desc)
{
    if (busyGuard())
        return;
    if (!checkNonInteractiveAuth())
        return;
    const QString user = m_userEdit->text().trimmed();
    const QString host = m_hostEdit->text().trimmed();
    m_pendingDesc = desc;
    m_buffer.clear();
    m_busyHint = desc;
    updateStopBtn();

    QStringList sshArgs = baseSshArgs(user, host, m_portBox->value(),
                                      m_passEdit->text(), m_keyFile);
    sshArgs << args;

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    m_askpassFile = SshClient::applyPasswordEnv(sshClient(), env, m_passEdit->text());
    m_process->setProcessEnvironment(env);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    appendText(QString("%1 ...\n").arg(desc));
    m_process->start(sshClient().sshExe, sshArgs);
    startProgress();
}

void RemoteTransferTab::onRemoteContextMenu(const QPoint &pos)
{
    QTreeWidgetItem *item = m_remoteView->itemAt(pos);
    QMenu menu(this);

    QAction *actDownload = nullptr;
    QAction *actRename = nullptr;
    QAction *actDelete = nullptr;

    if (item) {
        actDownload = menu.addAction("下载到本地");
        menu.addSeparator();
        actRename = menu.addAction("重命名");
        actDelete = menu.addAction("删除");
        menu.addSeparator();
    }

    QAction *actNewFolder = menu.addAction("新建文件夹");
    QAction *actRefresh = menu.addAction("刷新");

    QAction *chosen = menu.exec(m_remoteView->viewport()->mapToGlobal(pos));
    if (!chosen) return;

    if (chosen == actDownload) {
        downloadSelected();
    } else if (chosen == actRename) {
        renameRemoteItem();
    } else if (chosen == actDelete) {
        deleteRemoteItem();
    } else if (chosen == actNewFolder) {
        newRemoteFolder();
    } else if (chosen == actRefresh) {
        refreshRemote();
    }
}

void RemoteTransferTab::onLocalContextMenu(const QPoint &pos)
{
    QModelIndex idx = m_localView->indexAt(pos);
    QMenu menu(this);

    QAction *actUpload = nullptr;
    if (idx.isValid()) {
        actUpload = menu.addAction("上传到远程");
        menu.addSeparator();
    }
    QAction *actRefresh = menu.addAction("刷新");

    QAction *chosen = menu.exec(m_localView->viewport()->mapToGlobal(pos));
    if (!chosen) return;

    if (chosen == actUpload) {
        uploadSelected();
    } else if (chosen == actRefresh) {
        m_localJumpBtn->click();
    }
}

void RemoteTransferTab::newRemoteFolder()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, "新建文件夹",
        "文件夹名称:", QLineEdit::Normal, "new_folder", &ok);
    if (!ok || name.trimmed().isEmpty()) return;

    const QString abs = remoteAbsPath(name.trimmed());
    runRemoteCmd({"mkdir", "-p", abs}, QString("新建文件夹 %1").arg(name));
    m_op = Op::MkdirCmd;
}

void RemoteTransferTab::deleteRemoteItem()
{
    QTreeWidgetItem *item = m_remoteView->currentItem();
    if (!item) return;
    const QString name = item->text(0);
    const bool isDir = (item->text(1) == "目录");

    auto ret = QMessageBox::question(this, "确认删除",
        QString("确定删除 %1 '%2' 吗？").arg(isDir ? "文件夹" : "文件", name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret != QMessageBox::Yes) return;

    const QString abs = remoteAbsPath(name);
    runRemoteCmd(isDir ? QStringList() << "rm" << "-rf" << abs
                       : QStringList() << "rm" << "-f" << abs,
                 QString("删除 %1").arg(name));
    m_op = Op::RmCmd;
}

void RemoteTransferTab::renameRemoteItem()
{
    QTreeWidgetItem *item = m_remoteView->currentItem();
    if (!item) return;
    const QString oldName = item->text(0);

    bool ok = false;
    const QString newName = QInputDialog::getText(this, "重命名",
        "新名称:", QLineEdit::Normal, oldName, &ok);
    if (!ok || newName.trimmed().isEmpty() || newName == oldName) return;

    const QString oldAbs = remoteAbsPath(oldName);
    const QString newAbs = remoteAbsPath(newName.trimmed());
    runRemoteCmd({"mv", oldAbs, newAbs},
                 QString("重命名 %1 → %2").arg(oldName, newName));
    m_op = Op::MvCmd;
}

void RemoteTransferTab::onRemoteSelectionChanged()
{
    if (!m_remoteView || !m_statusBar || !m_remotePath) return;
    QTreeWidgetItem *item = m_remoteView->currentItem();
    if (!item) {
        m_statusBar->setText(QString("远程目录: %1").arg(m_remotePath->text()));
        return;
    }
    const QString name = item->text(0);
    const QString type = item->text(1);
    const QString size = item->text(2);
    m_statusBar->setText(QString("选中: %1  [%2]  %3  %4")
        .arg(name, type, size, remoteAbsPath(name)));
}