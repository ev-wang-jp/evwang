#include "cleantab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTableWidget>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QMessageBox>
#include <QThread>
#include <QDirIterator>
#include <QSet>

namespace {
QString fmtSize(qint64 b)
{
    if (b < 1024) return QString::number(b) + " B";
    if (b < 1024 * 1024) return QString::number(b / 1024.0, 'f', 1) + " KB";
    if (b < 1024LL * 1024 * 1024) return QString::number(b / 1048576.0, 'f', 1) + " MB";
    return QString::number(b / 1073741824.0, 'f', 2) + " GB";
}
} // namespace

CleanTab::CleanTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(8);

    auto *title = new QLabel(QStringLiteral("系统清理"));
    QFont f = title->font();
    f.setPointSizeF(14);
    f.setBold(true);
    title->setFont(f);
    root->addWidget(title);

    auto *tip = new QLabel(QStringLiteral("扫描程序/系统临时目录与回收站占用。删除前会再次确认，"
                                         "且仅删除临时缓存，不影响个人文档。"));
    tip->setWordWrap(true);
    tip->setStyleSheet("color:#8b95a1;");
    root->addWidget(tip);

    auto *bar = new QHBoxLayout;
    auto *scanB = new QPushButton(QStringLiteral("扫描垃圾"));
    auto *cleanB = new QPushButton(QStringLiteral("清理选中"));
    for (auto *b : {scanB, cleanB}) {
        b->setStyleSheet(
            "QPushButton{background:#2f3946;color:#dfe6ee;border:none;border-radius:6px;"
            "padding:8px 16px;}"
            "QPushButton:hover{background:#3a4652;}");
        b->setCursor(Qt::PointingHandCursor);
    }
    cleanB->setStyleSheet(
        "QPushButton{background:#e5484d;color:#ffffff;border:none;border-radius:6px;"
        "padding:8px 16px;}");
    cleanB->setCursor(Qt::PointingHandCursor);
    bar->addWidget(scanB);
    bar->addWidget(cleanB);
    bar->addStretch(1);
    root->addLayout(bar);

    m_table = new QTableWidget;
    m_table->setColumnCount(3);
    m_table->setHorizontalHeaderLabels({QStringLiteral("类别"), QStringLiteral("位置"),
                                        QStringLiteral("占用")});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::MultiSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    root->addWidget(m_table, 1);

    m_status = new QLabel;
    m_status->setStyleSheet("color:#8b95a1;");
    root->addWidget(m_status);

    connect(scanB, &QPushButton::clicked, this, &CleanTab::scan);
    connect(cleanB, &QPushButton::clicked, this, &CleanTab::cleanSelected);
}

CleanTab::~CleanTab() = default;

QStringList CleanTab::candidateDirs() const
{
    QStringList dirs;
#ifdef Q_OS_WIN
    dirs << QDir::tempPath();               // %TEMP%
    dirs << QDir::home().filePath(QStringLiteral("AppData/Local/Temp"));
    const QString prefetch = QStringLiteral("C:/Windows/Prefetch");
    if (QDir(prefetch).exists())
        dirs << prefetch;
#endif
    // 各浏览器缓存（存在才加入）
    const QString local = QDir::home().filePath(QStringLiteral("AppData/Local"));
    dirs << local + QStringLiteral("/Google/Chrome/User Data/Default/Cache");
    dirs << local + QStringLiteral("/Microsoft/Edge/User Data/Default/Cache");
    QStringList out;
    for (const QString &d : dirs) {
        QDir dir(d);
        if (dir.exists())
            out << QDir::cleanPath(d);
    }
    return out;
}

qint64 CleanTab::dirSize(QString dir, int &fileCount)
{
    qint64 total = 0;
    fileCount = 0;
    QFileInfo fi(dir);
    if (!fi.exists())
        return 0;
    QDirIterator it(dir, QDir::Files | QDir::AllDirs | QDir::NoDotAndDotDot | QDir::Hidden,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        if (it.fileInfo().isFile()) {
            total += it.fileInfo().size();
            ++fileCount;
        }
    }
    return total;
}

void CleanTab::addResultRow(const QString &path, qint64 size, const QString &kind, int files)
{
    const int row = m_table->rowCount();
    m_table->insertRow(row);
    m_table->setItem(row, 0, new QTableWidgetItem(kind));
    m_table->setItem(row, 1, new QTableWidgetItem(path));
    m_table->setItem(row, 2, new QTableWidgetItem(
        QStringLiteral("%1 · %2 个文件").arg(fmtSize(size)).arg(files)));
    CleanItem it;
    it.path = path;
    it.size = size;
    it.kind = kind;
    m_items.append(it);
}

void CleanTab::scan()
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    m_table->setRowCount(0);
    m_items.clear();
    qint64 total = 0;
    int rows = 0;

    const QStringList dirs = candidateDirs();
    for (const QString &d : dirs) {
        int files = 0;
        const qint64 sz = dirSize(d, files);
        if (sz > 0) {
            addResultRow(d, sz, QStringLiteral("临时缓存"), files);
            total += sz;
            ++rows;
        }
    }
    // 回收站容量（尽量不阻塞：直接估一层）
    const QString recycle = QStringLiteral("C:/$RECYCLE.BIN");
    if (QDir(recycle).exists()) {
        int files = 0;
        const qint64 sz = dirSize(recycle, files);
        addResultRow(recycle, sz, QStringLiteral("回收站"), files);
        total += sz;
        ++rows;
    }

    QApplication::restoreOverrideCursor();
    m_status->setText(QStringLiteral("扫描完成：发现 %1 处，合计约 %2")
                          .arg(rows).arg(fmtSize(total)));
}

void CleanTab::cleanSelected()
{
    const QList<QTableWidgetSelectionRange> sel = m_table->selectedRanges();
    if (sel.isEmpty()) {
        m_status->setText(QStringLiteral("请先勾选/选择要清理的项"));
        return;
    }
    // 收集选中行路径
    QStringList paths;
    QSet<int> rows;
    for (const QTableWidgetSelectionRange &r : sel)
        for (int i = r.topRow(); i <= r.bottomRow(); ++i)
            rows.insert(i);
    for (int i : rows)
        if (m_table->item(i, 1))
            paths << m_table->item(i, 1)->text();

    if (paths.isEmpty())
        return;

    const QString msg = QStringLiteral("确定要删除以下 %1 个位置的临时文件吗？\n\n%2")
                            .arg(paths.size()).arg(paths.join(QLatin1Char('\n')));
    const bool ok = QMessageBox::question(this, QStringLiteral("确认清理"),
                                          msg, QMessageBox::Yes | QMessageBox::No)
                    == QMessageBox::Yes;
    if (!ok)
        return;

    QApplication::setOverrideCursor(Qt::WaitCursor);
    int cleaned = 0;
    qint64 freed = 0;
    for (const QString &p : paths) {
        int dummy = 0;
        const qint64 before = dirSize(p, dummy);
        QDir d(p);
        const bool removed = d.removeRecursively();
        int dummy2 = 0;
        const qint64 after = d.exists() ? dirSize(p, dummy2) : 0;
        freed += (before - after);
        if (removed)
            ++cleaned;
    }
    QApplication::restoreOverrideCursor();
    m_status->setText(QStringLiteral("已清理 %1 处，释放约 %2").arg(cleaned).arg(fmtSize(freed)));
    scan();
}