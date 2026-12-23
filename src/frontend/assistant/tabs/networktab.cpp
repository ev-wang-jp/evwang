#include "networktab.h"
#include "platform/platforminfo.h"
#include "httpclienttab.h"
#include "diagtab.h"
#include "packettab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QScrollBar>
#include <QProcess>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QUrl>
#include <QUrlQuery>
#include <QTcpSocket>
#include <QElapsedTimer>
#include <QHostInfo>
#include <QFormLayout>
#include <QSplitter>
#include <QTimer>
#include <QCheckBox>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>
#include <QDesktopServices>
#include <QCoreApplication>
#include <QRegularExpression>
#include <QSet>
#include <QDateTime>
#include <QDialog>
#include <QButtonGroup>

NetworkTab::NetworkTab(PlatformInfo *platform, QWidget *parent)
    : QWidget(parent)
    , m_platform(platform)
    , m_networkMgr(new QNetworkAccessManager(this))
    , m_geoMgr(new QNetworkAccessManager(this))
    , m_batchMgr(new QNetworkAccessManager(this))
{
    setupUI();
    connect(m_networkMgr, &QNetworkAccessManager::finished,
            this, &NetworkTab::onApiReplyFinished);
}

NetworkTab::~NetworkTab()
{
    // 终止所有进行中的异步网络请求，避免释放 QNetworkAccessManager 时挂起/断言
    if (m_networkMgr) {
        m_networkMgr->disconnect();
        const auto replies = m_networkMgr->findChildren<QNetworkReply *>();
        for (QNetworkReply *r : replies) {
            if (r)
                r->abort();
        }
        // 提前显式释放，避免在 QObject 基类析构递归删除 children 时，
        // QNetworkAccessManager 内残留网络线程触发的 abort(exit code 3)
        delete m_networkMgr;
        m_networkMgr = nullptr;
    }
    // 同样处理 IP 分析用的网络管理器
    if (m_geoMgr) {
        m_geoMgr->disconnect();
        const auto replies = m_geoMgr->findChildren<QNetworkReply *>();
        for (QNetworkReply *r : replies) {
            if (r)
                r->abort();
        }
        delete m_geoMgr;
        m_geoMgr = nullptr;
    }
    // 同样处理集成分析用的网络管理器
    if (m_batchMgr) {
        m_batchMgr->disconnect();
        const auto replies = m_batchMgr->findChildren<QNetworkReply *>();
        for (QNetworkReply *r : replies) {
            if (r)
                r->abort();
        }
        delete m_batchMgr;
        m_batchMgr = nullptr;
    }
}

void NetworkTab::setupUI()
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(4, 4, 4, 4);

    // 直接平铺「网络测试」面板，避免再包一层同名 Tab（原先“网络测试”套“网络测试”）
    mainLayout->addWidget(createNetworkTestPanel());
}

// ===================================================================
//  适配器面板
// ===================================================================
QWidget *NetworkTab::createAdapterPanel()
{
    auto *group = new QGroupBox("网络适配器");
    auto *layout = new QVBoxLayout(group);

    m_adapterTable = new QTableWidget(0, 13);
    m_adapterTable->setHorizontalHeaderLabels({
        "名称", "连接名", "类型", "状态", "MAC 地址",
        "IPv4 地址", "子网掩码", "网关", "DNS", "DHCP",
        "MTU", "链接速度", "描述"
    });
    m_adapterTable->horizontalHeader()->setStretchLastSection(true);
    m_adapterTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_adapterTable->horizontalHeader()->setMinimumSectionSize(60);
    m_adapterTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_adapterTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_adapterTable->setAlternatingRowColors(true);
    m_adapterTable->verticalHeader()->setVisible(false);
    m_adapterTable->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);

    m_refreshAdapterBtn = new QPushButton("刷新适配器");
    connect(m_refreshAdapterBtn, &QPushButton::clicked, this, &NetworkTab::refreshAdapters);
    connect(m_adapterTable, &QTableWidget::cellDoubleClicked, this,
            [this](int row, int) { showAdapterDetail(row); });

    layout->addWidget(m_adapterTable);
    layout->addWidget(m_refreshAdapterBtn);
    return group;
}

void NetworkTab::refreshAdapters()
{
    m_adapterTable->setRowCount(0);
    m_adapters = m_platform->getNetworkAdapters();

    for (const auto &ad : m_adapters) {
        int row = m_adapterTable->rowCount();
        m_adapterTable->insertRow(row);

        m_adapterTable->setItem(row, 0, new QTableWidgetItem(ad.name));
        m_adapterTable->setItem(row, 1, new QTableWidgetItem(ad.connectionName));
        m_adapterTable->setItem(row, 2, new QTableWidgetItem(ad.adapterType));

        auto *statusItem = new QTableWidgetItem(ad.isUp ? "UP" : "DOWN");
        statusItem->setForeground(ad.isUp ? QColor(0, 150, 0) : QColor(200, 0, 0));
        m_adapterTable->setItem(row, 3, statusItem);

        m_adapterTable->setItem(row, 4, new QTableWidgetItem(ad.macAddress));
        m_adapterTable->setItem(row, 5, new QTableWidgetItem(ad.ipAddresses.join("; ")));
        m_adapterTable->setItem(row, 6, new QTableWidgetItem(ad.subnetMasks.join("; ")));
        m_adapterTable->setItem(row, 7, new QTableWidgetItem(ad.gateways.join("; ")));
        m_adapterTable->setItem(row, 8, new QTableWidgetItem(ad.dnsServers.join("; ")));
        m_adapterTable->setItem(row, 9, new QTableWidgetItem(ad.dhcpEnabled ? "是" : "否"));
        m_adapterTable->setItem(row, 10, new QTableWidgetItem(QString::number(ad.mtu)));
        m_adapterTable->setItem(row, 11, new QTableWidgetItem(formatSpeed(ad.linkSpeedBps)));
        m_adapterTable->setItem(row, 12, new QTableWidgetItem(ad.description));
    }

    m_adapterTable->resizeColumnsToContents();
}

void NetworkTab::showAdapterDetail(int row)
{
    if (row < 0 || row >= m_adapters.size())
        return;
    const NetworkAdapter &ad = m_adapters.at(row);

    QDialog dlg(this);
    dlg.setWindowTitle("适配器详情 - " + ad.name);
    dlg.setMinimumWidth(460);

    auto *layout = new QVBoxLayout(&dlg);
    auto *form = new QFormLayout();
    const auto add = [&](const QString &key, const QString &value) {
        auto *label = new QLabel(value.isEmpty() ? "(空)" : value);
        label->setWordWrap(true);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addRow(key + ":", label);
    };
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);

    add("名称", ad.name);
    add("描述", ad.description);
    add("连接名", ad.connectionName);
    add("类型", ad.adapterType);
    add("状态", ad.isUp ? "UP（已连接）" : "DOWN（未连接）");
    add("MAC 地址", ad.macAddress);
    add("IP 地址", ad.ipAddresses.join(", "));
    add("子网掩码", ad.subnetMasks.join(", "));
    add("网关", ad.gateways.join(", "));
    add("DNS 服务器", ad.dnsServers.join(", "));
    add("DHCP", ad.dhcpEnabled ? "启用" : "禁用");
    add("MTU", QString::number(ad.mtu));
    add("链接速度", formatSpeed(ad.linkSpeedBps));

    layout->addLayout(form);
    auto *closeBtn = new QPushButton("关闭");
    connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    layout->addWidget(closeBtn, 0, Qt::AlignRight);

    dlg.exec();
}

