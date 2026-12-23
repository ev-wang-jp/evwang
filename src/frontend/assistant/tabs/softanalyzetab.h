#ifndef SOFTANALYZETAB_H
#define SOFTANALYZETAB_H

#include <QWidget>
#include <QLabel>
#include <QTextEdit>
#include <QProgressBar>
#include <QStringList>
#include <QByteArray>

#include "pegraph.h"

class QStackedWidget;
class QTabWidget;
class QListWidget;
class QListWidgetItem;

class SoftAnalyzeTab : public QWidget
{
    Q_OBJECT

public:
    explicit SoftAnalyzeTab(QWidget *parent = nullptr);
    ~SoftAnalyzeTab() override;

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private slots:
    void onFileItemClicked(QListWidgetItem *item);

private:
    enum Category { CatSource, CatBinary, CatResource };

    void analyzeFile(const QString &path);
    QString analyzePE(const QString &path);
    QString analyzeGeneric(const QString &path, const QByteArray &head);
    void showResultPage(bool isPE);
    void showFileListPage();
    void scanFolder(const QString &root);
    Category classifyFile(const QString &path);

    QStackedWidget *m_stack;
    QLabel *m_dropArea;
    QListWidget *m_fileList;
    QTabWidget *m_tabs;
    QWidget *m_exportBar;
    QTextEdit *m_output;
    ControlFlowWidget *m_cfg;
    QProgressBar *m_progress;
    QStringList m_allFiles;
};

#endif // SOFTANALYZETAB_H