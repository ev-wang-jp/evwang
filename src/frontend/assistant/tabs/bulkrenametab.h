#ifndef BULKRENAMETAB_H
#define BULKRENAMETAB_H

#include <QWidget>

class QLineEdit;
class QPushButton;
class QListWidget;
class QLabel;

// 文件批量重命名
class BulkRenameTab : public QWidget
{
    Q_OBJECT
public:
    explicit BulkRenameTab(QWidget *parent = nullptr);
private slots:
    void chooseDir();
    void refreshPreview();
    void applyRename();
private:
    QStringList gatherCandidates();
    QString newName(const QString &oldName) const;

    QLineEdit *m_dir = nullptr;
    QPushButton *m_browse = nullptr;
    QPushButton *m_refresh = nullptr;
    QListWidget *m_list = nullptr;

    QLineEdit *m_prefix = nullptr;
    QLineEdit *m_find = nullptr;
    QLineEdit *m_replace = nullptr;
    QLineEdit *m_seq = nullptr;      // 序号格式, 如 {n} 或 {n:03d}
    QLabel *m_preview = nullptr;
    QPushButton *m_apply = nullptr;
    mutable int m_cursor = 0;        // 序号游标(预览/应用共用)
};

#endif // BULKRENAMETAB_H