// ===================================================================
//  网络工具面板 (Ping / 端口 / DNS / 路由 / IP分析 / 端口扫描)
// ===================================================================
QWidget *NetworkTab::createNetworkTestPanel()
{
    auto *group = new QGroupBox("网络工具");
    auto *layout = new QVBoxLayout(group);
    layout->setContentsMargins(2, 2, 2, 2);

    auto *testTabs = new QTabWidget();

    // ---------- DNS 解析 ----------
    auto *dnsTab = new QWidget();
    auto *dnsLayout = new QVBoxLayout(dnsTab);
    dnsLayout->setContentsMargins(8, 8, 8, 8);
    dnsLayout->setSpacing(10);
    auto *dnsRow = new QHBoxLayout();
    m_dnsDomain = new QLineEdit();
    m_dnsDomain->setPlaceholderText("域名，如 baidu.com");
    m_dnsBtn = new QPushButton("解析");
    connect(m_dnsBtn, &QPushButton::clicked, this, &NetworkTab::resolveDns);
    dnsRow->addWidget(m_dnsDomain, 1);
    dnsRow->addWidget(m_dnsBtn);
    m_dnsOutput = new QTextEdit();
    m_dnsOutput->setReadOnly(true);
    m_dnsOutput->setStyleSheet("font-family: Consolas, monospace; font-size: 12px;");
    dnsLayout->addLayout(dnsRow);
    dnsLayout->addWidget(m_dnsOutput);
    testTabs->addTab(dnsTab, "DNS 解析");

    // ---------- 路由追踪 ----------
    auto *traceTab = new QWidget();
    auto *traceLayout = new QVBoxLayout(traceTab);
    traceLayout->setContentsMargins(8, 8, 8, 8);
    traceLayout->setSpacing(10);
    auto *traceRow = new QHBoxLayout();
    m_traceTarget = new QLineEdit();
    m_traceTarget->setPlaceholderText("目标地址 (IP 或域名)");
    m_traceMaxHops = new QSpinBox();
    m_traceMaxHops->setRange(1, 30);
    m_traceMaxHops->setValue(10);
    m_traceMaxHops->setPrefix("最大跳数: ");
    m_traceBtn = new QPushButton("追踪");
    connect(m_traceBtn, &QPushButton::clicked, this, &NetworkTab::startTraceRoute);
    traceRow->addWidget(m_traceTarget, 1);
    traceRow->addWidget(m_traceMaxHops);
    traceRow->addWidget(m_traceBtn);
    m_traceOutput = new QTextEdit();
    m_traceOutput->setReadOnly(true);
    m_traceOutput->setStyleSheet("font-family: Consolas, monospace; font-size: 12px;");
    traceLayout->addLayout(traceRow);
    traceLayout->addWidget(m_traceOutput);
    testTabs->addTab(traceTab, "路由追踪");

    // ---------- IP 分析 ----------
    auto *ipTab = new QWidget();
    auto *ipLayout = new QVBoxLayout(ipTab);
    ipLayout->setContentsMargins(8, 8, 8, 8);
    ipLayout->setSpacing(10);
    auto *ipRow = new QHBoxLayout();
    m_ipInput = new QLineEdit();
    m_ipInput->setPlaceholderText("输入 IP 或域名，查询归属地 / 运营商等信息");
    m_ipBtn = new QPushButton("分析");
    connect(m_ipBtn, &QPushButton::clicked, this, &NetworkTab::analyzeIp);
    connect(m_ipInput, &QLineEdit::returnPressed, this, &NetworkTab::analyzeIp);
    ipRow->addWidget(m_ipInput, 1);
    ipRow->addWidget(m_ipBtn);
    m_ipOutput = new QTextEdit();
    m_ipOutput->setReadOnly(true);
    m_ipOutput->setStyleSheet("font-family: Consolas, monospace; font-size: 12px;");
    ipLayout->addLayout(ipRow);
    ipLayout->addWidget(m_ipOutput);
    testTabs->addTab(ipTab, "IP 分析");

    // ---------- 端口扫描 ----------
    auto *scanTab = new QWidget();
    auto *scanLayout = new QVBoxLayout(scanTab);
    scanLayout->setContentsMargins(8, 8, 8, 8);
    scanLayout->setSpacing(10);

    // 步骤提示条：Ping → 连通性 → 端口扫描 一步完成
    auto *stepLbl = new QLabel("流程：Ping 探测主机 → 逐个测试端口连通 → 汇总开放端口");
    stepLbl->setStyleSheet("color:#7d8794;padding-left:2px;");
    scanLayout->addWidget(stepLbl);

    auto *scanRow = new QHBoxLayout();
    m_scanHost = new QLineEdit();
    m_scanHost->setPlaceholderText("目标 IP，留空默认本机 127.0.0.1（支持逗号分隔多个）");
    m_scanStartPort = new QSpinBox();
    m_scanStartPort->setRange(1, 65535);
    m_scanStartPort->setValue(1);
    m_scanStartPort->setPrefix("起始端口: ");
    m_scanEndPort = new QSpinBox();
    m_scanEndPort->setRange(1, 65535);
    m_scanEndPort->setValue(1024);
    m_scanEndPort->setPrefix("  结束端口: ");
    m_scanBtn = new QPushButton("开始扫描");
    m_scanBtn->setCursor(Qt::PointingHandCursor);
    m_scanBtn->setStyleSheet("padding:6px 18px;background:#2b6cb0;color:#fff;border-radius:6px;");
    connect(m_scanBtn, &QPushButton::clicked, this, &NetworkTab::startPortScan);
    scanRow->addWidget(m_scanHost, 1);
    scanRow->addWidget(m_scanStartPort);
    scanRow->addWidget(m_scanEndPort);
    scanRow->addWidget(m_scanBtn);
    m_scanOutput = new QTextEdit();
    m_scanOutput->setReadOnly(true);
    m_scanOutput->setStyleSheet("font-family: Consolas, monospace; font-size: 12px;");
    scanLayout->addLayout(scanRow);
    scanLayout->addWidget(m_scanOutput, 1);
    testTabs->addTab(scanTab, "端口扫描");

    // ====== 集成分析 ======
    auto *batchTab = new QWidget();
    auto *batchLayout = new QVBoxLayout(batchTab);
    batchLayout->setContentsMargins(4, 4, 4, 4);

    auto *batchOpRow = new QHBoxLayout();
    m_batchCsvBtn = new QPushButton("导入 CSV/文本");
    connect(m_batchCsvBtn, &QPushButton::clicked, this, &NetworkTab::loadBatchCsv);
    m_batchTraceChk = new QCheckBox("追踪路径(较慢)");
    m_batchBtn = new QPushButton("开始分析");
    connect(m_batchBtn, &QPushButton::clicked, this, &NetworkTab::startBatchAnalysis);
    m_batchStatus = new QLabel("就绪");
    batchOpRow->addWidget(m_batchCsvBtn);
    batchOpRow->addWidget(m_batchTraceChk);
    batchOpRow->addWidget(m_batchBtn);
    batchOpRow->addStretch();
    batchOpRow->addWidget(m_batchStatus);

    m_batchInput = new QTextEdit();
    m_batchInput->setPlaceholderText(
        "每行一个 IP（也支持 IPv6）。\n"
        "可点击“导入 CSV/文本”，从文件批量读入 IP。\n"
        "分析每个 IP 的：地理位置、通断(Ping)、DNS、路由路径。\n"
        "完成后会在程序同目录生成 HTML 报告并自动打开。");
    batchLayout->addLayout(batchOpRow);
    batchLayout->addWidget(m_batchInput, 1);

    testTabs->addTab(batchTab, "集成分析");

    layout->addWidget(testTabs);
    return group;
}

