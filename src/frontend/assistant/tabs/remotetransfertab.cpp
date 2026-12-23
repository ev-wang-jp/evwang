#include "remotetransfertab.h"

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

static const char *kHostKey = "ssh-ed25519 255 SHA256:XmoE2qZgzEpyZRZ7k+AwYE9R0yTR2Rb/2yatyVZdpVc";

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

    m_localBreadcrumb = new QLabel();
    m_localBreadcrumb->setTextFormat(Qt::RichText);
    m_localBreadcrumb->setStyleSheet(
        "color:#8b949e;background:#161b22;border:1px solid #30363d;padding:4px 8px;border-radius:4px;font-size:12px;");
    m_localBreadcrumb->setCursor(Qt::PointingHandCursor);
    m_localBreadcrumb->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    localPathRow->addWidget(m_localBreadcrumb, 1);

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
    m_localView->setStyleSheet(
        "QTreeView{color:#cfd6df;background:#1c1f24;border:1px solid #3a4149;}"
        "QTreeView::item{padding:2px 4px;}");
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

    m_remoteBreadcrumb = new QLabel();
    m_remoteBreadcrumb->setTextFormat(Qt::RichText);
    m_remoteBreadcrumb->setStyleSheet(
        "color:#8b949e;background:#161b22;border:1px solid #30363d;padding:4px 8px;border-radius:4px;font-size:12px;");
    m_remoteBreadcrumb->setCursor(Qt::PointingHandCursor);
    m_remoteBreadcrumb->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    remotePathRow->addWidget(m_remoteBreadcrumb, 1);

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

    m_remotePath = new QLineEdit("/");
    m_remotePath->setVisible(false);
    m_remotePath->setPlaceholderText("输入远程完整路径后回车跳转");
    m_remotePath->setStyleSheet("QLineEdit{color:#cfd6df;background:#23272e;"
        "border:1px solid #4a90d9;padding:4px 8px;border-radius:4px;}");
    remoteLayout->addWidget(m_remotePath);

    m_remoteView = new QTreeWidget();
    m_remoteView->setHeaderLabels({"名称", "类型", "大小"});
    m_remoteView->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_remoteView->setRootIsDecorated(true);
    m_remoteView->setIconSize(QSize(16, 16));
    m_remoteView->setStyleSheet(
        "QTreeWidget{color:#cfd6df;background:#1c1f24;border:1px solid #3a4149;}"
        "QTreeWidget::item{padding:2px 4px;}");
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
    connect(m_remoteBreadcrumb, &QLabel::linkActivated, this, [this](const QString &href) {
        m_remotePath->setText(href);
        refreshRemote();
    });
    connect(m_localView, &QTreeView::doubleClicked,
            this, &RemoteTransferTab::onLocalDoubleClicked);
    connect(m_remoteView, &QTreeWidget::itemDoubleClicked,
            this, &RemoteTransferTab::onRemoteDoubleClicked);
    connect(m_uploadBtn, &QPushButton::clicked, this, &RemoteTransferTab::uploadSelected);
    connect(m_downloadBtn, &QPushButton::clicked, this, &RemoteTransferTab::downloadSelected);

    connect(m_localUpBtn, &QPushButton::clicked, this, [this]() {
        QModelIndex idx = m_localView->rootIndex();
        if (idx.parent().isValid()) {
            m_localView->setRootIndex(idx.parent());
            updateLocalBreadcrumb(m_localModel->filePath(idx.parent()));
        }
    });
    connect(m_localBreadcrumb, &QLabel::linkActivated, this, [this](const QString &href) {
        QDir d(href);
        QModelIndex idx = m_localModel->index(d.absolutePath());
        if (idx.isValid()) {
            m_localView->setRootIndex(idx);
            updateLocalBreadcrumb(d.absolutePath());
        }
    });
    connect(m_localJumpBtn, &QPushButton::clicked, this, [this]() {
        QString path = m_localModel->filePath(m_localView->rootIndex());
        m_localModel->setRootPath("");
        m_localModel->setRootPath(path);
        m_localView->setRootIndex(m_localModel->index(path));
        appendText("[刷新] 本地目录已更新\n");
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

    updateLocalBreadcrumb(QDir::homePath());
    updateBreadcrumb("/");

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

static QString plinkExe() { return QCoreApplication::applicationDirPath() + "/plink.exe"; }
static QString pscpExe()  { return QCoreApplication::applicationDirPath() + "/pscp.exe"; }

static QStringList baseSshArgs(const QString &user, const QString &host, int port,
                               const QString &pass, const QString &keyFile)
{
    QStringList args;
    args << "-ssh" << "-P" << QString::number(port)
         << "-no-antispoof"
         << "-hostkey" << kHostKey;
    if (!pass.isEmpty()) {
        args << "-pw" << pass;
    } else if (!keyFile.isEmpty()) {
        args << "-i" << keyFile;
    }
    args << user + "@" + host;
    return args;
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

    QStringList args = baseSshArgs(user, host, m_portBox->value(),
                                   m_passEdit->text(), m_keyFile);
    args << "ls" << "-la" << path;

    m_process->start(plinkExe(), args);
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
        updateLocalBreadcrumb(path);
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

    appendText(QString("上传: %1%2 → %3\n")
                   .arg(localName, isDir ? "/" : "", remoteDir));

    QStringList args;
    args << "-P" << QString::number(m_portBox->value())
         << "-no-antispoof"
         << "-hostkey" << kHostKey;
    if (!m_passEdit->text().isEmpty()) {
        args << "-pw" << m_passEdit->text();
    } else if (!m_keyFile.isEmpty()) {
        args << "-i" << m_keyFile;
    }
    if (isDir) args << "-r";
    args << localPath;
    args << targetSpec() + ":" + remoteDir + "/";

    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_process->start(pscpExe(), args);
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

    appendText(QString("下载: %1%2 → %3\n")
                   .arg(remoteName, isDir ? "/" : "", localDir));

    const QString remoteAbs = m_remotePath->text().trimmed()
            + (m_remotePath->text().endsWith('/') ? "" : "/")
            + remoteName;

    QStringList args;
    args << "-P" << QString::number(m_portBox->value())
         << "-no-antispoof"
         << "-hostkey" << kHostKey;
    if (!m_passEdit->text().isEmpty()) {
        args << "-pw" << m_passEdit->text();
    } else if (!m_keyFile.isEmpty()) {
        args << "-i" << m_keyFile;
    }
    if (isDir) args << "-r";
    args << targetSpec() + ":" + remoteAbs;
    args << localDir;

    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_process->start(pscpExe(), args);
}

void RemoteTransferTab::onReadyRead()
{
    m_buffer += m_process->readAll();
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

            auto *item = new QTreeWidgetItem({name, isDir ? "目录" : "文件", size});
            item->setIcon(0, isDir ? dirIcon : fileIcon);
            if (isDir) {
                QFont f = item->font(0);
                f.setBold(true);
                item->setFont(0, f);
            }
            m_remoteView->addTopLevelItem(item);
        }
    }

    updateBreadcrumb(m_pendingRemotePath);
}

