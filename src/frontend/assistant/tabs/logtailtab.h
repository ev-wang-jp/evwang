#ifndef LOGTAILTAB_H
#define LOGTAILTAB_H

#include <QWidget>
#include <QFile>

class QPlainTextEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QCheckBox;
class QTimer;

// 大日志 Tail 查看器：按块流式读取 GB 级日志、关键字过滤高亮、tail -f 跟随
class LogTailTab : public QWidget
{
    Q_OBJECT
public:
    explicit LogTailTab(QWidget *parent = nullptr);
    ~LogTailTab() override;
private slots:
    void browse();
    void reload();
    void tick();
private:
    void switchWatch(bool on);
    void appendLine(const QString &line);
    void readChunk();

    QLineEdit *m_path = nullptr;
    QLineEdit *m_filter = nullptr;
    QPlainTextEdit *m_out = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_browseBtn = nullptr;
    QPushButton *m_reloadBtn = nullptr;
    QPushButton *m_tailBtn = nullptr;
    QCheckBox *m_highlight = nullptr;

    QFile m_file;
    qint64 m_pos = 0;
    bool m_watching = false;
    QTimer *m_timer = nullptr;
    QByteArray m_chunk;
};

#endif