// ===================================================================
//  API 测试面板 (对标 Postman)
// ===================================================================
QWidget *NetworkTab::createApiTestPanel()
{
    auto *group = new QGroupBox("API 测试");
    auto *layout = new QHBoxLayout(group);

    // ========== 左侧：请求 ==========
    auto *reqWidget = new QWidget();
    auto *reqLayout = new QVBoxLayout(reqWidget);
    reqLayout->setContentsMargins(0, 0, 6, 0);

    // ── URL 栏：Method 下拉 + URL 输入 + Send 按钮 ──
    auto *urlRow = new QHBoxLayout();

    m_apiMethod = new QComboBox();
    m_apiMethod->addItems({"GET", "POST", "PUT", "DELETE", "PATCH", "HEAD", "OPTIONS"});
    m_apiMethod->setFixedWidth(90);
    connect(m_apiMethod, &QComboBox::currentTextChanged, this, [this](const QString &method) {
        static const QMap<QString, QColor> colors = {
            {"GET",     QColor("#22c55e")}, {"POST",   QColor("#f59e0b")},
            {"PUT",     QColor("#3b82f6")}, {"DELETE", QColor("#ef4444")},
            {"PATCH",   QColor("#8b5cf6")}, {"HEAD",   QColor("#6b7280")},
            {"OPTIONS", QColor("#06b6d4")},
        };
        QColor c = colors.value(method, QColor("#6b7280"));
        m_apiMethod->setStyleSheet(
            QString("QComboBox { font-weight: bold; color: %1; }").arg(c.name()));
    });

    m_apiUrl = new QLineEdit();
    m_apiUrl->setPlaceholderText("https://api.example.com/endpoint");

    m_apiSendBtn = new QPushButton("  Send  ");
    m_apiSendBtn->setStyleSheet(
        "QPushButton { background:#2563eb; color:#ffffff; font-weight:bold; "
        "padding:6px 18px; border-radius:4px; }"
        "QPushButton:hover { background:#1d4ed8; }"
        "QPushButton:pressed { background:#1e40af; }"
        "QPushButton:disabled { background:#64748b; }");
    connect(m_apiSendBtn, &QPushButton::clicked, this, &NetworkTab::sendApiRequest);

    urlRow->addWidget(m_apiMethod);
    urlRow->addWidget(m_apiUrl, 1);
    urlRow->addWidget(m_apiSendBtn);

    // ── 请求子 Tab: Params | Headers | Body ──
    m_apiReqTabs = new QTabWidget();

    // -- Params --
    auto *paramsTab = new QWidget();
    auto *paramsInner = new QVBoxLayout(paramsTab);
    paramsInner->setContentsMargins(4, 4, 4, 4);
    m_apiParamsTable = new QTableWidget(0, 2);
    m_apiParamsTable->setHorizontalHeaderLabels({"Key", "Value"});
    m_apiParamsTable->horizontalHeader()->setStretchLastSection(true);
    m_apiParamsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_apiParamsTable->setAlternatingRowColors(true);
    m_apiParamsTable->verticalHeader()->setVisible(false);
    auto *pBtnRow = new QHBoxLayout();
    auto *addParamBtn = new QPushButton("添加");
    auto *delParamBtn = new QPushButton("删除");
    connect(addParamBtn, &QPushButton::clicked, [this]() {
        int r = m_apiParamsTable->rowCount();
        m_apiParamsTable->insertRow(r);
        m_apiParamsTable->setItem(r, 0, new QTableWidgetItem(""));
        m_apiParamsTable->setItem(r, 1, new QTableWidgetItem(""));
    });
    connect(delParamBtn, &QPushButton::clicked, [this]() {
        int r = m_apiParamsTable->currentRow();
        if (r >= 0) m_apiParamsTable->removeRow(r);
    });
    pBtnRow->addWidget(addParamBtn);
    pBtnRow->addWidget(delParamBtn);
    pBtnRow->addStretch();
    paramsInner->addWidget(m_apiParamsTable);
    paramsInner->addLayout(pBtnRow);
    m_apiReqTabs->addTab(paramsTab, "Params");

    // -- Headers --
    auto *headersTab = new QWidget();
    auto *hInner = new QVBoxLayout(headersTab);
    hInner->setContentsMargins(4, 4, 4, 4);
    m_apiHeadersTable = new QTableWidget(1, 2);
    m_apiHeadersTable->setHorizontalHeaderLabels({"Key", "Value"});
    m_apiHeadersTable->horizontalHeader()->setStretchLastSection(true);
    m_apiHeadersTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_apiHeadersTable->setAlternatingRowColors(true);
    m_apiHeadersTable->verticalHeader()->setVisible(false);
    m_apiHeadersTable->setItem(0, 0, new QTableWidgetItem("Content-Type"));
    m_apiHeadersTable->setItem(0, 1, new QTableWidgetItem("application/json"));
    m_apiAddHeaderBtn = new QPushButton("添加");
    m_apiDelHeaderBtn = new QPushButton("删除");
    connect(m_apiAddHeaderBtn, &QPushButton::clicked, [this]() {
        int r = m_apiHeadersTable->rowCount();
        m_apiHeadersTable->insertRow(r);
        m_apiHeadersTable->setItem(r, 0, new QTableWidgetItem(""));
        m_apiHeadersTable->setItem(r, 1, new QTableWidgetItem(""));
    });
    connect(m_apiDelHeaderBtn, &QPushButton::clicked, [this]() {
        int r = m_apiHeadersTable->currentRow();
        if (r >= 0) m_apiHeadersTable->removeRow(r);
    });
    auto *hBtnRow = new QHBoxLayout();
    hBtnRow->addWidget(m_apiAddHeaderBtn);
    hBtnRow->addWidget(m_apiDelHeaderBtn);
    hBtnRow->addStretch();
    hInner->addWidget(m_apiHeadersTable);
    hInner->addLayout(hBtnRow);
    m_apiReqTabs->addTab(headersTab, "Headers");

    // -- Body --
    auto *bodyTab = new QWidget();
    auto *bInner = new QVBoxLayout(bodyTab);
    bInner->setContentsMargins(4, 4, 4, 4);

    auto *bodyTypeRow = new QHBoxLayout();
    m_apiBodyNone    = new QRadioButton("none");
    m_apiBodyJson    = new QRadioButton("JSON");
    m_apiBodyForm    = new QRadioButton("form-data");
    m_apiBodyUrlEncoded = new QRadioButton("x-www-form-urlencoded");
    m_apiBodyJson->setChecked(true);

    // 用 QButtonGroup 让 Body 类型互斥，选 none 时禁用编辑区
    auto *bodyGroup = new QButtonGroup(this);
    bodyGroup->addButton(m_apiBodyNone);
    bodyGroup->addButton(m_apiBodyJson);
    bodyGroup->addButton(m_apiBodyForm);
    bodyGroup->addButton(m_apiBodyUrlEncoded);
    connect(bodyGroup, &QButtonGroup::idClicked, this, [this](int id) {
        m_apiBody->setEnabled(id != 0);
    });

    bodyTypeRow->addWidget(m_apiBodyNone);
    bodyTypeRow->addWidget(m_apiBodyJson);
    bodyTypeRow->addWidget(m_apiBodyForm);
    bodyTypeRow->addWidget(m_apiBodyUrlEncoded);
    bodyTypeRow->addStretch();

    m_apiBeautifyBtn = new QPushButton("格式化 JSON");
    connect(m_apiBeautifyBtn, &QPushButton::clicked, [this]() {
        QJsonDocument doc = QJsonDocument::fromJson(m_apiBody->toPlainText().toUtf8());
        if (!doc.isNull())
            m_apiBody->setPlainText(QString::fromUtf8(doc.toJson(QJsonDocument::Indented)));
    });

    auto *bodyTopRow = new QHBoxLayout();
    bodyTopRow->addLayout(bodyTypeRow);
    bodyTopRow->addWidget(m_apiBeautifyBtn);

    m_apiBody = new QTextEdit();
    m_apiBody->setPlaceholderText("{\n  \"key\": \"value\"\n}");
    m_apiBody->setFont(QFont("Consolas", 11));

    bInner->addLayout(bodyTopRow);
    bInner->addWidget(m_apiBody);
    m_apiReqTabs->addTab(bodyTab, "Body");

    reqLayout->addLayout(urlRow);
    reqLayout->addWidget(m_apiReqTabs);

    // ========== 右侧：响应 ==========
    auto *respWidget = new QWidget();
    auto *respLayout = new QVBoxLayout(respWidget);
    respLayout->setContentsMargins(6, 0, 0, 0);

    auto *statusRow = new QHBoxLayout();
    m_apiStatusLabel  = new QLabel("");
    m_apiTimeLabel    = new QLabel("");
    m_apiRespSizeLabel = new QLabel("");
    statusRow->addWidget(m_apiStatusLabel);
    statusRow->addWidget(m_apiTimeLabel);
    statusRow->addWidget(m_apiRespSizeLabel);
    statusRow->addStretch();

    auto *respTabs = new QTabWidget();

    m_apiResponse = new QTextEdit();
    m_apiResponse->setReadOnly(true);
    m_apiResponse->setFont(QFont("Consolas", 11));
    respTabs->addTab(m_apiResponse, "Body");

    m_apiRespHeadersTable = new QTableWidget(0, 2);
    m_apiRespHeadersTable->setHorizontalHeaderLabels({"Key", "Value"});
    m_apiRespHeadersTable->horizontalHeader()->setStretchLastSection(true);
    m_apiRespHeadersTable->setAlternatingRowColors(true);
    m_apiRespHeadersTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_apiRespHeadersTable->verticalHeader()->setVisible(false);
    respTabs->addTab(m_apiRespHeadersTable, "Headers");

    respLayout->addLayout(statusRow);
    respLayout->addWidget(respTabs);

    auto *hsplitter = new QSplitter(Qt::Horizontal);
    hsplitter->addWidget(reqWidget);
    hsplitter->addWidget(respWidget);
    hsplitter->setSizes({400, 400});

    layout->addWidget(hsplitter);
    return group;
}

