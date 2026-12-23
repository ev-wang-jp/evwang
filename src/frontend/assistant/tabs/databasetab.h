#ifndef DATABASETAB_H
#define DATABASETAB_H

#include <QWidget>

class QComboBox;
class QLineEdit;
class QPushButton;
class QLabel;
class QTreeWidget;
class QTreeWidgetItem;
class QTableView;
class QPlainTextEdit;
class QSqlDatabase;
class QSqlQueryModel;

// 通用数据库查看器：SQLite / MySQL / PostgreSQL / ODBC / Oracle
class DatabaseTab : public QWidget
{
    Q_OBJECT
public:
    explicit DatabaseTab(QWidget *parent = nullptr);
    ~DatabaseTab() override;

private slots:
    void onDriverChanged();
    void browseSqlite();
    void connectDb();
    void disconnectDb();
    void refreshTree();
    void onTableDoubleClicked(QTreeWidgetItem *item, int column);
    void runSql();
    void showSchema();
    void exportCsv();
    void copySelection();
    void onTreeSelectionChanged();

private:
    void populateDrivers();
    QString quoteId(const QString &id) const;

    // 连接配置区
    QComboBox *m_driver = nullptr;
    QLineEdit *m_sqlitePath = nullptr;
    QPushButton *m_browse = nullptr;
    QLineEdit *m_host = nullptr;
    QLineEdit *m_port = nullptr;
    QLineEdit *m_user = nullptr;
    QLineEdit *m_pass = nullptr;
    QLineEdit *m_dbName = nullptr;
    QPushButton *m_connect = nullptr;
    QPushButton *m_disconnect = nullptr;
    QLabel *m_status = nullptr;

    // 会话区
    QTreeWidget *m_tree = nullptr;
    QPlainTextEdit *m_sql = nullptr;
    QPushButton *m_run = nullptr;
    QTableView *m_result = nullptr;
    QPushButton *m_schema = nullptr;
    QPushButton *m_exportCsv = nullptr;
    QPushButton *m_copySel = nullptr;

    QSqlDatabase *m_db = nullptr;
    QSqlQueryModel *m_model = nullptr;
};

#endif