#include "remotectrltab.h"
#include "platform/pty.h"
#include "common/ansiparser.h"
#include "common/sshclient.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QByteArray>
#include <QSettings>
#include <QSplitter>
#include <QFont>
#include <QFontMetrics>
#include <QSizePolicy>
#include <QMenu>
#include <QProcess>
#include <QScrollBar>
#include <QKeyEvent>
#include <QTimer>
#include <QEvent>
#include <QFile>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QSizePolicy>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>

static QColor ansiColor(quint8 idx)
{
    static const QRgb palette[16] = {
        0x000000, 0xcc0000, 0x00cc00, 0xcccc00,
        0x0000cc, 0xcc00cc, 0x00cccc, 0xc0c0c0,
        0x555555, 0xff5555, 0x55ff55, 0xffff55,
        0x5555ff, 0xff55ff, 0x55ffff, 0xffffff,
    };
    return QColor::fromRgb(palette[idx & 0x0F]);
}

TermScreen::TermScreen(QWidget *parent)
    : QWidget(parent)
{
    m_font = QFont("Consolas", 14);
    setFont(m_font);
    setFocusPolicy(Qt::StrongFocus);
    setAutoFillBackground(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMinimumSize(200, 100);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, Qt::black);
    pal.setColor(QPalette::Text, QColor(0xe6, 0xed, 0xf3));
    setPalette(pal);

    m_flushTimer = new QTimer(this);
    m_flushTimer->setSingleShot(true);
    m_flushTimer->setInterval(16);
    connect(m_flushTimer, &QTimer::timeout, this, [this]() {
        m_flushPending = false;
        update();
    });
}

void TermScreen::setTermFont(const QFont &font)
{
    m_font = font;
    setFont(font);
    updateGeometry();
    update();
}

void TermScreen::scheduleFlush()
{
    if (m_flushPending) return;
    m_flushPending = true;
    m_flushTimer->start();
}

int TermScreen::charWidth() const
{
    QFontMetrics fm(m_font);
    return qMax(1, fm.horizontalAdvance('M'));
}

int TermScreen::lineHeight() const
{
    QFontMetrics fm(m_font);
    return qMax(1, fm.lineSpacing());
}

void TermScreen::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), Qt::black);

    if (!m_parser) return;

    const int cols = m_parser->cols();
    const int rows = m_parser->rows();
    if (cols <= 0 || rows <= 0) return;

    const int charW = charWidth();
    const int lineH = lineHeight();

    painter.setFont(m_font);

    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < cols; ++x) {
            auto cell = m_parser->cell(y, x);
            if (cell.ch == 0) continue;

            const int px = x * charW;
            const int py = y * lineH;

            if (cell.bg != 0) {
                painter.fillRect(px, py, charW, lineH, ansiColor(cell.bg));
            }

            // 选中高亮
            if (m_selecting) {
                QPoint a = m_selStart, b = m_selEnd;
                if (a.y() > b.y() || (a.y() == b.y() && a.x() > b.x())) {
                    std::swap(a, b);
                }
                bool inSel = false;
                if (y > a.y() && y < b.y()) inSel = true;
                else if (y == a.y() && y == b.y()) inSel = (x >= a.x() && x <= b.x());
                else if (y == a.y()) inSel = (x >= a.x());
                else if (y == b.y()) inSel = (x <= b.x());
                if (inSel) {
                    painter.fillRect(px, py, charW, lineH, QColor(0x3a, 0x6e, 0xa5));
                }
            }

            if (cell.ch != ' ') {
                QColor fg = (cell.fg == 0 || cell.fg == 7)
                    ? QColor(0xe6, 0xed, 0xf3)
                    : ansiColor(cell.fg);
                painter.setPen(fg);
                painter.drawText(px, py, charW, lineH,
                                 Qt::AlignLeft | Qt::AlignVCenter,
                                 QString(QChar(cell.ch)));
            }
        }
    }

    const int cx = m_parser->cursorX();
    const int cy = m_parser->cursorY();
    if (cx >= 0 && cx < cols && cy >= 0 && cy < rows) {
        const int px = cx * charW;
        const int py = cy * lineH;
        painter.fillRect(px, py, charW, lineH, QColor(0xe6, 0xed, 0xf3));
        auto cell = m_parser->cell(cy, cx);
        if (cell.ch != ' ' && cell.ch != 0) {
            painter.setPen(Qt::black);
            painter.drawText(px, py, charW, lineH,
                             Qt::AlignLeft | Qt::AlignVCenter,
                             QString(QChar(cell.ch)));
        }
    }
}

