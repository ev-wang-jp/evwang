#include "dirscantab.h"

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
#include <QMap>
#include <QPair>
#include <algorithm>

namespace {
QString fmtSize(qint64 b)
{
    if (b < 1024) return QString::number(b) + " B";
    if (b < 1024 * 1024) return QString::number(b / 1024.0, 'f', 1) + " KB";
    if (b < 1024 * 1024 * 1024) return QString::number(b / 1048576.0, 'f', 1) + " MB";
    return QString::number(b / 1073741824.0, 'f', 2) + " GB";
}
QString relPath(const QString &full, const QString &root)
{
    if (full == root) return "[根目录]";
    QString r = full;
    if (r.startsWith(root)) r = r.mid(root.size());
    while (r.startsWith('/') || r.startsWith('\\')) r = r.mid(1);
    return r;
}
QString rootTotal(const QString &root, const QMap<QString, qint64> &agg)
{
    if (agg.contains(root)) return fmtSize(agg.value(root));
    qint64 s = 0;
    for (auto it = agg.constBegin(); it != agg.constEnd(); ++it)
        if (it.key().startsWith(root)) s += it.value();
    return fmtSize(s);
}
}

DirScanTab::DirScanTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    auto *bar = new QHBoxLayout();
    bar->addWidget(new QLabel("目录:"));
    m_path = new QLineEdit();
    m_path->setText(QDir::homePath());
    bar->addWidget(m_path, 1);
    auto *browseB = new QPushButton("浏览…");
    auto *scanB = new QPushButton("开始分析");
    bar->addWidget(browseB);
    bar->addWidget(scanB);
    root->addLayout(bar);

    auto *lbl = new QLabel("子目录大小（顶层 → 深层）");
    root->addWidget(lbl);
    m_dirs = new QTableWidget(0, 3);
    m_dirs->setHorizontalHeaderLabels({"目录", "大小", "文件数"});
    m_dirs->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_dirs->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_dirs->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_dirs->setEditTriggers(QAbstractItemView::NoEditTriggers);
    root->addWidget(m_dirs, 2);

    auto *lbl2 = new QLabel("最大的 100 个文件");
    root->addWidget(lbl2);
    m_files = new QTableWidget(0, 3);
    m_files->setHorizontalHeaderLabels({"文件", "大小", "目录"});
    m_files->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_files->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_files->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_files->setEditTriggers(QAbstractItemView::NoEditTriggers);
    root->addWidget(m_files, 2);

    m_status = new QLabel("就绪");
    root->addWidget(m_status);

    connect(browseB, &QPushButton::clicked, this, &DirScanTab::browse);
    connect(scanB, &QPushButton::clicked, this, &DirScanTab::scan);
}

void DirScanTab::browse()
{
    QString d = QFileDialog::getExistingDirectory(this, "选择目录", m_path->text());
    if (!d.isEmpty()) m_path->setText(d);
}

void DirScanTab::scan()
{
    QString rootp = m_path->text().trimmed();
    if (rootp.isEmpty()) return;
    m_dirs->setRowCount(0);
    m_files->setRowCount(0);
    m_status->setText("扫描中…");
    QApplication::processEvents();

    QElapsedTimer et; et.start();

    QMap<QString, qint64> dirSize;      // path -> total bytes
    QMap<QString, qint64> dirCount;     // path -> file count
    struct F { QString path; qint64 size; };
    QVector<F> bigFiles;

    QDirIterator it(rootp, QDir::Files | QDir::Dirs | QDir::NoSymLinks | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        QString p = it.next();
        QFileInfo fi = it.fileInfo();
        if (fi.isDir()) continue;
        qint64 sz = fi.size();
        dirSize[fi.absolutePath()] += sz;
        dirCount[fi.absolutePath()] += 1;
        bigFiles.push_back({fi.absoluteFilePath(), sz});
    }

    // 汇总到各层父目录（不用子目录的自占，只统计文件归属的目录链）
    QMap<QString, qint64> agg;
    QMap<QString, qint64> aggCount;
    for (auto it2 = dirSize.constBegin(); it2 != dirSize.constEnd(); ++it2) {
        QString d = it2.key();
        while (d.startsWith(rootp)) {
            agg[d] += it2.value();
            aggCount[d] += dirCount.value(d);
            if (d == rootp) break;
            int slash = d.lastIndexOf('/');
            if (slash < 0) break;
            d = d.left(slash);
        }
    }

    // 大文件排序取前 100
    QVector<F> top = bigFiles;
    std::sort(top.begin(), top.end(), [](const F &a, const F &b) { return a.size > b.size; });
    if (top.size() > 100) top.resize(100);

    m_files->setRowCount(top.size());
    for (int i = 0; i < top.size(); ++i) {
        QFileInfo fi(top[i].path);
        m_files->setItem(i, 0, new QTableWidgetItem(fi.fileName()));
        m_files->setItem(i, 1, new QTableWidgetItem(fmtSize(top[i].size)));
        m_files->setItem(i, 2, new QTableWidgetItem(fi.absolutePath()));
    }

    // 目录按大小排序
    QVector<QPair<QString,qint64>> dirs;
    dirs.reserve(agg.size());
    for (auto it2 = agg.constBegin(); it2 != agg.constEnd(); ++it2)
        dirs.append({it2.key(), it2.value()});
    std::sort(dirs.begin(), dirs.end(),
              [](const QPair<QString,qint64>&a, const QPair<QString,qint64>&b){ return a.second>b.second; });

    m_dirs->setRowCount(dirs.size());
    for (int i = 0; i < dirs.size(); ++i) {
        m_dirs->setItem(i, 0, new QTableWidgetItem(relPath(dirs[i].first, rootp)));
        m_dirs->setItem(i, 1, new QTableWidgetItem(fmtSize(dirs[i].second)));
        m_dirs->setItem(i, 2, new QTableWidgetItem(QString::number(aggCount.value(dirs[i].first))));
    }

    m_status->setText(QString("扫描完成：%1 个目录 / %2 个文件，用时 %3 秒，总大小 %4")
        .arg(agg.size()).arg(bigFiles.size())
        .arg(et.elapsed() / 1000.0, 0, 'f', 1)
        .arg(rootTotal(rootp, agg)));
}