#ifndef SYSREPORTTAB_H
#define SYSREPORTTAB_H

#include <QWidget>

class PlatformInfo;
class QPushButton;
class QPlainTextEdit;

// 系统信息汇总 / 一键导出
class SysReportTab : public QWidget
{
    Q_OBJECT
public:
    explicit SysReportTab(PlatformInfo *platform, QWidget *parent = nullptr);
    void refreshReport();
private slots:
    void copyReport();
    void saveReport();
private:
    void refreshSummary();

    PlatformInfo *m_platform;
    QPlainTextEdit *m_view;
    QPushButton *m_refreshBtn, *m_copyBtn, *m_saveBtn;
    QString m_report;
};

#endif // SYSREPORTTAB_H