// ===================================================================
//  Ping 测试
// ===================================================================
void NetworkTab::startPing()
{
    QString target = m_pingTarget->text().trimmed();
    if (target.isEmpty()) { m_pingOutput->setText("请输入目标地址"); return; }

    m_pingBtn->setEnabled(false);
    m_pingOutput->clear();
    m_pingOutput->append(QString("正在 Ping %1 ...\n").arg(target));

    int count = m_pingCount->value();
    int size = m_pingSize->value();
    auto *process = new QProcess(this);

#ifdef Q_OS_WIN
    process->start("ping", {"-n", QString::number(count), "-l", QString::number(size), target});
#else
    process->start("ping", {"-c", QString::number(count), "-s", QString::number(size), target});
#endif

    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, process](int, QProcess::ExitStatus) {
        QString output = QString::fromLocal8Bit(process->readAllStandardOutput());
        m_pingOutput->append(output);
        m_pingBtn->setEnabled(true);
        process->deleteLater();
    });
}

// ===================================================================
//  端口连通性测试
// ===================================================================
void NetworkTab::testPort()
{
    QString host = m_portHost->text().trimmed();
    int port = m_portNumber->value();
    if (host.isEmpty()) { m_portOutput->setText("请输入主机地址"); return; }

    m_portBtn->setEnabled(false);
    m_portOutput->clear();
    m_portOutput->append(QString("正在测试 %1:%2 ...\n").arg(host).arg(port));

    auto *socket = new QTcpSocket(this);
    auto *timeoutTimer = new QTimer(this);
    timeoutTimer->setSingleShot(true);

    connect(timeoutTimer, &QTimer::timeout, this, [socket, host, port, this]() {
        m_portOutput->append(QString("✗ %1:%2 连接超时").arg(host).arg(port));
        m_portBtn->setEnabled(true);
        socket->abort();
        socket->deleteLater();
    });

    connect(socket, &QTcpSocket::connected, this, [this, socket, timeoutTimer, host, port]() {
        timeoutTimer->stop();
        m_portOutput->append(QString("✓ 端口 %1:%2 连通！").arg(host).arg(port));
        m_portBtn->setEnabled(true);
        socket->disconnectFromHost();
    });

    connect(socket, &QTcpSocket::errorOccurred, this, [this, socket, timeoutTimer, host, port](QAbstractSocket::SocketError) {
        if (!timeoutTimer->isActive()) return;
        timeoutTimer->stop();
        m_portOutput->append(QString("✗ 端口 %1:%2 不通 — %3")
                             .arg(host).arg(port).arg(socket->errorString()));
        m_portBtn->setEnabled(true);
    });

    socket->connectToHost(host, port);
    timeoutTimer->start(5000);
}

// ===================================================================
//  DNS 解析
// ===================================================================
void NetworkTab::resolveDns()
{
    QString domain = m_dnsDomain->text().trimmed();
    if (domain.isEmpty()) { m_dnsOutput->setText("请输入域名"); return; }

    m_dnsBtn->setEnabled(false);
    m_dnsOutput->clear();
    m_dnsOutput->append(QString("正在解析 %1 ...\n").arg(domain));

    QHostInfo::lookupHost(domain, this, [this, domain](const QHostInfo &info) {
        if (info.error() != QHostInfo::NoError) {
            m_dnsOutput->append(QString("✗ 解析失败: %1").arg(info.errorString()));
        } else {
            m_dnsOutput->append(QString("✓ %1 解析结果 (%2):")
                                .arg(domain).arg(info.addresses().size()));
            for (const auto &addr : info.addresses()) {
                m_dnsOutput->append(QString("  %1").arg(addr.toString()));
            }
        }
        m_dnsBtn->setEnabled(true);
    });
}