void TermScreen::focusInEvent(QFocusEvent *e)
{
    QWidget::focusInEvent(e);
    update();
}

bool TermScreen::focusNextPrevChild(bool next)
{
    // 阻止 Qt 把 Tab/Shift+Tab 当作焦点切换键，让它们透传到 keyPressEvent
    // 这样远端 shell 的 readline 才能收到 Tab 触发补全
    Q_UNUSED(next);
    return false;
}

void TermScreen::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    recalcGeometry();
}

void TermScreen::recalcGeometry()
{
    if (!m_parser) return;
    const int newCols = qMax(10, width() / charWidth());
    const int newRows = qMax(5, height() / lineHeight());
    if (newCols == m_cols && newRows == m_rows) return;
    m_cols = newCols;
    m_rows = newRows;
    m_parser->setSize(m_cols, m_rows);
    if (m_pty && m_pty->isRunning())
        m_pty->resize(m_cols, m_rows);
    scheduleFlush();
    emit geometryChanged(m_cols, m_rows);
}

void TermScreen::wheelEvent(QWheelEvent *e)
{
    e->accept();
}

QPoint TermScreen::cellAt(const QPoint &pos) const
{
    const int charW = charWidth();
    const int lineH = lineHeight();
    int x = pos.x() / charW;
    int y = pos.y() / lineH;
    x = qBound(0, x, m_cols - 1);
    y = qBound(0, y, m_rows - 1);
    return QPoint(x, y);
}

QString TermScreen::selectedText() const
{
    if (!m_selecting || !m_parser) return QString();
    QPoint a = m_selStart, b = m_selEnd;
    if (a.y() > b.y() || (a.y() == b.y() && a.x() > b.x())) {
        std::swap(a, b);
    }
    QString text;
    for (int y = a.y(); y <= b.y(); ++y) {
        int xStart = (y == a.y()) ? a.x() : 0;
        int xEnd   = (y == b.y()) ? b.x() : m_cols - 1;
        for (int x = xStart; x <= xEnd; ++x) {
            auto cell = m_parser->cell(y, x);
            text += QLatin1Char(cell.ch ? cell.ch : ' ');
        }
        if (y < b.y()) text += QLatin1Char('\n');
    }
    return text.trimmed();
}

void TermScreen::clearSelection()
{
    m_selecting = false;
    update();
}

void TermScreen::mousePressEvent(QMouseEvent *e)
{
    setFocus();
    if (e->button() == Qt::LeftButton) {
        m_selecting = true;
        m_selStart = m_selEnd = cellAt(e->pos());
        update();
    } else if (e->button() == Qt::MiddleButton) {
        // 中键粘贴 X11 惯例
        const QString text = QApplication::clipboard()->text(QClipboard::Selection);
        if (!text.isEmpty() && m_pty && m_pty->isRunning())
            m_pty->write(text.toUtf8());
    }
    e->accept();
}

void TermScreen::mouseMoveEvent(QMouseEvent *e)
{
    if (m_selecting && (e->buttons() & Qt::LeftButton)) {
        m_selEnd = cellAt(e->pos());
        update();
    }
    e->accept();
}

