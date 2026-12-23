#include "databasetab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSplitter>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QTreeWidget>
#include <QTableView>
#include <QPlainTextEdit>
#include <QHeaderView>
#include <QFileDialog>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlQueryModel>
#include <QSqlError>
#include <QSqlDriver>
#include <QSqlRecord>
#include <QSqlIndex>
#include <QSqlField>
#include <QMessageBox>
#include <QMutex>
#include <QClipboard>
#include <QAbstractItemView>

namespace {
const char *kConnName = "assistant_conn";
}

DatabaseTab::DatabaseTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    // ---- 顶部连接配置 ----
    auto *connBar = new QHBoxLayout();
    connBar->addWidget(new QLabel("类型:"));
    m_driver = new QComboBox();
    populateDrivers();
    connBar->addWidget(m_driver);
    connBar->addWidget(new QLabel("文件:"));
    m_sqlitePath = new QLineEdit();
    m_sqlitePath->setPlaceholderText("xxx.db");
    connBar->addWidget(m_sqlitePath, 1);
    m_browse = new QPushButton("浏览…");
    connBar->addWidget(m_browse);
    root->addLayout(connBar);

    auto *srvBar = new QHBoxLayout();
    srvBar->addWidget(new QLabel("主机:"));
    m_host = new QLineEdit();
    m_host->setPlaceholderText("127.0.0.1");
    srvBar->addWidget(m_host);
    srvBar->addWidget(new QLabel("端口:"));
    m_port = new QLineEdit();
    m_port->setPlaceholderText("自动");
    srvBar->addWidget(m_port, 0);
    srvBar->addWidget(new QLabel("用户:"));
    m_user = new QLineEdit();
    srvBar->addWidget(m_user);
    srvBar->addWidget(new QLabel("密码:"));
    m_pass = new QLineEdit();
    m_pass->setEchoMode(QLineEdit::Password);
    srvBar->addWidget(m_pass);
    srvBar->addWidget(new QLabel("库名:"));
    m_dbName = new QLineEdit();
    m_dbName->setPlaceholderText("database");
    srvBar->addWidget(m_dbName);
    root->addLayout(srvBar);

    auto *btnBar = new QHBoxLayout();
    m_connect = new QPushButton("连接");
    m_disconnect = new QPushButton("断开");
    m_disconnect->setEnabled(false);
    btnBar->addWidget(m_connect);
    btnBar->addWidget(m_disconnect);
    m_status = new QLabel("未连接");
    m_status->setStyleSheet("color:#8892a0;");
    btnBar->addWidget(m_status);
    btnBar->addStretch();
    root->addLayout(btnBar);

    // ---- 中部 结构树 | 查询区 ----
    auto *split = new QSplitter(Qt::Horizontal);
    m_tree = new QTreeWidget();
    m_tree->setHeaderHidden(true);
    split->addWidget(m_tree);

    auto *right = new QSplitter(Qt::Vertical);
    auto *sqlArea = new QWidget();
    auto *sqlLay = new QVBoxLayout(sqlArea);
    sqlLay->setContentsMargins(0, 0, 0, 0);
    auto *sqlBar = new QHBoxLayout();
    sqlBar->addWidget(new QLabel("SQL:"));
    sqlBar->addStretch();
    m_run = new QPushButton("执行");
    sqlBar->addWidget(m_run);
    sqlLay->addLayout(sqlBar);
    m_sql = new QPlainTextEdit();
    m_sql->setPlaceholderText("输入 SELECT / DDL / 其他 SQL…（SELECT 显示在下方表格，支持 ; 分隔多语句）");
    sqlLay->addWidget(m_sql);
    right->addWidget(sqlArea);

    m_result = new QTableView();
    m_result->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_result->horizontalHeader()->setStretchLastSection(true);
    right->addWidget(m_result);
    right->setStretchFactor(0, 0);
    right->setStretchFactor(1, 1);
    split->addWidget(right);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    root->addWidget(split, 1);

    // 结果工具栏
    auto *resBar = new QHBoxLayout();
    m_schema = new QPushButton("表结构");
    m_exportCsv = new QPushButton("导出 CSV");
    m_copySel = new QPushButton("复制选中");
    m_schema->setEnabled(false);
    m_exportCsv->setEnabled(false);
    m_copySel->setEnabled(false);
    resBar->addWidget(m_schema);
    resBar->addWidget(m_exportCsv);
    resBar->addWidget(m_copySel);
    resBar->addStretch();
    resBar->insertWidget(0, new QLabel("结果操作:"));
    root->addLayout(resBar);

    connect(m_driver, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &DatabaseTab::onDriverChanged);
    connect(m_browse, &QPushButton::clicked, this, &DatabaseTab::browseSqlite);
    connect(m_connect, &QPushButton::clicked, this, &DatabaseTab::connectDb);
    connect(m_disconnect, &QPushButton::clicked, this, &DatabaseTab::disconnectDb);
    connect(m_run, &QPushButton::clicked, this, &DatabaseTab::runSql);
    connect(m_tree, &QTreeWidget::itemDoubleClicked,
            this, &DatabaseTab::onTableDoubleClicked);
    connect(m_tree, &QTreeWidget::itemSelectionChanged,
            this, &DatabaseTab::onTreeSelectionChanged);
    connect(m_schema, &QPushButton::clicked, this, &DatabaseTab::showSchema);
    connect(m_exportCsv, &QPushButton::clicked, this, &DatabaseTab::exportCsv);
    connect(m_copySel, &QPushButton::clicked, this, &DatabaseTab::copySelection);
    onDriverChanged();
}

