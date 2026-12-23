#ifndef CLEANTAB_H
#define CLEANTAB_H

#include <QWidget>
#include <QList>

class QTableWidget;
class QLabel;
class QComboBox;
class QCheckBox;

struct CleanItem {
    QString path;
    qint64 size = 0;
    QString kind;
};

// 系统清理：扫描常见临时 / 缓存目录，统计占用并二次确认后删除
class CleanTab : public QWidget
{
    Q_OBJECT
public:
    explicit CleanTab(QWidget *parent = nullptr);
    ~CleanTab() override;
private slots:
    void scan();
    void cleanSelected();
private:
    QStringList candidateDirs() const;
    qint64 dirSize(QString dir, int &fileCount);
    void addResultRow(const QString &path, qint64 size, const QString &kind, int files);
private:
    QTableWidget *m_table = nullptr;
    QLabel *m_status = nullptr;
    QList<CleanItem> m_items;
};

#endif