void TermScreen::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && m_selecting) {
        m_selEnd = cellAt(e->pos());
        const QString text = selectedText();
        if (!text.isEmpty()) {
            QApplication::clipboard()->setText(text);
            QApplication::clipboard()->setText(text, QClipboard::Selection);
        }
        // 不立即清除选择，让用户看到高亮；下次点击时清
    }
    e->accept();
}

void TermScreen::contextMenuEvent(QContextMenuEvent *e)
{
    QMenu menu(this);
    QAction *copyAct = menu.addAction("复制");
    QAction *pasteAct = menu.addAction("粘贴");
    QAction *selAct = menu.addAction("清除选择");

    copyAct->setEnabled(!selectedText().isEmpty());

    connect(copyAct, &QAction::triggered, this, [this]() {
        const QString text = selectedText();
        if (!text.isEmpty())
            QApplication::clipboard()->setText(text);
    });
    connect(pasteAct, &QAction::triggered, this, [this]() {
        const QString text = QApplication::clipboard()->text();
        if (!text.isEmpty() && m_pty && m_pty->isRunning())
            m_pty->write(text.toUtf8());
    });
    connect(selAct, &QAction::triggered, this, &TermScreen::clearSelection);

    menu.exec(e->globalPos());
    e->accept();
}

void TermScreen::keyPressEvent(QKeyEvent *e)
{
    if (!m_pty || !m_pty->isRunning()) { e->accept(); return; }

    const int key = e->key();
    const bool ctrl  = (e->modifiers() & Qt::ControlModifier) != 0;
    const bool shift = (e->modifiers() & Qt::ShiftModifier) != 0;
    const bool alt   = (e->modifiers() & Qt::AltModifier) != 0;

    // Ctrl+Shift+C/V 走系统剪贴板（备选快捷键）
    if (ctrl && shift && !alt) {
        if (key == Qt::Key_C) {
            const QString text = selectedText();
            if (!text.isEmpty()) {
                QApplication::clipboard()->setText(text);
                clearSelection();
            }
            e->accept();
            return;
        }
        if (key == Qt::Key_V) {
            const QString text = QApplication::clipboard()->text();
            if (!text.isEmpty())
                m_pty->write(text.toUtf8());
            e->accept();
            return;
        }
    }

    // Ctrl+C：智能行为——有选中文本则复制，否则发 SIGINT
    // Ctrl+V：直接粘贴（不发 0x16，符合 Windows 用户肌肉记忆）
    if (ctrl && !alt) {
        if (key == Qt::Key_C) {
            const QString text = selectedText();
            if (!text.isEmpty()) {
                QApplication::clipboard()->setText(text);
                clearSelection();
            } else {
                m_pty->write(QByteArray(1, 0x03));
            }
            e->accept();
            return;
        }
        if (key == Qt::Key_V) {
            const QString text = QApplication::clipboard()->text();
            if (!text.isEmpty())
                m_pty->write(text.toUtf8());
            e->accept();
            return;
        }
    }

    if (ctrl && !alt) {
        char c = 0;
        switch (key) {
        case Qt::Key_A: c = 0x01; break; case Qt::Key_B: c = 0x02; break;
        case Qt::Key_D: c = 0x04; break;
        case Qt::Key_E: c = 0x05; break; case Qt::Key_F: c = 0x06; break;
        case Qt::Key_G: c = 0x07; break; case Qt::Key_H: c = 0x08; break;
        case Qt::Key_I: c = 0x09; break; case Qt::Key_J: c = 0x0a; break;
        case Qt::Key_K: c = 0x0b; break; case Qt::Key_L: c = 0x0c; break;
        case Qt::Key_M: c = 0x0d; break; case Qt::Key_N: c = 0x0e; break;
        case Qt::Key_O: c = 0x0f; break; case Qt::Key_P: c = 0x10; break;
        case Qt::Key_Q: c = 0x11; break; case Qt::Key_R: c = 0x12; break;
        case Qt::Key_S: c = 0x13; break; case Qt::Key_T: c = 0x14; break;
        case Qt::Key_U: c = 0x15; break;
        case Qt::Key_W: c = 0x17; break; case Qt::Key_X: c = 0x18; break;
        case Qt::Key_Y: c = 0x19; break; case Qt::Key_Z: c = 0x1a; break;
        default: break;
        }
        if (c) { m_pty->write(QByteArray(1, c)); e->accept(); return; }
    }

    if (alt) {
        if (key >= Qt::Key_A && key <= Qt::Key_Z) {
            char c = (char)(key - Qt::Key_A + (shift ? 'A' : 'a'));
            QByteArray data;
            data += '\x1b';
            data += c;
            m_pty->write(data);
            e->accept();
            return;
        }
    }

    switch (key) {
    case Qt::Key_Escape:    m_pty->write("\x1b"); e->accept(); return;
    case Qt::Key_Tab:       m_pty->write("\x09"); e->accept(); return;
    case Qt::Key_Return:
    case Qt::Key_Enter:     m_pty->write("\r"); e->accept(); return;
    case Qt::Key_Backspace: m_pty->write("\x08"); e->accept(); return;
    case Qt::Key_Delete:    m_pty->write("\x1b[3~"); e->accept(); return;
    case Qt::Key_Up:        m_pty->write(ctrl ? "\x1b[1;5A" : "\x1b[A"); e->accept(); return;
    case Qt::Key_Down:      m_pty->write(ctrl ? "\x1b[1;5B" : "\x1b[B"); e->accept(); return;
    case Qt::Key_Right:     m_pty->write(ctrl ? "\x1b[1;5C" : "\x1b[C"); e->accept(); return;
    case Qt::Key_Left:      m_pty->write(ctrl ? "\x1b[1;5D" : "\x1b[D"); e->accept(); return;
    case Qt::Key_Home:      m_pty->write("\x1b[H"); e->accept(); return;
    case Qt::Key_End:       m_pty->write("\x1b[F"); e->accept(); return;
    case Qt::Key_PageUp:    m_pty->write("\x1b[5~"); e->accept(); return;
    case Qt::Key_PageDown:  m_pty->write("\x1b[6~"); e->accept(); return;
    default: break;
    }

    const QString text = e->text();
    if (!text.isEmpty()) {
        m_pty->write(text.toUtf8());
        e->accept();
        return;
    }

    e->accept();
}