DatabaseTab::~DatabaseTab()
{
    disconnectDb();
}

void DatabaseTab::populateDrivers()
{
    const QStringList avail = QSqlDatabase::drivers();
    QList<QPair<QString, QString>> candidates = {
        {"SQLite", "QSQLITE"},
        {"MySQL/MariaDB", "QMYSQL"},
        {"PostgreSQL", "QPSQL"},
        {"ODBC (SQL Server/其他)", "QODBC"},
        {"Oracle", "QOCI"},
    };
    m_driver->addItem(QString("SQLite (内置)"), QString("QSQLITE"));
    for (const auto &c : candidates) {
        if (c.first == "SQLite" && c.second == "QSQLITE")
            continue; // 已加过
        if (avail.contains(c.second))
            m_driver->addItem(QString("%1  [已安装]").arg(c.first), c.second);
        else
            m_driver->addItem(QString("%1  [驱动未装]").arg(c.first), c.second);
    }
    if (!m_driver->count()) {
        m_driver->addItem("(没有可用数据库驱动)", "");
        m_connect->setEnabled(false);
    }
}

void DatabaseTab::onDriverChanged()
{
    const QString drv = m_driver->currentData().toString();
    const bool sqlite = (drv.compare("QSQLITE", Qt::CaseInsensitive) == 0);
    m_sqlitePath->setEnabled(sqlite);
    m_browse->setEnabled(sqlite);
    m_host->setEnabled(!sqlite);
    m_port->setEnabled(!sqlite);
    m_user->setEnabled(!sqlite);
    m_pass->setEnabled(!sqlite);
    m_dbName->setEnabled(!sqlite);
}

void DatabaseTab::browseSqlite()
{
    QString f = QFileDialog::getOpenFileName(this, "选择 SQLite 数据库",
                                             QString(), "数据库 (*.db *.sqlite *.sqlite3 *.db3);;所有文件 (*)");
    if (!f.isEmpty())
        m_sqlitePath->setText(f);
}

QString DatabaseTab::quoteId(const QString &id) const
{
    const QString drv = m_driver->currentData().toString();
    // 防止注入：去掉已有引号后按驱动加对应引号
    QString clean = id;
    clean.remove(QChar('"')).remove(QChar('`')).remove(QChar('\'')).remove(QChar('[')).remove(QChar(']'));
    if (drv.compare("QMYSQL", Qt::CaseInsensitive) == 0)
        return "`" + clean + "`";
    if (drv.compare("QODBC", Qt::CaseInsensitive) == 0)
        return "[" + clean + "]";
    return "\"" + clean + "\"";
}