void RemoteTransferTab::updateBreadcrumb(const QString &path)
{
    QString p = path;
    if (p.isEmpty()) p = "/";

    QStringList segments;
    if (p == "/") {
        segments << "/";
    } else {
        segments << "/";
        QStringList parts = p.split('/', Qt::SkipEmptyParts);
        for (int i = 0; i < parts.size(); ++i) {
            QString seg = parts[i];
            QString partialPath = "/" + parts.mid(0, i + 1).join("/");
            segments << QString("<a href='%1' style='color:#58a6ff;text-decoration:none;'>%2</a>").arg(partialPath, seg);
        }
    }

    QString html = segments.join(" <span style='color:#484f58;'>›</span> ");
    m_remoteBreadcrumb->setText(html);
}

void RemoteTransferTab::updateLocalBreadcrumb(const QString &path)
{
    QString p = QDir::toNativeSeparators(path);
    if (p.isEmpty()) p = QDir::homePath();

    QStringList segments;
    QDir d(p);
    QString absPath = d.absolutePath();

    QFileInfo fi(absPath);
    QStringList parts;
    if (absPath.length() >= 2 && absPath[1] == ':') {
        QString root = absPath.left(2) + "\\";
        segments << QString("<a href='%1' style='color:#58a6ff;text-decoration:none;'>%1</a>").arg(root);
        QString rel = absPath.mid(2);
        parts = rel.split(QRegularExpression("[\\\\/]"), Qt::SkipEmptyParts);
    } else {
        segments << QString("<a href='/' style='color:#58a6ff;text-decoration:none;'>/</a>");
        parts = absPath.split(QRegularExpression("[\\\\/]"), Qt::SkipEmptyParts);
    }

    QString accumulated = (segments.size() == 1)
        ? QDir::fromNativeSeparators(segments.first().split("href='")[1].split("'")[0])
        : QString();

    for (const QString &seg : parts) {
        if (accumulated.isEmpty()) {
            if (segments.first().contains(':')) {
                accumulated = QDir::fromNativeSeparators(segments.first().split("href='")[1].split("'")[0]) + seg;
            } else {
                accumulated = "/" + seg;
            }
        } else {
            accumulated += "/" + seg;
        }
        segments << QString("<a href='%1' style='color:#58a6ff;text-decoration:none;'>%2</a>").arg(accumulated, seg);
    }

    QString html = segments.join(" <span style='color:#484f58;'>›</span> ");
    m_localBreadcrumb->setText(html);
}

void RemoteTransferTab::onProcessFinished(int code, QProcess::ExitStatus status)
{
    Q_UNUSED(code);
    Q_UNUSED(status);

    if (!m_buffer.isEmpty()) {
        const QString text = QString::fromUtf8(m_buffer);
        if (text.contains("total ") || text.contains("\n-") || text.contains("\nd")) {
            parseRemoteListing(text);
        } else if (text.contains("Permission denied", Qt::CaseInsensitive)) {
            parseRemoteListing("");
            appendText("⛔ 无权限访问 " + m_pendingRemotePath + "\n");
            appendText("  建议: 1) 检查目录权限 2) 用 SSH 终端执行: sudo chmod o+rx " + m_pendingRemotePath + "\n");
        } else if (!text.trimmed().isEmpty()) {
            appendText(text.trimmed() + "\n");
        }
    }

    m_buffer.clear();
    appendText("[完成]\n");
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