RemoteCtrlTab::RemoteCtrlTab(QWidget *parent)
    : QWidget(parent)
    , m_pty(createPty(this))
    , m_parser(new ANSIParser(this))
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
    m_recordList->setFixedHeight(320);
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
    m_passEdit->setPlaceholderText("留空=密钥");
    connLayout->addWidget(m_passEdit);

    m_connectBtn = new QPushButton("连接");
    m_disconnectBtn = new QPushButton("断开");
    m_disconnectBtn->setEnabled(false);
    connLayout->addWidget(m_connectBtn);
    connLayout->addWidget(m_disconnectBtn);
    connLayout->addStretch();
    rightLayout->addWidget(connBox);

    m_screen = new TermScreen(this);
    m_screen->setParser(m_parser);
    m_screen->setTermFont(QFont("Consolas", 14));
    m_screen->setFocus();
    connect(m_screen, &TermScreen::geometryChanged, this, [this](int cols, int rows) {
        m_cols = cols;
        m_rows = rows;
    });

    m_renderTimer = new QTimer(this);
    m_renderTimer->setSingleShot(true);
    m_renderTimer->setInterval(16);
    connect(m_renderTimer, &QTimer::timeout, this, [this]() {
        m_renderPending = false;
        m_screen->scheduleFlush();
    });

    rightLayout->addWidget(m_screen, 1);

    auto *statusRow = new QHBoxLayout();
    statusRow->setContentsMargins(0, 4, 0, 0);
    m_statusLabel = new QLabel("未连接 — 点击连接建立 SSH 会话，终端内直接输入命令");
    m_statusLabel->setStyleSheet("color:#8b95a1;font-size:12px;");
    statusRow->addWidget(m_statusLabel, 1);
    rightLayout->addLayout(statusRow);

    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->addWidget(leftPanel);
    splitter->addWidget(rightPanel);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({230, 700});
    mainLayout->addWidget(splitter, 1);

    connect(m_connectBtn, &QPushButton::clicked, this, &RemoteCtrlTab::connectRemote);
    connect(m_disconnectBtn, &QPushButton::clicked, this, &RemoteCtrlTab::disconnectRemote);

    connect(m_pty, &IPty::output, this, &RemoteCtrlTab::onOutput);
    connect(m_pty, &IPty::finished, this, &RemoteCtrlTab::onPtyFinished);
    connect(m_pty, &IPty::error, this, &RemoteCtrlTab::onPtyError);
    connect(m_parser, &ANSIParser::repaint, this, &RemoteCtrlTab::onRepaint);

    connect(m_recordList, &QListWidget::itemClicked,
            this, &RemoteCtrlTab::onRecordSelected);
    connect(m_recordList, &QListWidget::itemDoubleClicked,
            this, &RemoteCtrlTab::onRecordDoubleClicked);
    connect(m_recordList, &QListWidget::customContextMenuRequested, this,
            [this](const QPoint &pos) {
                QMenu menu(this);
                menu.addAction("删除该记录", this, &RemoteCtrlTab::removeCurrentRecord);
                menu.exec(m_recordList->viewport()->mapToGlobal(pos));
            });

    loadRecords();
    refreshRecordList();
    setConnected(false);
}

