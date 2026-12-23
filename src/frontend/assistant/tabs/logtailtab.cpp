#include "logtailtab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QCheckBox>
#include <QPlainTextEdit>
#include <QTextCharFormat>
#include <QFileDialog>
#include <QTimer>
#include <QFileInfo>
#include <QScrollBar>
#include <QRegularExpression>

LogTailTab::LogTailTab(QWidget *parent)
    : QWidget(parent)
    , m_watching(false)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    auto *bar = new QHBoxLayout();
    bar->addWidget(new QLabel("日志文件:"));
    m_path = new QLineEdit();
    m_path->setPlaceholderText("选择超大日志文件（按块读取，不卡界面）");
    bar->addWidget(m_path, 1);
    m_browseBtn = new QPushButton("浏览…");
    bar->addWidget(m_browseBtn);
    root->addLayout(bar);

    auto *bar2 = new QHBoxLayout();
    bar2->addWidget(new QLabel("过滤:"));
    m_filter = new QLineEdit();
    m_filter->setPlaceholderText("关键字或正则，留空显示全部");
    bar2->addWidget(m_filter, 1);
    m_highlight = new QCheckBox("高亮匹配行");
    bar2->addWidget(m_highlight);
    m_reloadBtn = new QPushButton("全部重载");
    bar2->addWidget(m_reloadBtn);
    m_tailBtn = new QPushButton("跟随 (tail -f)");
    m_tailBtn->setCheckable(true);
    bar2->addWidget(m_tailBtn);
    root->addLayout(bar2);

    m_out = new QPlainTextEdit();
    m_out->setReadOnly(true);
    m_out->setMaximumBlockCount(20000);
    m_out->setStyleSheet("font-family:Consolas,monospace;font-size:12px;");
    root->addWidget(m_out, 1);

    m_status = new QLabel("就绪");
    root->addWidget(m_status);

    m_timer = new QTimer(this);
    m_timer->setInterval(1000);

    connect(m_browseBtn, &QPushButton::clicked, this, &LogTailTab::browse);
    connect(m_reloadBtn, &QPushButton::clicked, this, &LogTailTab::reload);
    connect(m_path, &QLineEdit::returnPressed, this, &LogTailTab::reload);
    connect(m_tailBtn, &QPushButton::toggled, this, &LogTailTab::switchWatch);
    connect(m_filter, &QLineEdit::textChanged, this, &LogTailTab::reload);
    connect(m_timer, &QTimer::timeout, this, &LogTailTab::tick);
}

LogTailTab::~LogTailTab()
{
    m_file.close();
}

void LogTailTab::browse()
{
    QString f = QFileDialog::getOpenFileName(this, "打开日志文件");
    if (f.isEmpty()) return;
    m_path->setText(f);
    reload();
}

void LogTailTab::reload()
{
    switchWatch(false);
    m_out->clear();
    m_chunk.clear();
    m_pos = 0;
    if (m_file.isOpen()) m_file.close();
    m_file.setFileName(m_path->text().trimmed());
    if (!m_file.open(QIODevice::ReadOnly)) {
        m_status->setText("无法打开文件（可能不存在或无权限）");
        return;
    }
    m_status->setText(QString("已打开 %1  (%2)")
        .arg(QFileInfo(m_file).fileName())
        .arg(QString::number(m_file.size() / 1024.0 / 1024.0, 'f', 1) + " MB"));
    // 全部重读
    m_pos = 0;
    m_out->setUpdatesEnabled(false);
    while (m_pos < m_file.size())
        readChunk();
    m_out->setUpdatesEnabled(true);
    m_status->setText(QString("%1  共读取 %2 行").arg(m_status->text()).arg(m_out->blockCount()));
}

void LogTailTab::tick()
{
    if (!m_file.isOpen()) return;
    qint64 sz = m_file.size();
    if (sz > m_pos) readChunk();
}

void LogTailTab::switchWatch(bool on)
{
    if (on) {
        if (!m_file.isOpen() && !m_path->text().trimmed().isEmpty()) {
            m_file.setFileName(m_path->text().trimmed());
            m_file.open(QIODevice::ReadOnly);
            if (m_file.isOpen()) m_pos = m_file.size(); // tail 从尾部开始
        }
        m_timer->start();
        m_status->setText("跟随中…");
    } else {
        m_timer->stop();
    }
}

void LogTailTab::readChunk()
{
    const int CHUNK = 1 << 20; // 1MB
    if (m_file.atEnd()) {
        m_pos = m_file.size();
        return;
    }
    QByteArray data = m_file.read(CHUNK);
    m_pos += data.size();
    m_chunk += data;
    int nl = m_chunk.lastIndexOf('\n');
    if (nl < 0) return; // 行未完整，攒着
    QByteArray complete = m_chunk.left(nl + 1);
    m_chunk = m_chunk.mid(nl + 1);
    auto lines = complete.split('\n');
    for (auto &l : lines) {
        if (l.isEmpty()) continue;
        appendLine(QString::fromUtf8(l));
    }
}

void LogTailTab::appendLine(const QString &line)
{
    QString filter = m_filter->text().trimmed();
    if (!filter.isEmpty()) {
        QRegularExpression re(filter);
        if (re.isValid() && !line.contains(re)) return;
        if (!re.isValid() && !line.contains(filter)) return;
    }
    QTextCursor c(m_out->document());
    c.movePosition(QTextCursor::End);
    c.insertText(line + "\n");
    // 跟随模式自动滚到底部
    m_out->verticalScrollBar()->setValue(m_out->verticalScrollBar()->maximum());
}