void DatabaseTab::connectDb()
{
    const QString drv = m_driver->currentData().toString();
    if (drv.isEmpty()) { QMessageBox::warning(this, "数据库", "无可用驱动"); return; }

    if (QSqlDatabase::contains(kConnName))
        QSqlDatabase::removeDatabase(kConnName);

    QSqlDatabase db = QSqlDatabase::addDatabase(drv, kConnName);
    if (drv.compare("QSQLITE", Qt::CaseInsensitive) == 0) {
        QString f = m_sqlitePath->text().trimmed();
        if (f.isEmpty()) { QMessageBox::warning(this, "数据库", "请选择 SQLite 文件"); return; }
        db.setDatabaseName(f);
    } else {
        if (!m_host->text().trimmed().isEmpty()) db.setHostName(m_host->text().trimmed());
        bool okp = false; int port = m_port->text().trimmed().toInt(&okp);
        if (okp) db.setPort(port);
        db.setUserName(m_user->text().trimmed());
        db.setPassword(m_pass->text());
        db.setDatabaseName(m_dbName->text().trimmed());
    }

    if (!db.open()) {
        m_status->setText("连接失败");
        m_status->setStyleSheet("color:#e05a5a;");
        QMessageBox::warning(this, "数据库", "打开失败:\n" + db.lastError().text());
        return;
    }

    m_db = new QSqlDatabase(db);
    m_connect->setEnabled(false);
    m_disconnect->setEnabled(true);
    m_driver->setEnabled(false);
    m_status->setText("已连接: " + db.driverName());
    m_status->setStyleSheet("color:#4ac06a;");
    refreshTree();
}

void DatabaseTab::disconnectDb()
{
    if (m_db) { delete m_db; m_db = nullptr; }
    if (QSqlDatabase::contains(kConnName)) {
        QSqlDatabase::database(kConnName, false).close();
        QSqlDatabase::removeDatabase(kConnName);
    }
    m_tree->clear();
    if (m_model) { delete m_model; m_model = nullptr; }
    m_schema->setEnabled(false);
    m_exportCsv->setEnabled(false);
    m_copySel->setEnabled(false);
    m_connect->setEnabled(true);
    m_disconnect->setEnabled(false);
    m_driver->setEnabled(true);
    m_status->setText("未连接");
    m_status->setStyleSheet("color:#8892a0;");
}

void DatabaseTab::refreshTree()
{
    if (!m_db || !m_db->isOpen()) return;
    m_tree->clear();
    QSqlDatabase db = *m_db;

    // 表
    auto *tblRoot = new QTreeWidgetItem(m_tree, {"表"}, 1);
    const QList<QString> tables = db.tables(QSql::Tables);
    for (const QString &t : tables)
        new QTreeWidgetItem(tblRoot, {t}, 2);
    tblRoot->setExpanded(true);

    // 视图
    auto *viewRoot = new QTreeWidgetItem(m_tree, {"视图"}, 3);
    const QList<QString> views = db.tables(QSql::Views);
    for (const QString &v : views)
        new QTreeWidgetItem(viewRoot, {v}, 4);
    viewRoot->setExpanded(true);

    // 系统表
    auto *sysRoot = new QTreeWidgetItem(m_tree, {"系统表"}, 5);
    const QList<QString> sys = db.tables(QSql::SystemTables);
    for (const QString &s : sys)
        new QTreeWidgetItem(sysRoot, {s}, 6);
    sysRoot->setExpanded(false);

    m_status->setText(QString("已连接: %1  表 %2 个，视图 %3 个")
                      .arg(db.driverName()).arg(tables.size()).arg(views.size()));
}

void DatabaseTab::onTableDoubleClicked(QTreeWidgetItem *item, int)
{
    if (!item) return;
    int kind = item->type();
    if (kind != 2 && kind != 4) return; // 只允许双击 表/视图

    if (!m_db || !m_db->isOpen()) return;
    QString q = "SELECT * FROM " + quoteId(item->text(0));
    if (kind == 2)
        q += " LIMIT 1000";
    m_sql->setPlainText(q);
    runSql();
}

void DatabaseTab::runSql()
{
    if (!m_db || !m_db->isOpen()) {
        QMessageBox::information(this, "数据库", "请先连接数据库");
        return;
    }
    QSqlDatabase db = *m_db;
    const QString script = m_sql->toPlainText();
    if (script.trimmed().isEmpty()) return;

    if (m_model) { delete m_model; m_model = nullptr; }
    m_model = new QSqlQueryModel(m_result);
    m_model->setQuery(script, db);
    if (m_model->lastError().isValid())
        m_status->setText("SQL 错误: " + m_model->lastError().text());
    else
        m_status->setText(QString("查询成功: %1 行 x %2 列")
                          .arg(m_model->rowCount()).arg(m_model->columnCount()));
    m_model->setHeaderData(0, Qt::Horizontal, "#");
    m_result->setModel(m_model);
    const bool hasData = m_model->rowCount() > 0;
    m_exportCsv->setEnabled(hasData);
    m_copySel->setEnabled(hasData);
}