RemoteCtrlTab::~RemoteCtrlTab()
{
    shutdown();
}

void RemoteCtrlTab::shutdown()
{
    if (m_processStopped) return;
    if (m_pty && m_pty->isRunning())
        m_pty->kill();
    m_processStopped = true;
}

void RemoteCtrlTab::setConnected(bool connected)
{
    m_connectBtn->setEnabled(!connected);
    m_disconnectBtn->setEnabled(connected);
    m_hostEdit->setEnabled(!connected);
    m_userEdit->setEnabled(!connected);
    m_portBox->setEnabled(!connected);
    m_passEdit->setEnabled(!connected);

    if (connected) {
        m_screen->setEnabled(true);
        m_screen->setPty(m_pty);
        m_statusLabel->setText(QString("<span style='color:#16a34a;'>● 已连接</span>  %1@%2  (端口 %3, PTY %4×%5)  终端内直接输入")
                                   .arg(m_userEdit->text().trimmed())
                                   .arg(m_hostEdit->text().trimmed())
                                   .arg(m_portBox->value())
                                   .arg(m_cols).arg(m_rows));
        m_screen->setFocus();
    } else {
        m_screen->setPty(nullptr);
        m_parser->reset();
        m_parser->setSize(m_cols, m_rows);
        m_screen->scheduleFlush();
        m_screen->setEnabled(false);
        m_pendingPassword.clear();
        m_detectBuf.clear();
        m_statusLabel->setText("<span style='color:#8b95a1;'>未连接</span>");
    }
}

