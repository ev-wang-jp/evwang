#ifndef PROCESSTAB_H
#define PROCESSTAB_H

#include <QWidget>
#include <QTableWidget>
#include <QLabel>
#include <QPushButton>
#include <QTimer>

class PlatformInfo;

class ProcessTab : public QWidget
{
    Q_OBJECT

public:
    explicit ProcessTab(PlatformInfo *platform, QWidget *parent = nullptr);
    ~ProcessTab() override;

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private slots:
    void refreshProcessList();
    void onProcessClicked(int row, int col);
    void onProcessDoubleClicked(int row, int col);
    void refreshCpuTop();
    void exportTable();

private:
    void setupUI();
    void showProcessDialog(int pid, const QString &procName);

    PlatformInfo *m_platform;

    QTableWidget *m_processTable;
    QPushButton *m_refreshBtn;
    QPushButton *m_exportBtn;
    QLabel *m_statusLabel;

    // CPU 占用 TOP10
    QTableWidget *m_cpuTopTable;
    QLabel *m_cpuTitle;
    QTimer *m_cpuTimer;
};

#endif // PROCESSTAB_H