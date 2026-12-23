#include "filesearchtab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QHeaderView>
#include <QFileDialog>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QApplication>
#include <QFileInfo>
#include <QDir>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QTextStream>
#include <QDesktopServices>
#include <QUrl>

namespace {
QString fmtSize(qint64 b)
{
    if (b < 1024) return QString::number(b) + " B";
    if (b < 1024 * 1024) return QString::number(b / 1024.0, 'f', 1) + " KB";
    if (b < 1024 * 1024 * 1024) return QString::number(b / 1048576.0, 'f', 1) + " MB";
    return QString::number(b / 1073741824.0, 'f', 2) + " GB";
}

constexpr int kTextScanLimit = 5 * 1024 * 1024; // 内容搜索时单文件读取上限 5MB
} // namespace

FileSearchTab::FileSearchTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(8);

    // 第一行：根目录
    auto *bar1 = new QHBoxLayout;
    bar1->addWidget(new QLabel(QStringLiteral("目录:")));
    m_path = new QLineEdit;
    m_path->setText(QDir::homePath());
    bar1->addWidget(m_path, 1);
    auto *browseB = new QPushButton(QStringLiteral("浏览…"));
    bar1->addWidget(browseB);
    root->addLayout(bar1);

    // 第二行：文件名 + 扩展名 + 是否按内容
    auto *bar2 = new QHBoxLayout;
    bar2->addWidget(new QLabel(QStringLiteral("文件名:")));
    m_name = new QLineEdit;
    m_name->setPlaceholderText(QStringLiteral("名称关键词（留空则全部）"));
    bar2->addWidget(m_name, 3);
    bar2->addWidget(new QLabel(QStringLiteral("扩展名:")));
    m_ext = new QComboBox;
    m_ext->setEditable(true);
    m_ext->setCurrentText(QStringLiteral("*"));
    m_ext->addItem(QStringLiteral("*"));
    m_ext->addItems({QStringLiteral("txt"), QStringLiteral("cpp"), QStringLiteral("h"),
                     QStringLiteral("c"), QStringLiteral("py"), QStringLiteral("md"),
                     QStringLiteral("json"), QStringLiteral("xml"), QStringLiteral("html"),
                     QStringLiteral("jpg"), QStringLiteral("png")});
    bar2->addWidget(m_ext, 1);
    auto *goB = new QPushButton(QStringLiteral("搜索"));
    bar2->addWidget(goB);

    // 第三行：内容关键词 + 选项
    auto *bar3 = new QHBoxLayout;
    m_contentMatch = new QCheckBox(QStringLiteral("内容搜索:"));
    m_content = new QLineEdit;
    m_content->setPlaceholderText(QStringLiteral("文件内容关键字（可留空）"));
    bar3->addWidget(m_contentMatch);
    bar3->addWidget(m_content, 3);
    m_nameMatch = new QCheckBox(QStringLiteral("忽略大小写"));
    m_nameMatch->setChecked(true);
    bar3->addWidget(m_nameMatch);
    root->addLayout(bar2);
    root->addLayout(bar3);

    // 表格
    m_result = new QTableWidget;
    m_result->setColumnCount(4);
    m_result->setHorizontalHeaderLabels({QStringLiteral("文件名"),
                                         QStringLiteral("大小"),
                                         QStringLiteral("修改时间"),
                                         QStringLiteral("完整路径")});
    m_result->horizontalHeader()->setStretchLastSection(true);
    m_result->verticalHeader()->setVisible(false);
    m_result->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_result->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_result->setAlternatingRowColors(true);
    root->addWidget(m_result, 1);

    m_status = new QLabel;
    root->addWidget(m_status);

    connect(goB, &QPushButton::clicked, this, &FileSearchTab::search);
    connect(m_name, &QLineEdit::returnPressed, this, &FileSearchTab::search);
    connect(browseB, &QPushButton::clicked, this, &FileSearchTab::browse);
    connect(m_result, &QTableWidget::cellDoubleClicked,
            this, &FileSearchTab::openSelected);
}

void FileSearchTab::browse()
{
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("选择目录"),
                                                          m_path->text());
    if (!dir.isEmpty())
        m_path->setText(dir);
}

void FileSearchTab::search()
{
    const QString root = m_path->text().trimmed();
    if (root.isEmpty() || !QDir(root).exists()) {
        m_status->setText(QStringLiteral("目录不存在"));
        return;
    }
    const QString nameKw = m_name->text().trimmed();
    const QString contentKw = m_contentMatch->isChecked() ? m_content->text() : QString();
    const bool caseSensitive = !m_nameMatch->isChecked();
    QString ext = m_ext->currentText().trimmed();
    if (ext == QStringLiteral("*")) ext.clear();
    else if (!ext.startsWith(QLatin1Char('.'))) ext.prepend(QLatin1Char('.'));

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QElapsedTimer timer;
    timer.start();

    m_result->setRowCount(0);
    int count = 0;

    QDirIterator it(root, QDir::Files,
                    caseSensitive ? QDirIterator::NoIteratorFlags
                                  : QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QString full = it.filePath();
        if (full.contains(QStringLiteral("/.")) || full.contains(QStringLiteral("\\.")))
            continue; // 跳过隐藏目录
        if (!ext.isEmpty() && !full.endsWith(ext, caseSensitive ? Qt::CaseSensitive
                                                                : Qt::CaseInsensitive))
            continue;
        const QString base = it.fileInfo().fileName();
        if (!nameKw.isEmpty() && !base.contains(nameKw, caseSensitive ? Qt::CaseSensitive
                                                                      : Qt::CaseInsensitive))
            continue;

        // 内容匹配
        if (!contentKw.isEmpty()) {
            const qint64 size = it.fileInfo().size();
            if (size <= 0 || size > kTextScanLimit)
                continue;
            QFile f(full);
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
                continue;
            QByteArray data = f.readAll();
            f.close();
            if (!data.contains(contentKw.toUtf8())) {
                // 尝试按本地编码匹配
                if (!QString::fromLocal8Bit(data).contains(contentKw))
                    continue;
            }
        }

        const int row = m_result->rowCount();
        m_result->insertRow(row);
        m_result->setItem(row, 0, new QTableWidgetItem(base));
        m_result->setItem(row, 1, new QTableWidgetItem(fmtSize(it.fileInfo().size())));
        m_result->setItem(row, 2, new QTableWidgetItem(
            it.fileInfo().lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"))));
        m_result->setItem(row, 3, new QTableWidgetItem(full));
        ++count;
    }

    QApplication::restoreOverrideCursor();
    m_status->setText(QStringLiteral("扫描完成，共 %1 个结果，耗时 %2 ms")
                          .arg(count).arg(timer.elapsed()));
}

void FileSearchTab::openSelected()
{
    const int row = m_result->currentRow();
    if (row < 0)
        return;
    QTableWidgetItem *it = m_result->item(row, 3);
    if (it)
        QDesktopServices::openUrl(QUrl::fromLocalFile(it->text()));
}