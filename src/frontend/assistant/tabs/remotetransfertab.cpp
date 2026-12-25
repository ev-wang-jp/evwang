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
#include <QStyle>
#include <QDebug>
#include <QSettings>
#include <QMenu>
#include <QMessageBox>
#include <QInputDialog>
#include <QDir>
#include <QCoreApplication>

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
    m_localView->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_localView->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_localView->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_localView->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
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
    actionLayout->addWidget(m_uploadBtn);
    actionLayout->addWidget(m_downloadBtn);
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
    m_remoteView->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_remoteView->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_remoteView->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_remoteView->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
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
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError err) {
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
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->kill();
    }
    m_processStopped = true;
}

RemoteTransferTab::~RemoteTransferTab()
{
    if (!m_processStopped && m_process->state() != QProcess::NotRunning) {
        m_process->kill();
    }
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

void RemoteTransferTab::refreshRemote()
{
    const QString host = m_hostEdit->text().trimmed();
    const QString user = m_userEdit->text().trimmed();
    if (host.isEmpty() || user.isEmpty()) {
        appendText("请先填写主机和用户名。\n");
        return;
    }

    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
    }

    const QString path = m_remotePath->text().trimmed();
    m_pendingRemotePath = path;
    m_buffer.clear();
    m_op = Op::ListDir;

    QStringList args = baseSshArgs(user, host, m_portBox->value(),
                                   m_passEdit->text(), m_keyFile);
    args << "ls" << "-la" << path;

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    SshClient::applyPasswordEnv(sshClient(), env, m_passEdit->text());
    m_process->setProcessEnvironment(env);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_process->start(sshClient().sshExe, args);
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
        m_localView->header()->setSectionResizeMode(QHeaderView::Interactive);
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
    if (m_process->state() != QProcess::NotRunning) {
        appendText("当前有任务在运行，请等待完成或停止。\n");
        return;
    }
    const QModelIndex idx = m_localView->currentIndex();
    if (!idx.isValid()) {
        appendText("请在左侧选中一个本地文件或目录后上传。\n");
        return;
    }
    const QString localPath = m_localModel->filePath(idx);
    const QString localName = m_localModel->fileName(idx);
    const bool isDir = m_localModel->isDir(idx);
    const QString remoteDir = m_remotePath->text().trimmed();
    const QString user = m_userEdit->text().trimmed();
    const QString host = m_hostEdit->text().trimmed();

    appendText(QString("上传: %1%2 → %3\n")
                   .arg(localName, isDir ? "/" : "", remoteDir));
    m_op = Op::Upload;
    m_buffer.clear();

    QStringList args = SshClient::scpArgs(
        sshClient(), user, host, m_portBox->value(), m_keyFile,
        localPath, remoteDir + "/", isDir, /*isUpload=*/true);
    args = SshClient::appendPlinkPassword(sshClient(), args, m_passEdit->text());

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    SshClient::applyPasswordEnv(sshClient(), env, m_passEdit->text());
    m_process->setProcessEnvironment(env);

    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_process->start(sshClient().scpExe.isEmpty() ? sshClient().sshExe : sshClient().scpExe, args);
}

void RemoteTransferTab::downloadSelected()
{
    if (m_process->state() != QProcess::NotRunning) {
        appendText("当前有任务在运行，请等待完成或停止。\n");
        return;
    }
    QTreeWidgetItem *item = m_remoteView->currentItem();
    if (!item) {
        appendText("请在右侧选中一个远程文件或目录后下载。\n");
        return;
    }
    const bool isDir = (item->text(1) == "目录");
    const QString remoteName = item->text(0);
    const QString localDir = m_localModel->filePath(m_localView->rootIndex());
    const QString user = m_userEdit->text().trimmed();
    const QString host = m_hostEdit->text().trimmed();

    appendText(QString("下载: %1%2 → %3\n")
                   .arg(remoteName, isDir ? "/" : "", localDir));
    m_op = Op::Download;
    m_buffer.clear();

    const QString remoteAbs = m_remotePath->text().trimmed()
            + (m_remotePath->text().endsWith('/') ? "" : "/")
            + remoteName;

    QStringList args = SshClient::scpArgs(
        sshClient(), user, host, m_portBox->value(), m_keyFile,
        localDir, remoteAbs, isDir, /*isUpload=*/false);
    args = SshClient::appendPlinkPassword(sshClient(), args, m_passEdit->text());

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    SshClient::applyPasswordEnv(sshClient(), env, m_passEdit->text());
    m_process->setProcessEnvironment(env);

    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_process->start(sshClient().scpExe.isEmpty() ? sshClient().sshExe : sshClient().scpExe, args);
}