void DatabaseTab::onTreeSelectionChanged()
{
    bool enabled = false;
    QTreeWidgetItem *it = m_tree->currentItem();
    if (it) {
        int kind = it->type();
        enabled = (kind == 2 || kind == 4); // 表/视图
    }
    m_schema->setEnabled(enabled);
}

void DatabaseTab::showSchema()
{
    if (!m_db || !m_db->isOpen()) return;
    QTreeWidgetItem *it = m_tree->currentItem();
    if (!it) return;
    const QString table = it->text(0);

    QSqlDatabase db = *m_db;
    QStringList lines;
    lines << "-- 表结构: " + table;

    // 列名 + 类型(尽力而为)
    QSqlRecord rec = db.record(table);
    for (int i = 0; i < rec.count(); ++i) {
        const QVariant::Type vt = rec.field(i).type();
        QString t = QVariant::typeToName(vt);
        if (t.isEmpty())
            t = QString("type#%1").arg(int(vt));
        lines << QString("%1  %2").arg(rec.fieldName(i), -24).arg(t);
    }
    // 主键
    QSqlIndex pk = db.primaryIndex(table);
    QStringList pks;
    for (int i = 0; i < pk.count(); ++i) pks << pk.fieldName(i);
    lines << "-- 主键: " + (pks.isEmpty() ? QString("(无)") : pks.join(", "));

    m_sql->setPlainText(lines.join("\n"));
    m_status->setText(QString("表 %1：%2 列，主键 %3")
                      .arg(table).arg(rec.count())
                      .arg(pks.isEmpty() ? QString("无") : pks.join(",")));
}

void DatabaseTab::exportCsv()
{
    if (!m_model || m_model->rowCount() == 0) return;
    QString f = QFileDialog::getSaveFileName(this, "导出 CSV", "export.csv", "CSV (*.csv)");
    if (f.isEmpty()) return;

    QFile file(f);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "导出", "无法写入文件");
        return;
    }
    // UTF-8 带 BOM，方便 Excel 直接打开
    file.write("\xEF\xBB\xBF");
    QStringList rows;
    QStringList header;
    for (int c = 0; c < m_model->columnCount(); ++c)
        header << m_model->headerData(c, Qt::Horizontal).toString();
    rows << header.join(",");
    for (int r = 0; r < m_model->rowCount(); ++r) {
        QStringList cols;
        for (int c = 0; c < m_model->columnCount(); ++c) {
            QString v = m_model->data(m_model->index(r, c)).toString();
            v.replace("\"", "\"\"");
            if (v.contains(',') || v.contains('"') || v.contains('\n'))
                v = "\"" + v + "\"";
            cols << v;
        }
        rows << cols.join(",");
    }
    file.write(rows.join("\n").toUtf8());
    file.close();
    m_status->setText(QString("已导出 %1 行到 %2").arg(m_model->rowCount()).arg(f));
}

void DatabaseTab::copySelection()
{
    if (!m_result || !m_result->selectionModel()) return;
    const auto idxs = m_result->selectionModel()->selectedIndexes();
    if (idxs.isEmpty()) {
        QMessageBox::information(this, "复制", "请先选择要复制的单元格");
        return;
    }
    // 按行分组，保持行列对齐
    QMap<int, QMap<int, QString>> grid;
    int minRow = INT_MAX, maxRow = INT_MIN, minCol = INT_MAX, maxCol = INT_MIN;
    for (const QModelIndex &ix : idxs) {
        if (!ix.isValid()) continue;
        grid[ix.row()][ix.column()] = ix.data().toString();
        minRow = qMin(minRow, ix.row()); maxRow = qMax(maxRow, ix.row());
        minCol = qMin(minCol, ix.column()); maxCol = qMax(maxCol, ix.column());
    }
    QStringList out;
    for (int r = minRow; r <= maxRow; ++r) {
        QStringList cols;
        for (int c = minCol; c <= maxCol; ++c)
            cols << grid.value(r).value(c);
        out << cols.join("\t");
    }
    QGuiApplication::clipboard()->setText(out.join("\n"));
    m_status->setText(QString("已复制 %1 个单元格").arg(idxs.size()));
}