// ===================================================================
//  路由追踪 (tracert / traceroute)
// ===================================================================
void NetworkTab::startTraceRoute()
{
    QString target = m_traceTarget->text().trimmed();
    if (target.isEmpty()) { m_traceOutput->setText("请输入目标地址"); return; }

    m_traceBtn->setEnabled(false);
    m_traceOutput->clear();
    m_traceOutput->append(QString("正在追踪到 %1 的路由...\n").arg(target));

    int maxHops = m_traceMaxHops->value();
    auto *process = new QProcess(this);

#ifdef Q_OS_WIN
    process->start("tracert", {"-d", "-h", QString::number(maxHops), target});
#else
    process->start("traceroute", {"-m", QString::number(maxHops), target});
#endif

    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, process](int, QProcess::ExitStatus) {
        QString output = QString::fromLocal8Bit(process->readAllStandardOutput());
        m_traceOutput->append(output);
        m_traceBtn->setEnabled(true);
        process->deleteLater();
    });
}

// ===================================================================
//  IP 分析（归属地 / 运营商，基于 ipwho.is 免费接口）
// ===================================================================
void NetworkTab::analyzeIp()
{
    QString target = m_ipInput->text().trimmed();
    if (target.isEmpty()) { m_ipOutput->setText("请输入 IP 或域名"); return; }

    m_ipBtn->setEnabled(false);
    m_ipOutput->clear();
    m_ipOutput->append(QString("正在查询 %1 ...\n").arg(target));

    // 输入可能是 IP，也可能直接是域名（ipwho.is 对域名支持不稳定）
    QHostAddress addr;
    if (addr.setAddress(target)) {
        queryIpWhoIs(addr.toString());
        return;
    }

    // 域名 → 先按 DNS 解析成 IP，再交给 ipwho.is 查询
    QHostInfo::lookupHost(target, this, [this, target](const QHostInfo &info) {
        if (info.error() != QHostInfo::NoError) {
            m_ipBtn->setEnabled(true);
            m_ipOutput->append(QString("域名 %1 解析失败（%2），请确认域名正确或网络可用。")
                                   .arg(target, info.errorString()));
            return;
        }
        for (const QHostAddress &a : info.addresses()) {
            if (a.protocol() == QAbstractSocket::IPv4Protocol
                || a.protocol() == QAbstractSocket::IPv6Protocol) {
                queryIpWhoIs(a.toString());
                return;
            }
        }
        m_ipBtn->setEnabled(true);
        m_ipOutput->append("未解析到可用的 IP 地址。");
    });
}

void NetworkTab::queryIpWhoIs(const QString &ip)
{
    QNetworkRequest req(QUrl(QString("https://ipwho.is/%1").arg(ip)));
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  "Mozilla/5.0 (compatible; Assistant)");

    QNetworkReply *reply = m_geoMgr->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        m_ipBtn->setEnabled(true);

        const int status =
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();

        if (reply->error() != QNetworkReply::NoError) {
            QString body = QString::fromUtf8(raw).trimmed();
            if (body.length() > 200) body = body.left(200) + "...";
            m_ipOutput->append(QString("查询失败（HTTP %1）：%2%3")
                .arg(status)
                .arg(reply->errorString())
                .arg(body.isEmpty() ? QString() : "\n服务器返回：" + body));
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(raw);
        if (!doc.isObject()) { m_ipOutput->append("返回数据格式错误。"); return; }

        const QJsonObject o = doc.object();
        if (!o.value("success").toBool(false)) {
            const QString msg = o.value("message").toString();
            m_ipOutput->append(msg.isEmpty() ? "查询失败。" : msg);
            return;
        }

        const QJsonObject conn = o.value("connection").toObject();
        QString text;
        text += "IP 地址   : " + o.value("ip").toString() + "\n";
        text += "类型      : " + o.value("type").toString() + "\n";
        text += "国家/地区 : " + o.value("country").toString() + " ("
                + o.value("country_code").toString() + ")\n";
        text += "省份/州   : " + o.value("region").toString() + "\n";
        text += "城市      : " + o.value("city").toString() + "\n";
        text += "经纬度    : " + QString::number(o.value("latitude").toDouble(), 'f', 4)
                + ", " + QString::number(o.value("longitude").toDouble(), 'f', 4) + "\n";
        text += "ISP       : " + conn.value("isp").toString() + "\n";
        text += "组织      : " + conn.value("org").toString() + "\n";
        text += "ASN       : " + QString::number(conn.value("asn").toDouble()) + "\n";
        text += "时区      : " + o.value("timezone").toString() + "\n";
        m_ipOutput->append(text);
    });
}

// ===================================================================
//  端口扫描（并发 TCP 连接探测，识别常见服务）
// ===================================================================
static QString scanServiceName(int port)
{
    switch (port) {
    case 21: return "FTP";          case 22: return "SSH";
    case 23: return "Telnet";       case 25: return "SMTP";
    case 53: return "DNS";          case 80: return "HTTP";
    case 110: return "POP3";        case 143: return "IMAP";
    case 443: return "HTTPS";       case 445: return "SMB";
    case 993: return "IMAPS";       case 995: return "POP3S";
    case 1433: return "MSSQL";      case 1521: return "Oracle";
    case 3306: return "MySQL";      case 3389: return "RDP";
    case 5432: return "PostgreSQL"; case 5900: return "VNC";
    case 6379: return "Redis";      case 8080: return "HTTP-Alt";
    case 8443: return "HTTPS-Alt";  case 8888: return "Web/Http";
    case 9092: return "Kafka";      case 9200: return "Elasticsearch";
    case 11211: return "Memcached"; case 27017: return "MongoDB";
    case 2375: return "Docker";     case 2376: return "Docker-TLS";
    default: return QString();
    }
}

void NetworkTab::startPortScan()
{
    if (m_scanRunning) { stopPortScan(); return; }

    QString host = m_scanHost->text().trimmed();
    if (host.isEmpty())
        host = QStringLiteral("127.0.0.1");
    // 支持逗号分隔多个目标，取第一个为主目标进行扫描
    const QStringList hosts = host.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (hosts.isEmpty())
        host = QStringLiteral("127.0.0.1");
    else
        host = hosts.first().trimmed();

    int start = m_scanStartPort->value();
    int end = m_scanEndPort->value();
    if (end < start) { qSwap(start, end); m_scanStartPort->setValue(start); m_scanEndPort->setValue(end); }

    const qint64 total = qint64(end) - start + 1;
    m_scanQueue.clear();
    m_scanOpenPorts.clear();
    for (int p = start; p <= end; ++p)
        m_scanQueue.append(p);
    m_scanIndex = 0;
    m_scanActiveCount = 0;
    m_scanRunning = true;
    m_scanBtn->setText("停止");

    m_scanOutput->clear();
    // 第 1 步：Ping 探测主机可达性（端口扫描自带 ping，替代独立 Ping 页）
    bool alive = false;
    if (host == QStringLiteral("127.0.0.1") || host == QStringLiteral("localhost")) {
        alive = true;
    } else {
        QProcess pingProc;
        pingProc.start(QStringLiteral("ping"),
                       QStringList() << QStringLiteral("-n") << QStringLiteral("1")
                                     << QStringLiteral("-w") << QStringLiteral("1000") << host);
        if (pingProc.waitForStarted(1200)) {
            pingProc.waitForFinished(4000);
            const QString out = QString::fromLocal8Bit(pingProc.readAllStandardOutput());
            alive = out.toLower().contains(QStringLiteral("ttl"));
        }
    }
    m_scanOutput->append(QStringLiteral("— 第 1 步：Ping %1 ... %2")
                             .arg(host, alive ? QStringLiteral("可达") : QStringLiteral("不可达（继续尝试）")));

    m_scanOutput->append(QStringLiteral("— 第 2 步：扫描 %1 端口 %2 - %3（共 %4 个）...\n")
                             .arg(host).arg(start).arg(end).arg(total));

    launchScanBatch();
}

