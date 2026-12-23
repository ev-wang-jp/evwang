#include "filetoolstab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QComboBox>
#include <QTableWidget>
#include <QHeaderView>
#include <QLabel>
#include <QStackedWidget>
#include <QPlainTextEdit>
#include <QFileDialog>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QCryptographicHash>
#include <QMessageBox>

FileToolsTab::FileToolsTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    // 目录行
    auto *bar = new QHBoxLayout();
    bar->addWidget(new QLabel("目录:"));
    m_dir = new QLineEdit();
    bar->addWidget(m_dir, 1);
    m_browse = new QPushButton("浏览…");
    bar->addWidget(m_browse);
    bar->addWidget(new QLabel("功能:"));
    m_mode = new QComboBox();
    m_mode->addItems({"批量 MD5 校验", "批量重命名", "大文件扫描"});
    bar->addWidget(m_mode);
    auto *go = new QPushButton("执行");
    bar->addWidget(go);
    root->addLayout(bar);

    // 参数行
    m_stack = new QStackedWidget();
    // MD5 页
    m_md5page = new QWidget();
    auto *md5l = new QHBoxLayout(m_md5page);
    md5l->addWidget(new QLabel("扩展名过滤(留空=全部):"));
    m_md5Filter = new QLineEdit();
    m_md5Filter->setPlaceholderText("e.g. .exe;.dll ;.bin");
    md5l->addWidget(m_md5Filter, 1);
    // 重命名页
    m_renamepage = new QWidget();
    auto *rl = new QHBoxLayout(m_renamepage);
    rl->addWidget(new QLabel("查找:"));
    m_find = new QLineEdit();
    rl->addWidget(m_find, 1);
    rl->addWidget(new QLabel("替换为:"));
    m_rep = new QLineEdit();
    rl->addWidget(m_rep, 1);
    rl->addWidget(new QLabel("前缀序号:"));
    m_prefix = new QLineEdit();
    m_prefix->setPlaceholderText("如 file_");
    rl->addWidget(m_prefix, 1);
    rl->addWidget(new QLabel("起始:"));
    m_start = new QLineEdit("1");
    m_start->setFixedWidth(50);
    rl->addWidget(m_start);
    // 扫描页
    m_scanpage = new QWidget();
    auto *sl = new QHBoxLayout(m_scanpage);
    sl->addWidget(new QLabel("最小大小(MB):"));
    m_minSize = new QLineEdit("10");
    m_minSize->setFixedWidth(70);
    sl->addWidget(m_minSize);
    sl->addStretch();

    m_stack->addWidget(m_md5page);
    m_stack->addWidget(m_renamepage);
    m_stack->addWidget(m_scanpage);
    root->addWidget(m_stack);

    // 结果表
    m_table = new QTableWidget(0, 4);
    m_table->setHorizontalHeaderLabels({"文件名", "大小", "MD5 / 新名称", "路径"});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    root->addWidget(m_table, 1);

    m_status = new QLabel("就绪");
    root->addWidget(m_status);

    connect(m_browse, &QPushButton::clicked, this, &FileToolsTab::browse);
    connect(go, &QPushButton::clicked, this, &FileToolsTab::run);
    connect(m_mode, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &FileToolsTab::changeMode);
    changeMode(0);
}

void FileToolsTab::changeMode(int idx)
{
    m_stack->setCurrentIndex(idx);
    m_table->setColumnCount(4);
    QStringList headers{"文件名", "大小", "MD5 / 新名称", "路径"};
    if (idx == 2) headers = {"文件名", "大小(MB)", "路径", ""};
    m_table->setHorizontalHeaderLabels(headers);
}

void FileToolsTab::browse()
{
    QString d = QFileDialog::getExistingDirectory(this, "选择目录", m_dir->text());
    if (!d.isEmpty()) m_dir->setText(d);
}

void FileToolsTab::run()
{
    m_dirPath = m_dir->text().trimmed();
    if (m_dirPath.isEmpty()) {
        m_status->setText("请先选择目录");
        return;
    }
    QFileInfo fi(m_dirPath);
    if (!fi.isDir()) { m_status->setText("目录无效"); return; }
    int mode = m_mode->currentIndex();
    if (mode == 0) runMd5();
    else if (mode == 1) runRename();
    else runScan();
}

