#include "launchertab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QListWidget>
#include <QListWidgetItem>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QFileDialog>
#include <QInputDialog>
#include <QProcess>
#include <QDesktopServices>
#include <QFileInfo>
#include <QUrl>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QCloseEvent>
#include <QIcon>

#include <QSqlDatabase>
#include <QSqlQuery>

namespace {
const QString kDbConn = QStringLiteral("launcher_db_conn");

QString dbPath()
{
    QString dir = QCoreApplication::applicationDirPath();
    if (dir.isEmpty()) dir = QStringLiteral(".");
    return QDir(dir).filePath(QStringLiteral("launcher.db"));
}

QSqlDatabase db()
{
    if (QSqlDatabase::contains(kDbConn))
        return QSqlDatabase::database(kDbConn);
    QSqlDatabase d = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), kDbConn);
    d.setDatabaseName(dbPath());
    d.open();
    QSqlQuery q(d);
    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS launcher("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "name TEXT NOT NULL,"
        "path TEXT NOT NULL,"
        "args TEXT);"));
    return d;
}
} // namespace

LauncherTab::LauncherTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(8);

    auto *title = new QLabel(QStringLiteral("快捷启动器"));
    QFont f = title->font();
    f.setPointSizeF(14);
    f.setBold(true);
    title->setFont(f);
    root->addWidget(title);

    auto *bar = new QHBoxLayout;
    m_count = new QLabel;
    m_count->setStyleSheet("color:#8b95a1;");
    auto *addB = new QPushButton(QStringLiteral("＋ 添加程序"));
    auto *delB = new QPushButton(QStringLiteral("删除选中"));
    for (auto *b : {addB, delB}) {
        b->setStyleSheet(
            "QPushButton{background:#2f3946;color:#dfe6ee;border:none;border-radius:6px;"
            "padding:8px 14px;}"
            "QPushButton:hover{background:#3a4652;}");
        b->setCursor(Qt::PointingHandCursor);
    }
    bar->addWidget(m_count);
    bar->addStretch(1);
    bar->addWidget(addB);
    bar->addWidget(delB);
    root->addLayout(bar);

    m_list = new QListWidget;
    m_list->setStyleSheet(
        "QListWidget{background:#171d24;border:1px solid #2a323b;border-radius:8px;outline:none;}"
        "QListWidget::item{padding:12px;border-radius:6px;color:#dfe6ee;margin:2px;}"
        "QListWidget::item:hover{background:#1f2730;}"
        "QListWidget::item:selected{background:#2f3946;color:#ffffff;}");
    connect(m_list, &QListWidget::itemDoubleClicked, this, &LauncherTab::openSelected);
    root->addWidget(m_list, 1);

    auto *hint = new QLabel(QStringLiteral("双击条目即可启动，单击选中后点“删除选中”可移除。"));
    hint->setStyleSheet("color:#8b95a1;");
    root->addWidget(hint);

    connect(addB, &QPushButton::clicked, this, &LauncherTab::addItem);
    connect(delB, &QPushButton::clicked, this, &LauncherTab::deleteSelected);

    refreshList();
}

void LauncherTab::addItem()
{
    const QString path = pickExecutable();
    if (path.isEmpty())
        return;
    QString name = QFileInfo(path).completeBaseName();
    bool ok = false;
    const QString custom = QInputDialog::getText(this, QStringLiteral("名称"),
                                                 QStringLiteral("条目名称:"),
                                                 QLineEdit::Normal, name, &ok);
    if (ok && !custom.trimmed().isEmpty())
        name = custom.trimmed();

    QSqlQuery q(db());
    q.prepare(QStringLiteral("INSERT INTO launcher(name,path) VALUES(?,?);"));
    q.addBindValue(name);
    q.addBindValue(path);
    q.exec();
    refreshList();
}

QString LauncherTab::pickExecutable()
{
    return QFileDialog::getOpenFileName(
        this, QStringLiteral("选择软件/脚本"),
        QString(),
        QStringLiteral("程序 (*.exe *.bat *.cmd *.lnk);;所有文件 (*)"));
}

void LauncherTab::openSelected()
{
    QListWidgetItem *cur = m_list->currentItem();
    if (!cur)
        return;
    const QString path = cur->data(Qt::UserRole).toString();
    if (path.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)
            || path.endsWith(QStringLiteral(".bat"), Qt::CaseInsensitive)
            || path.endsWith(QStringLiteral(".cmd"), Qt::CaseInsensitive)) {
        QProcess::startDetached(path);
    } else {
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    }
}

void LauncherTab::deleteSelected()
{
    QListWidgetItem *cur = m_list->currentItem();
    if (!cur)
        return;
    const QString path = cur->data(Qt::UserRole).toString();
    QSqlQuery q(db());
    q.prepare(QStringLiteral("DELETE FROM launcher WHERE path=?;"));
    q.addBindValue(path);
    q.exec();
    refreshList();
}

void LauncherTab::refreshList()
{
    m_list->clear();
    QSqlQuery q(db());
    q.exec(QStringLiteral("SELECT name,path FROM launcher ORDER BY name;"));
    while (q.next()) {
        const QString name = q.value(0).toString();
        const QString path = q.value(1).toString();
        auto *item = new QListWidgetItem(QStringLiteral("%1\n%2").arg(name, path), m_list);
        item->setData(Qt::UserRole, path);
        QIcon ic = QIcon(path);
        if (!ic.isNull())
            item->setIcon(ic);
    }
    updateCount();
}

void LauncherTab::updateCount()
{
    int n = 0;
    QSqlQuery q(db());
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM launcher;")) && q.next())
        n = q.value(0).toInt();
    m_count->setText(QStringLiteral("%1 个快捷方式").arg(n));
}