void NetworkTab::stopPortScan()
{
    m_scanRunning = false;
    for (QTcpSocket *s : m_scanSockets)
        if (s) s->abort();
    for (QTimer *t : m_scanTimers)
        if (t) t->stop();
    m_scanActiveCount = 0;
    m_scanBtn->setText("开始扫描");
    finishScan(true);
}

void NetworkTab::launchScanBatch()
{
    if (!m_scanRunning) return;   // 已停止则不再发起新连接

    const int BATCH = 80;
    const QString host = m_scanHost->text().trimmed();
    while (m_scanActiveCount < BATCH && m_scanIndex < m_scanQueue.size()) {
        const int port = m_scanQueue.at(m_scanIndex++);
        m_scanActiveCount++;

        auto *sock = new QTcpSocket(this);
        auto *timer = new QTimer(this);
        timer->setSingleShot(true);
        // 共享完成标记，防止 connected/error/timeout 被多次触发导致重复计数
        bool *done = new bool(false);

        auto release = [done, sock, timer, this]() {
            if (*done) return;
            *done = true;
            m_scanActiveCount--;
            m_scanSockets.removeOne(sock);
            m_scanTimers.removeOne(timer);
            timer->stop();
            sock->disconnect();
            timer->deleteLater();
            sock->deleteLater();
            delete done;
        };

        connect(sock, &QTcpSocket::connected, this, [this, port, release]() {
            release();
            if (m_scanRunning) {
                m_scanOpenPorts.append(port);
                const QString svc = scanServiceName(port);
                m_scanOutput->append(QString("  [开放] %1%2")
                    .arg(port, 6)
                    .arg(svc.isEmpty() ? "" : "  (" + svc + ")"));
            }
            launchScanBatch();
        });
        connect(sock, &QTcpSocket::errorOccurred,
                this, [release, this](QAbstractSocket::SocketError) { release(); launchScanBatch(); });
        connect(timer, &QTimer::timeout, this, [sock, release, this]() {
            sock->abort();
            release();
            launchScanBatch();
        });

        m_scanSockets.append(sock);
        m_scanTimers.append(timer);
        sock->connectToHost(host, static_cast<quint16>(port));
        timer->start(700);   // 单端口超时
    }

    // 队列耗尽且无活动连接 → 扫描结束
    if (m_scanIndex >= m_scanQueue.size() && m_scanActiveCount == 0)
        finishScan(false);
}

void NetworkTab::finishScan(bool stopped)
{
    if (m_scanRunning) {
        m_scanRunning = false;
        m_scanBtn->setText("开始扫描");
    }
    // 清理可能残留的连接与定时器
    for (QTcpSocket *s : m_scanSockets) { if (s) s->abort(); }
    m_scanSockets.clear();
    for (QTimer *t : m_scanTimers) { if (t) t->stop(); }
    m_scanTimers.clear();
    m_scanActiveCount = 0;

    m_scanOutput->append(stopped ? "\n[已停止]" : "\n[扫描完成]");
    m_scanOutput->append(QString("发现开放端口 %1 个。").arg(m_scanOpenPorts.size()));
    if (!m_scanOpenPorts.isEmpty()) {
        m_scanOutput->append("可能存在风险的常见端口如下（请确认是否为预期服务）:");
        for (int p : m_scanOpenPorts)
            m_scanOutput->append(QString("  - %1  %2").arg(p, 6).arg(scanServiceName(p).isEmpty()
                             ? "未知服务" : scanServiceName(p)));
    } else {
        m_scanOutput->append("未发现明显开放端口。");
    }
}

// ===================================================================
//  API 测试
// ===================================================================
void NetworkTab::sendApiRequest()
{
    QString url = m_apiUrl->text().trimmed();
    if (url.isEmpty()) { m_apiResponse->setText("请输入 API URL"); return; }
    if (!url.startsWith("http://") && !url.startsWith("https://"))
        url = "https://" + url;

    // 拼接 URL 查询参数
    QUrlQuery query;
    for (int r = 0; r < m_apiParamsTable->rowCount(); ++r) {
        auto *k = m_apiParamsTable->item(r, 0);
        auto *v = m_apiParamsTable->item(r, 1);
        if (k && v && !k->text().isEmpty())
            query.addQueryItem(k->text(), v->text());
    }

    QUrl parsed(url);
    if (!query.isEmpty())
        parsed.setQuery(query);

    QNetworkRequest request{parsed};
    QString method = m_apiMethod->currentText();

    // 设置 Headers
    for (int r = 0; r < m_apiHeadersTable->rowCount(); ++r) {
        auto *keyItem = m_apiHeadersTable->item(r, 0);
        auto *valItem = m_apiHeadersTable->item(r, 1);
        if (keyItem && valItem && !keyItem->text().isEmpty()) {
            request.setRawHeader(keyItem->text().toUtf8(), valItem->text().toUtf8());
        }
    }

    // Body 数据 — 根据 Body 类型处理
    QByteArray bodyData;
    if (m_apiBodyNone->isChecked()) {
        bodyData = QByteArray();
    } else {
        if (m_apiBodyJson->isChecked())
            bodyData = m_apiBody->toPlainText().toUtf8();
        else if (m_apiBodyForm->isChecked() || m_apiBodyUrlEncoded->isChecked()) {
            // form-data / x-www-form-urlencoded: 按行解析 key=value
            QStringList lines = m_apiBody->toPlainText().split('\n');
            QUrlQuery formQuery;
            for (auto &line : lines) {
                line = line.trimmed();
                if (line.isEmpty()) continue;
                int eq = line.indexOf('=');
                if (eq > 0)
                    formQuery.addQueryItem(line.left(eq), line.mid(eq + 1));
            }
            bodyData = formQuery.toString(QUrl::FullyEncoded).toUtf8();
            if (m_apiBodyUrlEncoded->isChecked()) {
                if (!request.hasRawHeader("Content-Type"))
                    request.setRawHeader("Content-Type", "application/x-www-form-urlencoded");
            } else {
                if (!request.hasRawHeader("Content-Type"))
                    request.setRawHeader("Content-Type", "multipart/form-data");
            }
        }
    }

    if (method == "GET") {
        m_networkMgr->get(request);
    } else if (method == "HEAD") {
        m_networkMgr->head(request);
    } else if (method == "POST") {
        m_networkMgr->post(request, bodyData.isEmpty() ? QByteArray("{}") : bodyData);
    } else if (method == "PUT") {
        m_networkMgr->put(request, bodyData.isEmpty() ? QByteArray("{}") : bodyData);
    } else if (method == "DELETE") {
        m_networkMgr->deleteResource(request);
    } else if (method == "PATCH" || method == "OPTIONS") {
        m_networkMgr->sendCustomRequest(request, method.toUtf8(),
            bodyData.isEmpty() ? QByteArray("{}") : bodyData);
    }

    m_apiResponse->setText("请求中...");
    m_apiStatusLabel->setText("");
    m_apiTimeLabel->setText("");
    m_apiRespSizeLabel->setText("");
    m_apiTimer.start();
}