void RemoteCtrlTab::connectRemote()
{
    if (m_pty->isRunning()) {
        QMessageBox::information(this, "已有会话", "请先断开当前会话。");
        return;
    }

    const QString host = m_hostEdit->text().trimmed();
    const QString user = m_userEdit->text().trimmed();
    if (host.isEmpty() || user.isEmpty()) {
        QMessageBox::warning(this, "参数缺失", "请填写主机和用户名。");
        return;
    }

    SshClient::Client client = SshClient::detect();
    if (!client.isValid()) {
        QMessageBox::critical(this, "未找到 SSH 客户端", client.error);
        return;
    }

    QStringList args = SshClient::sshArgs(client, user, host, m_portBox->value(),
                                          m_keyFile, /*tty=*/true);
    args = SshClient::appendPlinkPassword(client, args, m_passEdit->text());

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    // 设置 TERM 让远端 readline/termcap 正确工作（Tab 补全、方向键、行编辑）
    env.insert("TERM", "xterm-256color");
    env.insert("LANG", "en_US.UTF-8");
    const QString passFile = SshClient::applyPasswordEnv(client, env, m_passEdit->text());

    m_parser->reset();
    m_screen->scheduleFlush();

    m_pendingPassword.clear();
    m_detectBuf.clear();
    m_sentHostkey = false;
    m_passwordSent = false;

    m_connectBtn->setEnabled(false);
    m_connectBtn->setText("连接中...");

    QTimer::singleShot(200, this, [this, client, args, env, passFile]() {
        m_screen->recalcGeometry();
        m_cols = m_screen->cols();
        m_rows = m_screen->rows();
        m_screen->scheduleFlush();

        if (!m_pty->start(client.sshExe, args, env, m_cols, m_rows)) {
            m_connectBtn->setEnabled(true);
            m_connectBtn->setText("连接");
            if (!passFile.isEmpty()) QFile::remove(passFile);
            return;
        }
        setConnected(true);
        saveRecord();
    });
}

void RemoteCtrlTab::connectTo(const QString &host, const QString &user, int port,
                              const QString &pass, const QString &keyFile)
{
    if (m_pty->isRunning()) {
        m_hostEdit->setText(host);
        m_userEdit->setText(user);
        m_portBox->setValue(port);
        m_passEdit->setText(pass);
        m_keyFile = keyFile;
        setConnected(true);
        m_screen->setFocus();
        return;
    }
    m_hostEdit->setText(host);
    m_userEdit->setText(user);
    m_portBox->setValue(port);
    m_passEdit->setText(pass);
    m_keyFile = keyFile;
    connectRemote();
}

void RemoteCtrlTab::enterEmbeddedMode()
{
    if (m_leftPanel) m_leftPanel->hide();
    if (m_connBox)   m_connBox->hide();
}

void RemoteCtrlTab::disconnectRemote()
{
    if (m_pty->isRunning())
        m_pty->kill();
    setConnected(false);
}

void RemoteCtrlTab::onOutput(const QByteArray &data)
{
    if (data.isEmpty()) return;
    m_parser->feed(data);
    scheduleRender();
    if (m_pty->isRunning() && !m_screen->hasFocus()) {
        m_screen->setFocus();
    }

    const QString text = QString::fromUtf8(data);

    if (!m_sentHostkey) {
        if (text.contains(QStringLiteral("Store key in cache"))
            || text.contains(QStringLiteral("host key is not cached"))) {
            m_pty->write("y\n");
            m_sentHostkey = true;
        }
    }

    if (!m_passwordSent) {
        if (text.contains(QStringLiteral("password:"), Qt::CaseInsensitive)) {
            m_pty->write(m_passEdit->text().toUtf8() + "\n");
            m_passwordSent = true;
        }
    }
}

void RemoteCtrlTab::onRepaint()
{
    scheduleRender();
}

void RemoteCtrlTab::onPtyFinished(int exitCode)
{
    Q_UNUSED(exitCode);
    setConnected(false);
}

void RemoteCtrlTab::onPtyError(const QString &msg)
{
    QMessageBox::warning(this, "PTY 错误", msg);
}

int RemoteCtrlTab::computeCols() const
{
    return m_screen->cols();
}

int RemoteCtrlTab::computeRows() const
{
    return m_screen->rows();
}

void RemoteCtrlTab::scheduleRender()
{
    if (m_renderPending) return;
    m_renderPending = true;
    m_renderTimer->start();
}

void RemoteCtrlTab::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
}

