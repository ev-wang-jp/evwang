#include "screentab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QListView>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFileDialog>
#include <QDesktopServices>
#include <QUrl>
#include <QClipboard>
#include <QApplication>
#include <QMessageBox>
#include <QStandardPaths>
#include <QFileIconProvider>
#include <algorithm>

namespace {
bool isImage(const QString &path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == QStringLiteral("png") || ext == QStringLiteral("jpg")
        || ext == QStringLiteral("jpeg") || ext == QStringLiteral("bmp")
        || ext == QStringLiteral("gif") || ext == QStringLiteral("webp")
        || ext == QStringLiteral("svg");
}
} // namespace

ScreenManagerTab::ScreenManagerTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(8);

    auto *title = new QLabel(QStringLiteral("截图管家"));
    QFont tf = title->font();
    tf.setPointSizeF(14);
    tf.setBold(true);
    title->setFont(tf);
    root->addWidget(title);

    auto *bar = new QHBoxLayout;
    m_dirEdit = new QLineEdit;
    m_dirEdit->setStyleSheet(
        "QLineEdit{background:#171d24;border:1px solid #2a323b;border-radius:6px;color:#dfe6ee;padding:6px;}");
    auto *browseB = new QPushButton(QStringLiteral("选择目录"));
    auto *refreshB = new QPushButton(QStringLiteral("刷新"));
    auto *openB = new QPushButton(QStringLiteral("打开"));
    auto *copyB = new QPushButton(QStringLiteral("复制路径"));
    auto *delB = new QPushButton(QStringLiteral("删除选中"));
    for (auto *b : {browseB, refreshB, openB, copyB, delB}) {
        b->setStyleSheet(
            "QPushButton{background:#2f3946;color:#dfe6ee;border:none;border-radius:6px;padding:7px 12px;}"
            "QPushButton:hover{background:#3a4652;}");
        b->setCursor(Qt::PointingHandCursor);
    }
    delB->setStyleSheet(
        "QPushButton{background:#e5484d;color:#fff;border:none;border-radius:6px;padding:7px 12px;}"
        "QPushButton:hover{background:#ef5a5f;}");
    delB->setCursor(Qt::PointingHandCursor);
    bar->addWidget(m_dirEdit, 1);
    bar->addWidget(browseB);
    bar->addWidget(refreshB);
    bar->addWidget(openB);
    bar->addWidget(copyB);
    bar->addWidget(delB);
    root->addLayout(bar);

    m_grid = new QListWidget;
    m_grid->setViewMode(QListView::IconMode);
    m_grid->setIconSize(QSize(96, 96));
    m_grid->setGridSize(QSize(132, 118));
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setMovement(QListView::Static);
    m_grid->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_grid->setStyleSheet(
        "QListWidget{background:#171d24;border:1px solid #2a323b;border-radius:8px;color:#dfe6ee;}"
        "QListWidget::item{padding:4px;}"
        "QListWidget::item:selected{background:#2f3946;border:1px solid #4a9eff;border-radius:6px;}");
    root->addWidget(m_grid, 1);

    m_status = new QLabel;
    m_status->setStyleSheet("color:#8b95a1;");
    root->addWidget(m_status);

    connect(browseB, &QPushButton::clicked, this, &ScreenManagerTab::browse);
    connect(refreshB, &QPushButton::clicked, this, &ScreenManagerTab::refresh);
    connect(m_grid, &QListWidget::itemDoubleClicked, this, &ScreenManagerTab::onItemDoubleClicked);
    connect(openB, &QPushButton::clicked, this, &ScreenManagerTab::openSelected);
    connect(copyB, &QPushButton::clicked, this, &ScreenManagerTab::copyPath);
    connect(delB, &QPushButton::clicked, this, &ScreenManagerTab::deleteSelected);

    // 默认浏览桌面（截图默认保存位置）
    m_dir = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    m_dirEdit->setText(m_dir);
    loadDir(m_dir);
}

void ScreenManagerTab::browse()
{
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("选择截图目录"), m_dir);
    if (dir.isEmpty())
        return;
    m_dir = dir;
    m_dirEdit->setText(dir);
    loadDir(dir);
}

void ScreenManagerTab::refresh()
{
    const QString dir = m_dirEdit->text().trimmed();
    if (!dir.isEmpty() && QDir(dir).exists()) {
        m_dir = dir;
        loadDir(dir);
    }
}

void ScreenManagerTab::loadDir(const QString &dir)
{
    m_grid->clear();
    QFileInfoList newestList;
    QDirIterator it(dir, QDir::Files | QDir::NoDotAndDotDot,
                    QDirIterator::NoIteratorFlags);
    while (it.hasNext()) {
        it.next();
        const QString path = it.filePath();
        if (isImage(path))
            newestList << QFileInfo(path);
    }

    // 按修改时间排序，只保留最近 10 张
    std::sort(newestList.begin(), newestList.end(),
              [](const QFileInfo &a, const QFileInfo &b) {
                  return a.lastModified() > b.lastModified();
              });
    QFileIconProvider provider;
    const int keep = qMin(10, newestList.size());
    for (int i = 0; i < keep; ++i) {
        const QFileInfo &fi = newestList[i];
        const QIcon icon = provider.icon(fi);
        auto *item = new QListWidgetItem(icon, fi.fileName());
        item->setToolTip(fi.absoluteFilePath());
        item->setData(Qt::UserRole, fi.absoluteFilePath());
        item->setSizeHint(QSize(120, 108));
        m_grid->addItem(item);
    }
    m_status->setText(QStringLiteral("最近 %1 张（共 %2 张图片）").arg(keep).arg(newestList.size()));
}

void ScreenManagerTab::onItemDoubleClicked()
{
    openSelected();
}

void ScreenManagerTab::openSelected()
{
    QList<QListWidgetItem *> sel = m_grid->selectedItems();
    if (sel.isEmpty()) {
        QListWidgetItem *cur = m_grid->currentItem();
        if (cur) sel << cur;
    }
    for (QListWidgetItem *it : sel)
        QDesktopServices::openUrl(QUrl::fromLocalFile(it->data(Qt::UserRole).toString()));
}

void ScreenManagerTab::copyPath()
{
    QList<QListWidgetItem *> sel = m_grid->selectedItems();
    if (sel.isEmpty())
        return;
    QStringList paths;
    for (QListWidgetItem *it : sel)
        paths << it->data(Qt::UserRole).toString();
    QApplication::clipboard()->setText(paths.join(QLatin1Char('\n')));
    m_status->setText(QStringLiteral("已复制 %1 个路径").arg(paths.size()));
}

void ScreenManagerTab::deleteSelected()
{
    QList<QListWidgetItem *> sel = m_grid->selectedItems();
    if (sel.isEmpty()) {
        m_status->setText(QStringLiteral("请先选中要删除的图片"));
        return;
    }
    const bool ok = QMessageBox::question(
                        this, QStringLiteral("删除确认"),
                        QStringLiteral("确定删除选中 %1 个图片吗？").arg(sel.size()),
                        QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes;
    if (!ok)
        return;
    int n = 0;
    for (QListWidgetItem *it : sel) {
        const QString path = it->data(Qt::UserRole).toString();
        if (QFileInfo::exists(path) && QFile::remove(path))
            ++n;
    }
    loadDir(m_dir);
    m_status->setText(QStringLiteral("已删除 %1 张").arg(n));
}