void NetworkTab::onApiReplyFinished(QNetworkReply *reply)
{
    int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    qint64 elapsed = m_apiTimer.elapsed();
    QByteArray data = reply->readAll();
    qint64 size = data.size();

    // 状态色块
    QString statusColor, statusText;
    if (statusCode >= 200 && statusCode < 300) {
        statusColor = "#16a34a"; statusText = "OK";
    } else if (statusCode >= 300 && statusCode < 400) {
        statusColor = "#ca8a04"; statusText = "Redirect";
    } else if (statusCode >= 400 && statusCode < 500) {
        statusColor = "#dc2626"; statusText = "Client Error";
    } else if (statusCode >= 500) {
        statusColor = "#991b1b"; statusText = "Server Error";
    } else {
        statusColor = "#6b7280"; statusText = "";
    }
    m_apiStatusLabel->setText(
        QString("%1 %2").arg(statusCode).arg(statusText));
    m_apiStatusLabel->setStyleSheet(
        QString("QLabel { background: %1; color: white; padding: 4px 12px; "
                "border-radius: 4px; font-weight: bold; font-size: 13px; }").arg(statusColor));

    m_apiTimeLabel->setText(QString("⏱ %1 ms").arg(elapsed));
    m_apiRespSizeLabel->setText(QString("📦 %1").arg(formatBytes(size)));

    // 响应 Headers
    m_apiRespHeadersTable->setRowCount(0);
    const auto &headers = reply->rawHeaderPairs();
    for (const auto &pair : headers) {
        int r = m_apiRespHeadersTable->rowCount();
        m_apiRespHeadersTable->insertRow(r);
        m_apiRespHeadersTable->setItem(r, 0, new QTableWidgetItem(QString::fromUtf8(pair.first)));
        m_apiRespHeadersTable->setItem(r, 1, new QTableWidgetItem(QString::fromUtf8(pair.second)));
    }

    // 响应 Body — JSON 自动格式化
    if (reply->error() == QNetworkReply::NoError) {
        QJsonDocument doc = QJsonDocument::fromJson(data);
        if (!doc.isNull())
            m_apiResponse->setText(QString::fromUtf8(doc.toJson(QJsonDocument::Indented)));
        else
            m_apiResponse->setText(QString::fromUtf8(data));
    } else {
        m_apiStatusLabel->setStyleSheet(
            QString("QLabel { background: #dc2626; color: white; padding: 4px 12px; "
                    "border-radius: 4px; font-weight: bold; font-size: 13px; }"));
        m_apiStatusLabel->setText(QString("Error: %1").arg(reply->errorString()));
        m_apiResponse->setText(QString::fromUtf8(data));
    }

    reply->deleteLater();
}

// ===================================================================
//  工具函数
// ===================================================================
QString NetworkTab::formatSpeed(qint64 bps)
{
    if (bps <= 0) return "-";
    if (bps >= 1000000000)
        return QString::asprintf("%.1f Gbps", bps / 1000000000.0);
    if (bps >= 1000000)
        return QString::asprintf("%.1f Mbps", bps / 1000000.0);
    return QString::asprintf("%.1f Kbps", bps / 1000.0);
}

QString NetworkTab::formatBytes(qint64 bytes)
{
    if (bytes >= 1073741824)
        return QString::asprintf("%.2f GB", bytes / 1073741824.0);
    if (bytes >= 1048576)
        return QString::asprintf("%.2f MB", bytes / 1048576.0);
    if (bytes >= 1024)
        return QString::asprintf("%.2f KB", bytes / 1024.0);
    return QString("%1 B").arg(bytes);
}

// ===================================================================
//  集成分析（IP 列表 / CSV → HTML 报告）
// ===================================================================
void NetworkTab::startBatchAnalysis()
{
    if (m_batchRunning) {
        // 再次点击 = 停止并出报告
        m_batchRunning = false;
        m_batchBtn->setText("开始分析");
        if (m_batchGeoReply) { m_batchGeoReply->abort(); m_batchGeoReply = nullptr; }
        if (m_batchPingProc) { m_batchPingProc->kill(); }
        if (m_batchTraceProc) { m_batchTraceProc->kill(); }
        writeBatchReport();
        return;
    }

    // 解析输入：逗号/分号/空白/换行 分隔，只保留合法 IP 并去重
    QStringList ips;
    QSet<QString> seen;
    const QRegularExpression sep("[\\s,;，、]+");
    const QStringList tokens = m_batchInput->toPlainText().split(sep, Qt::SkipEmptyParts);
    for (const QString &raw : tokens) {
        const QString t = raw.trimmed();
        QHostAddress a;
        if (a.setAddress(t) && !seen.contains(t)) {
            seen.insert(t);
            ips.append(t);
        }
    }
    if (ips.isEmpty()) {
        m_batchStatus->setText("未找到有效 IP");
        return;
    }

    m_batchQueue = ips;
    m_batchIndex = 0;
    m_batchRunning = true;
    m_batchHtml.clear();
    m_batchBtn->setText("停止");
    m_batchStatus->setText(QString("共 %1 个 IP，开始分析...").arg(ips.size()));
    processNextBatchIp();
}

void NetworkTab::loadBatchCsv()
{
    const QString path = QFileDialog::getOpenFileName(
        this, "选择 CSV 或文本文件", QString(),
        "文本/CSV (*.csv *.txt);;所有文件 (*)");
    if (path.isEmpty())
        return;

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_batchStatus->setText("打开文件失败");
        return;
    }
    const QString content = QString::fromUtf8(f.readAll());
    f.close();

    // 从文件内容中抽取所有合法 IP（忽略注释、字段名等）
    QStringList found;
    QSet<QString> seen;
    const QRegularExpression tokenRe("[A-Za-z0-9:\\.]+");
    QRegularExpressionMatchIterator it = tokenRe.globalMatch(content);
    while (it.hasNext()) {
        const QString token = it.next().captured(0).trimmed();
        QHostAddress a;
        if (a.setAddress(token) && !seen.contains(token)) {
            seen.insert(token);
            found.append(token);
        }
    }

    if (found.isEmpty()) {
        m_batchStatus->setText("文件中未解析到 IP");
        return;
    }

    QString cur = m_batchInput->toPlainText();
    if (!cur.isEmpty() && !cur.endsWith('\n'))
        cur += '\n';
    m_batchInput->setText(cur + found.join('\n'));
    m_batchStatus->setText(QString("已导入 %1 个 IP").arg(found.size()));
}