bool RemoteCtrlTab::eventFilter(QObject *obj, QEvent *event)
{
    Q_UNUSED(obj);
    Q_UNUSED(event);
    return QWidget::eventFilter(obj, event);
}

void RemoteCtrlTab::loadRecords()
{
    m_records.clear();
    QSettings s;
    const int n = s.value("remote/ctrl/count", 0).toInt();
    for (int i = 0; i < n; ++i) {
        SshConnectionRecord r;
        r.host = s.value(QString("remote/ctrl/%1/host").arg(i)).toString();
        r.user = s.value(QString("remote/ctrl/%1/user").arg(i)).toString();
        r.port = s.value(QString("remote/ctrl/%1/port").arg(i), 22).toInt();
        r.pass = s.value(QString("remote/ctrl/%1/pass").arg(i)).toString();
        r.keyFile = s.value(QString("remote/ctrl/%1/key").arg(i)).toString();
        if (!r.host.isEmpty())
            m_records.append(r);
    }
}

void RemoteCtrlTab::refreshRecordList()
{
    m_recordList->clear();
    for (const auto &r : m_records)
        m_recordList->addItem(QString("%1@%2:%3").arg(r.user, r.host).arg(r.port));
}

void RemoteCtrlTab::saveRecord()
{
    const QString host = m_hostEdit->text().trimmed();
    const QString user = m_userEdit->text().trimmed();
    if (host.isEmpty() || user.isEmpty()) return;
    const int port = m_portBox->value();
    const QString pass = m_passEdit->text();

    SshConnectionRecord nr;
    nr.host = host; nr.user = user; nr.port = port; nr.pass = pass; nr.keyFile = m_keyFile;

    QList<SshConnectionRecord> rest;
    for (auto &r : m_records)
        if (!(r.host == host && r.port == port))
            rest.append(r);
    m_records.clear();
    m_records.append(nr);
    m_records.append(rest);

    QSettings s;
    s.setValue("remote/ctrl/count", m_records.size());
    for (int i = 0; i < m_records.size(); ++i) {
        const auto &r = m_records.at(i);
        s.setValue(QString("remote/ctrl/%1/host").arg(i), r.host);
        s.setValue(QString("remote/ctrl/%1/user").arg(i), r.user);
        s.setValue(QString("remote/ctrl/%1/port").arg(i), r.port);
        s.setValue(QString("remote/ctrl/%1/pass").arg(i), r.pass);
        s.setValue(QString("remote/ctrl/%1/key").arg(i), r.keyFile);
    }
    s.sync();
    refreshRecordList();
}

void RemoteCtrlTab::onRecordSelected()
{
    const int row = m_recordList->currentRow();
    if (row < 0 || row >= m_records.size()) return;
    const auto &r = m_records.at(row);
    m_hostEdit->setText(r.host);
    m_userEdit->setText(r.user);
    m_portBox->setValue(r.port);
    m_passEdit->setText(r.pass);
    m_keyFile = r.keyFile;
}

void RemoteCtrlTab::onRecordDoubleClicked()
{
    onRecordSelected();
    connectRemote();
}

void RemoteCtrlTab::removeCurrentRecord()
{
    const int row = m_recordList->currentRow();
    if (row < 0 || row >= m_records.size()) return;
    m_records.removeAt(row);

    QSettings s;
    s.setValue("remote/ctrl/count", m_records.size());
    for (int i = 0; i < m_records.size(); ++i) {
        const auto &r = m_records.at(i);
        s.setValue(QString("remote/ctrl/%1/host").arg(i), r.host);
        s.setValue(QString("remote/ctrl/%1/user").arg(i), r.user);
        s.setValue(QString("remote/ctrl/%1/port").arg(i), r.port);
        s.setValue(QString("remote/ctrl/%1/pass").arg(i), r.pass);
        s.setValue(QString("remote/ctrl/%1/key").arg(i), r.keyFile);
    }
    s.sync();
    refreshRecordList();
}