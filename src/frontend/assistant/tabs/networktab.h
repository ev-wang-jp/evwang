#ifndef NETWORKTAB_H
#define NETWORKTAB_H

#include <QWidget>
#include <QTableWidget>
#include <QTextEdit>
#include <QLineEdit>
#include <QPushButton>
#include <QComboBox>
#include <QSplitter>
#include <QTabWidget>
#include <QLabel>
#include <QSpinBox>
#include <QRadioButton>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QHostInfo>
#include <QHostAddress>

#include <QtGlobal>
#include <QElapsedTimer>

#include "platform/platforminfo.h"

class QCheckBox;
class QProcess;

class NetworkTab : public QWidget
{
    Q_OBJECT

public:
    explicit NetworkTab(PlatformInfo *platform, QWidget *parent = nullptr);
    ~NetworkTab() override;

private slots:
    // 适配器
    void refreshAdapters();
    void showAdapterDetail(int row);

    // 网络测试
    void startPing();
    void testPort();
    void resolveDns();
    void startTraceRoute();

    // 网络工具 —— IP 分析
    void analyzeIp();
    void queryIpWhoIs(const QString &ip);

    // 端口扫描
    void startPortScan();
    void stopPortScan();
    void launchScanBatch();
    void finishScan(bool stopped = false);

    // 集成分析（IP 列表 / CSV）
    void startBatchAnalysis();
    void loadBatchCsv();
    void processNextBatchIp();
    void onBatchGeoDone();
    void onBatchPingDone();
    void onBatchTraceDone();
    void finalizeBatchRow();
    void writeBatchReport();

    // API 测试
    void sendApiRequest();
    void onApiReplyFinished(QNetworkReply *reply);

private:
    void setupUI();
    QWidget *createAdapterPanel();
    QWidget *createNetworkTestPanel();
    QWidget *createApiTestPanel();

    QString formatSpeed(qint64 bps);
    QString formatBytes(qint64 bytes);

    PlatformInfo *m_platform;

    // ====== 适配器 ======
    QTableWidget *m_adapterTable;
    QPushButton *m_refreshAdapterBtn;
    QList<NetworkAdapter> m_adapters;

    // ====== Ping 测试 ======
    QLineEdit *m_pingTarget;
    QSpinBox *m_pingCount;
    QSpinBox *m_pingSize;
    QPushButton *m_pingBtn;
    QTextEdit *m_pingOutput;

    // ====== 端口测试 ======
    QLineEdit *m_portHost;
    QSpinBox *m_portNumber;
    QPushButton *m_portBtn;
    QTextEdit *m_portOutput;

    // ====== DNS ======
    QLineEdit *m_dnsDomain;
    QPushButton *m_dnsBtn;
    QTextEdit *m_dnsOutput;

    // ====== 路由追踪 ======
    QLineEdit *m_traceTarget;
    QSpinBox *m_traceMaxHops;
    QPushButton *m_traceBtn;
    QTextEdit *m_traceOutput;

    // ====== IP 分析 ======
    QLineEdit *m_ipInput;
    QPushButton *m_ipBtn;
    QTextEdit *m_ipOutput;
    QNetworkAccessManager *m_geoMgr;

    // ====== 端口扫描 ======
    QLineEdit *m_scanHost;
    QSpinBox *m_scanStartPort;
    QSpinBox *m_scanEndPort;
    QPushButton *m_scanBtn;
    QTextEdit *m_scanOutput;
    bool m_scanRunning = false;
    QList<int> m_scanQueue;
    int m_scanIndex = 0;
    int m_scanActiveCount = 0;
    QList<int> m_scanOpenPorts;
    QList<QTcpSocket *> m_scanSockets;
    QList<QTimer *> m_scanTimers;

    // ====== API 测试 ======
    QLineEdit *m_apiUrl;
    QComboBox *m_apiMethod;
    QPushButton *m_apiSendBtn;
    QTabWidget *m_apiReqTabs;
    QTableWidget *m_apiParamsTable;
    QTableWidget *m_apiHeadersTable;
    QPushButton *m_apiAddHeaderBtn;
    QPushButton *m_apiDelHeaderBtn;
    QRadioButton *m_apiBodyNone;
    QRadioButton *m_apiBodyJson;
    QRadioButton *m_apiBodyForm;
    QRadioButton *m_apiBodyUrlEncoded;
    QTextEdit *m_apiBody;
    QPushButton *m_apiBeautifyBtn;
    QLabel *m_apiStatusLabel;
    QLabel *m_apiTimeLabel;
    QLabel *m_apiRespSizeLabel;
    QTableWidget *m_apiRespHeadersTable;
    QTextEdit *m_apiResponse;

    QNetworkAccessManager *m_networkMgr;
    QElapsedTimer m_apiTimer;

    // ====== 集成分析 ======
    QTextEdit *m_batchInput;
    QCheckBox *m_batchTraceChk;
    QPushButton *m_batchBtn;
    QPushButton *m_batchCsvBtn;
    QLabel *m_batchStatus;
    QNetworkAccessManager *m_batchMgr;
    QStringList m_batchQueue;
    int m_batchIndex = 0;
    int m_batchSubRemaining = 0;
    bool m_batchRunning = false;
    QString m_batchHtml;          // 已完成的报告行（HTML 表格行）
    QString m_batchGeo;
    QString m_batchDns;
    QString m_batchPing;
    QString m_batchRoute;
    QNetworkReply *m_batchGeoReply = nullptr;
    QProcess *m_batchPingProc = nullptr;
    QProcess *m_batchTraceProc = nullptr;
};

#endif // NETWORKTAB_H