void NetworkTab::processNextBatchIp()
{
    if (!m_batchRunning) { writeBatchReport(); return; }
    if (m_batchIndex >= m_batchQueue.size()) { writeBatchReport(); return; }

    const QString ip = m_batchQueue.at(m_batchIndex);
    m_batchStatus->setText(QString("[%1/%2] 正在分析 %3 ...")
                           .arg(m_batchIndex + 1).arg(m_batchQueue.size()).arg(ip));

    m_batchGeo.clear(); m_batchDns.clear(); m_batchPing.clear(); m_batchRoute.clear();
    m_batchSubRemaining = 3 + (m_batchTraceChk->isChecked() ? 1 : 0);

    // 1) 地理位置
    QNetworkRequest req(QUrl(QString("https://ipwho.is/%1").arg(ip)));
    req.setHeader(QNetworkRequest::UserAgentHeader, "Mozilla/5.0 (compatible; Assistant)");
    m_batchGeoReply = m_batchMgr->get(req);
    connect(m_batchGeoReply, &QNetworkReply::finished, this, &NetworkTab::onBatchGeoDone);

    // 2) 通断（ping）
    m_batchPingProc = new QProcess(this);
    connect(m_batchPingProc, &QProcess::finished, this,
            [this]() { onBatchPingDone(); });
    m_batchPingProc->start("ping", QStringList() << "-n" << "2" << "-w" << "1500" << ip);

    // 3) DNS（反向解析）
    QHostInfo::lookupHost(ip, this, [this, ip](const QHostInfo &info) {
        if (!m_batchRunning) return;
        QString rev = (info.error() == QHostInfo::NoError) ? info.hostName() : QString();
        if (rev == ip) rev.clear();
        m_batchDns = rev.isEmpty() ? "无反向记录" : rev;
        if (--m_batchSubRemaining <= 0)
            finalizeBatchRow();
    });

    // 4) 路径（tracert，可选，较慢）
    if (m_batchTraceChk->isChecked()) {
        m_batchTraceProc = new QProcess(this);
        connect(m_batchTraceProc, &QProcess::finished, this,
                [this]() { onBatchTraceDone(); });
        m_batchTraceProc->start("tracert",
            QStringList() << "-d" << "-h" << "10" << "-w" << "1000" << ip);
    }
}

void NetworkTab::onBatchGeoDone()
{
    QNetworkReply *r = m_batchGeoReply;
    m_batchGeoReply = nullptr;
    if (r) {
        r->deleteLater();
        const QByteArray raw = r->readAll();
        if (r->error() == QNetworkReply::NoError) {
            const QJsonObject o = QJsonDocument::fromJson(raw).object();
            if (o.value("success").toBool(false)) {
                QStringList parts;
                parts << o.value("country").toString()
                      << o.value("region").toString()
                      << o.value("city").toString();
                parts.removeAll(QString());
                QString str = parts.join(" ");
                const QString isp = o.value("connection").toObject().value("isp").toString();
                if (!isp.isEmpty())
                    str += " / " + isp;
                m_batchGeo = str.isEmpty() ? "未知" : str;
            } else {
                m_batchGeo = "接口无数据";
            }
        } else {
            m_batchGeo = "查询失败";
        }
    }
    if (m_batchRunning && --m_batchSubRemaining <= 0)
        finalizeBatchRow();
}

void NetworkTab::onBatchPingDone()
{
    QProcess *p = m_batchPingProc;
    m_batchPingProc = nullptr;
    if (p) {
        const QString out = QString::fromLocal8Bit(
            p->readAllStandardOutput() + p->readAllStandardError());
        p->deleteLater();

        int recv = -1, avgMs = -1;
        QRegularExpression rr("(?:已接收|Received)\\s*=\\s*(\\d+)");
        QRegularExpression ra("(?:平均|Average)\\s*=\\s*(\\d+)");
        auto m = rr.match(out);      if (m.hasMatch()) recv = m.captured(1).toInt();
        m = ra.match(out);      if (m.hasMatch()) avgMs = m.captured(1).toInt();

        if (recv > 0)
            m_batchPing = avgMs >= 0 ? QString("可达 (~%1ms)").arg(avgMs) : "可达";
        else
            m_batchPing = "不可达/超时";
    }
    if (m_batchRunning && --m_batchSubRemaining <= 0)
        finalizeBatchRow();
}

void NetworkTab::onBatchTraceDone()
{
    QProcess *p = m_batchTraceProc;
    m_batchTraceProc = nullptr;
    if (p) {
        const QString out = QString::fromLocal8Bit(
            p->readAllStandardOutput() + p->readAllStandardError());
        p->deleteLater();

        int hops = 0;
        const QStringList lines = out.split('\n');
        for (const QString &line : lines) {
            const QString t = line.trimmed();
            if (t.isEmpty()) continue;
            if (t.contains('[') && t.contains(']'))
                ++hops;
        }
        m_batchRoute = (hops > 0) ? QString("经 %1 跳").arg(hops) : "路径不通";
    }
    if (m_batchRunning && --m_batchSubRemaining <= 0)
        finalizeBatchRow();
}

void NetworkTab::finalizeBatchRow()
{
    const QString ip  = m_batchQueue.at(m_batchIndex);
    m_batchHtml += QString("<tr><td>%1</td><td>%2</td><td>%3</td><td>%4</td><td>%5</td></tr>\n")
        .arg(ip.toHtmlEscaped(), m_batchGeo.toHtmlEscaped(), m_batchPing.toHtmlEscaped(),
             m_batchDns.toHtmlEscaped(), m_batchRoute.toHtmlEscaped());
    ++m_batchIndex;
    m_batchStatus->setText(QString("[%1/%2] 完成 %3")
                           .arg(m_batchIndex).arg(m_batchQueue.size()).arg(ip));
    processNextBatchIp();
}

void NetworkTab::writeBatchReport()
{
    m_batchRunning = false;
    m_batchBtn->setText("开始分析");

    QString html;
    html += "<!DOCTYPE html><html lang=\"zh\"><head><meta charset=\"utf-8\">";
    html += "<title>IP 集成分析报告</title><style>"
            "body{font-family:'Segoe UI','Microsoft YaHei',sans-serif;"
            "background:#fff;color:#000;margin:20px;}"
            "h1{font-size:22px;border-bottom:2px solid #333;padding-bottom:8px;}"
            "p.meta{color:#000000;font-size:13px;}"
            "table{border-collapse:collapse;width:100%;margin-top:14px;}"
            "th,td{border:1px solid #bbb;padding:6px 10px;text-align:left;font-size:13px;}"
            "th{background:#eee;font-weight:600;}"
            "tr:nth-child(even){background:#fafafa;}"
            "</style></head><body>";
    html += "<h1>IP 集成分析报告</h1>";
    html += QString("<p class=\"meta\">分析时间：%1　共 %2 个 IP　完成 %3 个</p>")
        .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"))
        .arg(m_batchQueue.size()).arg(m_batchIndex);
    html += "<table><tr><th>IP</th><th>地理位置</th><th>通断</th><th>DNS</th><th>路径</th></tr>";
    html += m_batchHtml;
    html += "</table>";
    html += "</body></html>";

    const QString path = QCoreApplication::applicationDirPath() + "/集成分析报告.html";
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        f.write(html.toUtf8());   // UTF-8 写入，报告 <meta charset="utf-8"> 可正确显示中文
        f.close();
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        m_batchStatus->setText("报告已生成：" + path);
    } else {
        m_batchStatus->setText("报告写入失败：" + path);
    }
}