void FileToolsTab::runMd5()
{
    m_table->setRowCount(0);
    QStringList exts = m_md5Filter->text().split(';', Qt::SkipEmptyParts);
    for (int i = 0; i < exts.size(); ++i) exts[i] = exts[i].trimmed().toLower();
    QDirIterator it(m_dirPath, QDir::Files, QDirIterator::Subdirectories);
    int n = 0;
    while (it.hasNext()) {
        QString path = it.next();
        QString ext = QFileInfo(path).suffix().toLower();
        if (!exts.isEmpty() && !exts.contains("." + ext)) continue;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) continue;
        QByteArray md5 = QCryptographicHash::hash(f.readAll(), QCryptographicHash::Md5).toHex();
        f.close();
        int row = m_table->rowCount();
        m_table->insertRow(row);
        m_table->setItem(row, 0, new QTableWidgetItem(QFileInfo(path).fileName()));
        m_table->setItem(row, 1, new QTableWidgetItem(
                QString::number(QFileInfo(path).size())));
        m_table->setItem(row, 2, new QTableWidgetItem(QString::fromLatin1(md5)));
        m_table->setItem(row, 3, new QTableWidgetItem(path));
        ++n;
        if (n >= 2000) break; // 限制避免卡死
    }
    m_status->setText(QString("共计算 %1 个文件的 MD5").arg(n));
}

void FileToolsTab::runRename()
{
    QString find = m_find->text();
    QString rep = m_rep->text();
    QString prefix = m_prefix->text();
    bool ok = false;
    int start = m_start->text().toInt(&ok);
    if (!ok) start = 1;

    QDirIterator it(m_dirPath, QDir::Files);
    QStringList files;
    while (it.hasNext()) files << it.next();
    // 保证确定性顺序
    files.sort();
    int changed = 0;
    for (int i = 0; i < files.size(); ++i) {
        QString path = files[i];
        QString name = QFileInfo(path).fileName();
        QString newName = name;
        if (!find.isEmpty()) newName = newName.replace(find, rep);
        if (!prefix.isEmpty()) newName = prefix + QString::number(start + i) + "_" + newName;
        QString newPath = QFileInfo(path).absolutePath() + "/" + newName;
        if (newName != name && QFile::rename(path, newPath)) {
            int row = m_table->rowCount();
            m_table->insertRow(row);
            m_table->setItem(row, 0, new QTableWidgetItem(name));
            m_table->setItem(row, 1, new QTableWidgetItem("-"));
            m_table->setItem(row, 2, new QTableWidgetItem(newName));
            m_table->setItem(row, 3, new QTableWidgetItem(newPath));
            ++changed;
        }
    }
    m_status->setText(QString("已重命名 %1 个文件").arg(changed));
}

void FileToolsTab::runScan()
{
    m_table->setRowCount(0);
    bool ok = false;
    qint64 minBytes = qint64(m_minSize->text().toDouble(&ok) * 1024 * 1024);
    if (!ok) minBytes = 10LL * 1024 * 1024;

    QStringList files;
    QDirIterator it(m_dirPath, QDir::Files, QDirIterator::Subdirectories);
    struct Info { QString path; qint64 size; };
    QVector<Info> hits;
    while (it.hasNext()) {
        QString p = it.next();
        QFileInfo fi(p);
        if (fi.size() >= minBytes) hits.append({p, fi.size()});
    }
    std::sort(hits.begin(), hits.end(), [](const Info &a, const Info &b) {
        return a.size > b.size;
    });
    for (const auto &h : hits) {
        int row = m_table->rowCount();
        m_table->insertRow(row);
        m_table->setItem(row, 0, new QTableWidgetItem(QFileInfo(h.path).fileName()));
        m_table->setItem(row, 1, new QTableWidgetItem(
                QString::number(h.size / 1048576.0, 'f', 2)));
        m_table->setItem(row, 2, new QTableWidgetItem(h.path));
    }
    m_status->setText(QString("扫描到 %1 个 ≥%2MB 的文件")
                .arg(hits.size()).arg(minBytes / 1048576));
}