void RemoteTransferTab::onReadyRead()
{
    QByteArray data = m_process->readAllStandardOutput();
    if (m_op == Op::Upload || m_op == Op::Download) {
        appendText(QString::fromUtf8(data));
    } else {
        m_buffer += data;
    }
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

    m_remotePath->setText(m_pendingRemotePath);
}

void RemoteTransferTab::onProcessFinished(int code, QProcess::ExitStatus status)
{
    const QString text = QString::fromUtf8(m_buffer).trimmed();

    if (m_op == Op::Upload || m_op == Op::Download) {
        if (code == 0) {
            appendText(QString("✓ %1完成\n").arg(m_op == Op::Upload ? "上传" : "下载"));
            QTimer::singleShot(300, this, &RemoteTransferTab::refreshRemote);
        } else {
            appendText(QString("✗ %1失败 (exit=%2)\n").arg(m_op == Op::Upload ? "上传" : "下载").arg(code));
            if (!text.isEmpty())
                appendText("  " + text + "\n");
        }
    } else if (m_op == Op::RmCmd || m_op == Op::MvCmd || m_op == Op::MkdirCmd) {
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

    m_buffer.clear();
    m_op = Op::None;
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
    m_sessions.clear();
    QSettings s;
    const int n = s.value("remote/sftp/count", 0).toInt();
    for (int i = 0; i < n; ++i) {
        SshConnectionRecord r;
        r.host = s.value(QString("remote/sftp/%1/host").arg(i)).toString();
        r.user = s.value(QString("remote/sftp/%1/user").arg(i)).toString();
        r.port = s.value(QString("remote/sftp/%1/port").arg(i), 22).toInt();
        r.pass = s.value(QString("remote/sftp/%1/pass").arg(i)).toString();
        if (!r.host.isEmpty())
            m_sessions.append(r);
    }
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
    nr.host = host; nr.user = user; nr.port = port; nr.pass = pass;

    QList<SshConnectionRecord> rest;
    for (auto &r : m_sessions)
        if (!(r.host == host && r.port == port))
            rest.append(r);
    m_sessions.clear();
    m_sessions.append(nr);
    m_sessions.append(rest);

    QSettings s;
    s.setValue("remote/sftp/count", m_sessions.size());
    for (int i = 0; i < m_sessions.size(); ++i) {
        const SshConnectionRecord &r = m_sessions.at(i);
        s.setValue(QString("remote/sftp/%1/host").arg(i), r.host);
        s.setValue(QString("remote/sftp/%1/user").arg(i), r.user);
        s.setValue(QString("remote/sftp/%1/port").arg(i), r.port);
        s.setValue(QString("remote/sftp/%1/pass").arg(i), r.pass);
    }
    s.sync();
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

    QSettings s;
    s.setValue("remote/sftp/count", m_sessions.size());
    for (int i = 0; i < m_sessions.size(); ++i) {
        const SshConnectionRecord &r = m_sessions.at(i);
        s.setValue(QString("remote/sftp/%1/host").arg(i), r.host);
        s.setValue(QString("remote/sftp/%1/user").arg(i), r.user);
        s.setValue(QString("remote/sftp/%1/port").arg(i), r.port);
        s.setValue(QString("remote/sftp/%1/pass").arg(i), r.pass);
    }
    s.sync();
    refreshRecordList();
}

QString RemoteTransferTab::remoteAbsPath(const QString &name) const
{
    const QString base = m_remotePath->text().trimmed();
    return base + (base.endsWith('/') ? "" : "/") + name;
}

void RemoteTransferTab::runRemoteCmd(const QStringList &args, const QString &desc)
{
    if (m_process->state() != QProcess::NotRunning) {
        appendText("当前有任务在运行，请等待完成。\n");
        return;
    }
    const QString user = m_userEdit->text().trimmed();
    const QString host = m_hostEdit->text().trimmed();
    m_pendingDesc = desc;
    m_buffer.clear();

    QStringList sshArgs = baseSshArgs(user, host, m_portBox->value(),
                                      m_passEdit->text(), m_keyFile);
    sshArgs << args;

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    SshClient::applyPasswordEnv(sshClient(), env, m_passEdit->text());
    m_process->setProcessEnvironment(env);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    appendText(QString("%1 ...\n").arg(desc));
    m_process->start(sshClient().sshExe, sshArgs);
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