#include <QTimer>
#include <QGroupBox>
#include "aitab.h"
#include "../common/mdrender.h"
#include "../common/appnetwork.h"
#include "../common/appsettings.h"
#include "../common/authmanager.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QComboBox>
#include <QTextBrowser>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QLabel>
#include <QNetworkReply>
#include <QSslError>
#include <QUrl>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>
#include <QShortcut>
#include <QKeySequence>
#include <QScrollBar>
#include <QPair>
#include <QListWidget>
#include <QSplitter>
#include "lol/lcu_client.h"
#include "lol/lol_services.h"
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QFileDialog>
#include <QTabWidget>
#include <QTreeWidget>
#include <QMessageBox>
#include <QSettings>
#include <QStyle>
#include <QCoreApplication>
#include <QUuid>
#include <QJsonParseError>
#include <QStackedWidget>
#include <QGridLayout>
#include <QFrame>
#include <QScrollArea>
#include <QMap>

// ===================== SSE（Server-Sent Events）解码 =====================
// OpenAI/DeepSeek/豆包 chat 接口以 "data: {...}" + 空行 组织事件
static bool decodeSseLines(QByteArray &buf, QByteArray &eventData,
                           QList<QString> &deltas, bool &done)
{
    while (true) {
        int nl = buf.indexOf('\n');
        if (nl < 0) break;
        QByteArray raw = buf.left(nl);
        buf.remove(0, nl + 1);
        if (raw.endsWith('\r')) raw.chop(1);

        if (raw.isEmpty()) {
            // 空行 => 一个事件结束
            QByteArray data = eventData;
            eventData.clear();
            if (data.startsWith("data:"))
                data = data.mid(5).trimmed();
            if (data.isEmpty()) continue;

            if (data == "[DONE]") { done = true; return true; }
            QJsonObject ev = QJsonDocument::fromJson(data).object();
            QJsonArray choices = ev.value("choices").toArray();
            if (choices.isEmpty()) continue;
            QJsonObject ch = choices.first().toObject();
            QString reason = ch.value("finish_reason").toString();
            if (!reason.isEmpty()) done = true;
            QString delta = ch.value("delta").toObject().value("content").toString();
            if (!delta.isEmpty()) deltas.append(delta);
            continue;
        }
        if (raw.startsWith("data:"))
            eventData.append(raw.mid(5).trimmed());
        // event: / id: / comment 行忽略
    }
    return done;
}

AITab::AITab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *tabs = new QTabWidget();
    tabs->setDocumentMode(true);
    tabs->setStyleSheet(
        "QTabWidget::pane{border:none;background:#0d1117;}"
        "QTabBar::tab{background:#191d23;color:#9aa6b2;padding:8px 16px;min-width:100px;"
        "border:none;font-size:13px;}"
        "QTabBar::tab:selected{color:#fff;font-weight:bold;background:#0d1117;}"
        "QTabBar::tab:hover{color:#dfe6ee;}");

    // ========== 第 0 页：Agent 卡片墙 ==========
    auto *homePage = new QWidget();
    auto *homeLay = new QVBoxLayout(homePage);
    homeLay->setContentsMargins(24, 24, 24, 24);
    homeLay->setSpacing(18);

    auto *header = new QLabel("智能体中心");
    header->setStyleSheet("font-size:22px;font-weight:bold;color:#e6e6e6;");
    homeLay->addWidget(header);

    auto *sub = new QLabel("选择一个智能体开始协作，或使用通用 AI 对话");
    sub->setStyleSheet("color:#8b95a1;font-size:13px;");
    homeLay->addWidget(sub);

    struct AgentDef {
        QString name;
        QString desc;
        QString color;
        QString icon;
        int targetIdx;  // stack 索引
    };

    // stack 索引: 0=卡片墙, 1=通用AI, 2=远程运维, 3=代码分析, 4=黑客, 5=股票, 6=LOL
    QList<AgentDef> agents = {
        {"远程运维",   "SSH 远程执行命令、文件上传下载、多终端会话", "#58a6ff", "🖥️", 2},
        {"代码分析",   "拖入文件或文件夹，自动识别静态/动态分析", "#d2a8ff", "🔍", 3},
        {"黑客",       "端口扫描、SQL注入检测、XSS扫描等安全工具", "#f78166", "🕶️", 4},
        {"股票行情",   "股票列表查询、实时行情数据",               "#f1c40f", "📈", 5},
        {"LOL对局分析","英雄联盟对局数据查询、战绩分析、英雄统计",  "#e94560", "🎮", 6},
    };

    const int cols = 3;

    auto *scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet("QScrollArea{background:transparent;border:none;}"
                          "QScrollBar:vertical{background:#0d1117;width:10px;}"
                          "QScrollBar::handle:vertical{background:#30363d;border-radius:5px;}"
                          "QScrollBar::handle:vertical:hover{background:#484f58;}");

    auto *gridHost = new QWidget();
    auto *grid = new QGridLayout(gridHost);
    grid->setContentsMargins(4, 4, 4, 4);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(14);

    for (int i = 0; i < agents.size(); ++i) {
        const auto &a = agents[i];
        auto *card = new QPushButton();
        card->setCursor(Qt::PointingHandCursor);
        card->setFixedHeight(120);
        card->setFocusPolicy(Qt::NoFocus);
        card->setStyleSheet(
            QString("QPushButton{background:#161b22;border:1px solid #30363d;"
                    "border-radius:10px;text-align:left;}")
            + QString("QPushButton:hover{border:1px solid %1;background:#1c2128;}").arg(a.color));

        auto *cardLay = new QHBoxLayout(card);
        cardLay->setContentsMargins(18, 14, 18, 14);
        cardLay->setSpacing(14);

        auto *iconLbl = new QLabel(a.icon);
        iconLbl->setAlignment(Qt::AlignCenter);
        iconLbl->setFixedSize(54, 54);
        iconLbl->setStyleSheet(
            QString("background:%1;border-radius:12px;font-size:28px;").arg(a.color + "33"));
        cardLay->addWidget(iconLbl);

        auto *txtLay = new QVBoxLayout();
        txtLay->setSpacing(4);
        auto *nameLbl = new QLabel(a.name);
        nameLbl->setStyleSheet("font-size:15px;font-weight:bold;color:#e6e6e6;");
        auto *descLbl = new QLabel(a.desc);
        descLbl->setWordWrap(true);
        descLbl->setStyleSheet("font-size:12px;color:#8b95a1;");
        txtLay->addWidget(nameLbl);
        txtLay->addWidget(descLbl);
        txtLay->addStretch(1);
        cardLay->addLayout(txtLay, 1);

        grid->addWidget(card, i / cols, i % cols);

        int idx = a.targetIdx;
        connect(card, &QPushButton::clicked, this, [this, tabs, idx]() {
            tabs->setCurrentIndex(idx);
        });
    }
    for (int c = 0; c < cols; ++c)
        grid->setColumnStretch(c, 1);
    scroll->setWidget(gridHost);
    homeLay->addWidget(scroll, 1);

    tabs->addTab(homePage, "智能体广场");

    // ========== 第 1 页：通用 AI 对话（原界面，顶部加返回按钮）==========
    auto *aiPage = new QWidget();
    auto *aiOuter = new QVBoxLayout(aiPage);
    aiOuter->setContentsMargins(0, 0, 0, 0);
    aiOuter->setSpacing(0);

    auto *aiTopBar = new QHBoxLayout();
    aiTopBar->setContentsMargins(16, 10, 16, 10);
    auto *backBtn = new QPushButton("← 返回");
    backBtn->setCursor(Qt::PointingHandCursor);
    backBtn->setFocusPolicy(Qt::NoFocus);
    backBtn->setStyleSheet(
        "QPushButton{background:#242a31;color:#cfd6df;border:1px solid #2a333d;"
        "border-radius:6px;padding:5px 14px;font-size:13px;}"
        "QPushButton:hover{background:#2f3946;}");
    auto *aiTitle = new QLabel("通用 AI 对话");
    aiTitle->setStyleSheet("font-size:15px;font-weight:bold;color:#e6e6e6;margin-left:8px;");
    aiTopBar->addWidget(backBtn);
    aiTopBar->addWidget(aiTitle);
    aiTopBar->addStretch(1);
    aiOuter->addLayout(aiTopBar);

    auto *aiBody = new QWidget();
    aiBody->setStyleSheet("background:#0d1117;");
    auto *aiBodyLay = new QVBoxLayout(aiBody);
    aiBodyLay->setContentsMargins(12, 8, 12, 12);
    aiOuter->addWidget(aiBody, 1);

    auto *cfg = new QHBoxLayout();
    cfg->addWidget(new QLabel("AI 模型:"));
    m_model = new QComboBox();
    m_model->setStyleSheet(
        "QComboBox{background:#191d23;color:#cfd6df;border:1px solid #2a3138;"
        "border-radius:5px;padding:4px 8px;font-size:14px;}"
        "QComboBox::drop-down{border:none;width:24px;}"
        "QComboBox QAbstractItemView{background:#191d23;color:#cfd6df;"
        "border:1px solid #2a3138;selection-background-color:#26466e;}");
    const auto presets = AppSettings::instance()->aiPresets();
    for (const auto &p : presets)
        m_model->addItem(p.name);
    cfg->addWidget(m_model);
    cfg->addStretch(1);
    aiBodyLay->addLayout(cfg);

    auto *splitter = new QSplitter(Qt::Horizontal);

    auto *sidePanel = new QWidget();
    auto *sideLay = new QVBoxLayout(sidePanel);
    sideLay->setContentsMargins(0, 0, 0, 0);
    sideLay->setSpacing(6);

    m_newBtn = new QPushButton("＋ 新建会话");
    m_newBtn->setStyleSheet(
        "QPushButton{background:#4a9eff;color:#fff;font-weight:bold;border:none;"
        "border-radius:6px;padding:8px 0;font-size:13px;}"
        "QPushButton:hover{background:#66adff;}"
        "QPushButton:pressed{background:#3d8ae6;}");
    m_newBtn->setCursor(Qt::PointingHandCursor);
    m_newBtn->setFocusPolicy(Qt::NoFocus);
    sideLay->addWidget(m_newBtn);

    m_sessionList = new QListWidget();
    m_sessionList->setStyleSheet(
        "QListWidget{background:#191d23;border:1px solid #2a3138;color:#cfd6df;"
        "font-size:13px;border-radius:6px;}"
        "QListWidget::item{padding:8px 10px;border-radius:5px;margin:1px;}"
        "QListWidget::item:selected{background:#26466e;color:#fff;}");
    sideLay->addWidget(m_sessionList, 1);

    auto *sideBtns = new QHBoxLayout();
    sideBtns->setSpacing(6);
    const char *smallBtn =
        "QPushButton{background:#242a31;color:#cfd6df;border:1px solid #2a3138;"
        "border-radius:6px;padding:6px 0;font-size:13px;}"
        "QPushButton:hover{background:#2f3946;}";
    m_delBtn = new QPushButton("删除");
    m_clearBtn = new QPushButton("清空");
    for (auto *b : {m_delBtn, m_clearBtn}) {
        b->setStyleSheet(smallBtn);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
    }
    sideBtns->addWidget(m_delBtn);
    sideBtns->addWidget(m_clearBtn);
    sideLay->addLayout(sideBtns);

    auto *filePanel = new QWidget();
    auto *fileLay = new QVBoxLayout(filePanel);
    fileLay->setContentsMargins(0, 0, 0, 0);
    fileLay->setSpacing(6);

    auto *dirRow = new QHBoxLayout();
    dirRow->setSpacing(6);
    m_workDir = new QLineEdit();
    m_workDir->setPlaceholderText("定位工作目录…");
    m_workDir->setStyleSheet(
        "QLineEdit{background:#181b20;color:#e6e6e6;border:1px solid #2a3138;"
        "border-radius:5px;padding:5px 8px;font-size:12px;}"
        "QLineEdit:focus{border-color:#4a9eff;}");
    m_browseDirBtn = new QPushButton("…");
    m_browseDirBtn->setFixedWidth(30);
    m_browseDirBtn->setToolTip("打开工作目录");
    m_browseDirBtn->setCursor(Qt::PointingHandCursor);
    m_browseDirBtn->setFocusPolicy(Qt::NoFocus);
    m_browseDirBtn->setStyleSheet(
        "QPushButton{background:#242a31;color:#cfd6df;border:1px solid #2a3138;"
        "border-radius:5px;padding:5px 0;font-size:13px;}"
        "QPushButton:hover{background:#2f3946;}");
    dirRow->addWidget(m_workDir, 1);
    dirRow->addWidget(m_browseDirBtn);
    fileLay->addLayout(dirRow);

    m_fileTree = new QTreeWidget();
    m_fileTree->setHeaderHidden(true);
    m_fileTree->setStyleSheet(
        "QTreeWidget{background:#191d23;border:1px solid #2a3138;color:#cfd6df;"
        "font-size:13px;border-radius:6px;}"
        "QTreeWidget::item{height:22px;padding-left:4px;white-space:nowrap;}"
        "QTreeWidget::item:selected{background:#26466e;color:#fff;}");
    fileLay->addWidget(m_fileTree, 1);

    auto *sideTabs = new QTabWidget();
    sideTabs->setDocumentMode(true);
    sideTabs->setStyleSheet(
        "QTabWidget::pane{border:none;background:transparent;}"
        "QTabBar::tab{background:#191d23;color:#9aa6b2;padding:7px 14px;"
        "border:none;font-size:13px;}"
        "QTabBar::tab:selected{color:#fff;font-weight:bold;}"
        "QTabBar::tab:hover{color:#dfe6ee;}");
    sideTabs->addTab(sidePanel, "会话");
    sideTabs->addTab(filePanel, "文件");
    sideTabs->setFixedWidth(230);
    splitter->addWidget(sideTabs);

    auto *rightPanel = new QWidget();
    auto *rightLay = new QVBoxLayout(rightPanel);
    rightLay->setContentsMargins(0, 0, 0, 0);
    rightLay->setSpacing(8);

    m_chat = new QTextBrowser();
    m_chat->setOpenExternalLinks(true);
    m_chat->setStyleSheet(
        "QTextBrowser{background:#1e1e1e;color:#e6e6e6;"
        "font-family:'Segoe UI','Microsoft YaHei',sans-serif;font-size:14px;"
        "border:1px solid #2a3138;border-radius:8px;}"
        "QTextBrowser a{color:#4a9eff;}");
    rightLay->addWidget(m_chat, 1);

    m_input = new QPlainTextEdit();
    m_input->setPlaceholderText("输入内容，Enter 发送 / Shift+Enter 换行");
    m_input->setMinimumHeight(76);
    m_input->setMaximumHeight(120);
    m_input->setStyleSheet(
        "QPlainTextEdit{background:#181b20;color:#e6e6e6;border:1px solid #2a3138;"
        "border-radius:8px;padding:8px;font-size:14px;}"
        "QPlainTextEdit:focus{border-color:#4a9eff;}");
    rightLay->addWidget(m_input);

    auto *toolBar = new QHBoxLayout();
    toolBar->setSpacing(8);
    m_status = new QLabel("就绪");
    m_status->setWordWrap(true);
    m_status->setStyleSheet(
        "color:#8b95a1;font-size:12px;background:transparent;border:none;");
    toolBar->addWidget(m_status, 1);

    const char *sendStyle =
        "QPushButton{background:#4a9eff;color:#fff;font-weight:bold;border:none;"
        "border-radius:6px;padding:8px 22px;font-size:13px;}"
        "QPushButton:hover{background:#66adff;}"
        "QPushButton:disabled{background:#2a3138;color:#8b95a1;}";
    const char *stopStyle =
        "QPushButton{background:#3a4652;color:#fff;border:none;border-radius:6px;"
        "padding:8px 22px;font-size:13px;}"
        "QPushButton:hover{background:#4a5a68;}"
        "QPushButton:disabled{background:#2a3138;color:#8b95a1;}";
    m_sendBtn = new QPushButton("发送");
    m_sendBtn->setStyleSheet(sendStyle);
    m_sendBtn->setEnabled(false);
    m_sendBtn->setCursor(Qt::PointingHandCursor);
    m_sendBtn->setFocusPolicy(Qt::NoFocus);

    m_stopBtn = new QPushButton("停止");
    m_stopBtn->setStyleSheet(stopStyle);
    m_stopBtn->setEnabled(false);
    m_stopBtn->setCursor(Qt::PointingHandCursor);
    m_stopBtn->setFocusPolicy(Qt::NoFocus);

    toolBar->addWidget(m_stopBtn);
    toolBar->addWidget(m_sendBtn);
    rightLay->addLayout(toolBar);

    splitter->addWidget(rightPanel);
    splitter->setStretchFactor(1, 1);
    aiBodyLay->addWidget(splitter, 1);

    tabs->addTab(aiPage, "通用 AI 对话");

    // ========== 通用 Agent 任务页构建器 ==========
    struct AgentField {
        QString label;
        QString placeholder;      // 文本框 placeholder
        QStringList comboOptions;   // 非空 = 下拉框
    };
    auto makeAgentPage = [&](const QString &title,
                             const QString &systemPrompt,
                             const QList<AgentField> &inputFields,
                             const QList<QPair<QString, QString>> &taskButtons) -> QWidget* {
        auto *page = new QWidget();
        auto *lay = new QVBoxLayout(page);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(0);

        // 顶部栏
        auto *topBar = new QHBoxLayout();
        topBar->setContentsMargins(16, 10, 16, 10);
        auto *btnBack = new QPushButton("← 返回");
        btnBack->setCursor(Qt::PointingHandCursor);
        btnBack->setStyleSheet(
            "QPushButton{background:#242a31;color:#cfd6df;border:1px solid #2a333d;"
            "border-radius:6px;padding:5px 14px;font-size:13px;}"
            "QPushButton:hover{background:#2f3946;}");
        auto *lblTitle = new QLabel(title);
        lblTitle->setStyleSheet("font-size:15px;font-weight:bold;color:#e6e6e6;margin-left:8px;");
        topBar->addWidget(btnBack);
        topBar->addWidget(lblTitle);
        topBar->addStretch(1);
        lay->addLayout(topBar);
        connect(btnBack, &QPushButton::clicked, tabs, [tabs]() { tabs->setCurrentIndex(0); });

        // 输入区 + 任务按钮区
        auto *inputHost = new QWidget();
        inputHost->setStyleSheet("background:#161b22;border-bottom:1px solid #30363d;");
        auto *inputLay = new QVBoxLayout(inputHost);
        inputLay->setContentsMargins(20, 16, 20, 16);
        inputLay->setSpacing(10);

        QMap<QString, std::function<QString()>> fieldGet;
        for (const auto &f : inputFields) {
            auto *row = new QHBoxLayout();
            auto *lbl = new QLabel(f.label + ":");
            lbl->setFixedWidth(100);
            lbl->setStyleSheet("color:#8b95a1;font-size:13px;");
            row->addWidget(lbl);

            if (!f.comboOptions.isEmpty()) {
                auto *combo = new QComboBox();
                combo->addItems(f.comboOptions);
                combo->setStyleSheet(
                    "QComboBox{background:#0d1117;color:#e6edf5;border:1px solid #30363d;"
                    "border-radius:6px;padding:6px 10px;min-width:200px;}");
                row->addWidget(combo, 1);
                fieldGet[f.label] = [combo]() { return combo->currentText(); };
            } else {
                auto *edit = new QLineEdit();
                edit->setPlaceholderText(f.placeholder);
                edit->setStyleSheet(
                    "QLineEdit{background:#0d1117;color:#e6edf5;border:1px solid #30363d;"
                    "border-radius:6px;padding:6px 10px;font-size:13px;}");
                row->addWidget(edit, 1);
                fieldGet[f.label] = [edit]() { return edit->text().trimmed(); };
            }
            inputLay->addLayout(row);
        }

        // 任务按钮
        auto *btnRow = new QHBoxLayout();
        btnRow->setSpacing(8);
        auto *result = new QTextBrowser();
        result->setReadOnly(true);
        result->setStyleSheet(
            "QTextBrowser{background:#0d1117;color:#e6edf5;border:none;"
            "font-family:'Consolas','Courier New';font-size:13px;padding:16px;}");

        auto *status = new QLabel("就绪");
        status->setStyleSheet("color:#8b95a1;font-size:12px;padding:4px 0;");

        for (const auto &tb : taskButtons) {
            auto *btn = new QPushButton(tb.first);
            btn->setCursor(Qt::PointingHandCursor);
            btn->setStyleSheet(
                "QPushButton{background:#21262d;color:#e6edf5;border:1px solid #30363d;"
                "border-radius:6px;padding:8px 16px;font-size:13px;}"
                "QPushButton:hover{background:#30363d;border:1px solid #58a6ff;}");
            btnRow->addWidget(btn);

            connect(btn, &QPushButton::clicked, page, [=]() mutable {
                // 组装用户提示词
                QString userPrompt = tb.second;
                for (const auto &f : inputFields) {
                    userPrompt.replace(QString("{%1}").arg(f.label), fieldGet[f.label]());
                }
                result->clear();
                status->setText("AI 分析中...");

                // 调用后端 AI 接口（SSE 流式）
                auto *settings = AppSettings::instance();
                const QString model = settings->aiModel();
                const QString provider = settings->providerForModel(model);
                if (provider.isEmpty()) {
                    result->setPlainText("错误：未配置 AI 模型，请先在设置中选择模型。");
                    status->setText("错误");
                    return;
                }
                auto *auth = AuthManager::instance();
                const QString server = auth->serverBaseUrl().trimmed();
                const QString token = auth->token();
                if (server.isEmpty() || token.isEmpty()) {
                    result->setPlainText("错误：请先登录并配置服务端。");
                    status->setText("错误");
                    return;
                }

                QJsonObject req;
                req.insert("provider", provider);
                req.insert("model", model);
                req.insert("stream", true);
                QJsonArray msgs;
                QJsonObject sys;
                sys.insert("role", "system");
                sys.insert("content", systemPrompt);
                msgs.append(sys);
                QJsonObject userMsg;
                userMsg.insert("role", "user");
                userMsg.insert("content", userPrompt);
                msgs.append(userMsg);
                req.insert("messages", msgs);
                QByteArray body = QJsonDocument(req).toJson(QJsonDocument::Compact);

                QUrl u(server + "/api/v1/assistant/ai/chat");
                QNetworkRequest request(u);
                request.setRawHeader("Authorization", ("Bearer " + token).toUtf8());
                request.setRawHeader("Content-Type", "application/json");
                request.setRawHeader("Accept", "text/event-stream");
                request.setTransferTimeout(120000);

                auto *reply = AppNetwork::instance()->post(request, body);
                QByteArray buf;
                QString accumulated;
                connect(reply, &QNetworkReply::readyRead, page, [=, &buf, &accumulated]() mutable {
                    buf.append(reply->readAll());
                    // 简单 SSE 解析
                    while (true) {
                        int idx = buf.indexOf("\n\n");
                        if (idx < 0) break;
                        QByteArray chunk = buf.left(idx);
                        buf = buf.mid(idx + 2);
                        QString lines = QString::fromUtf8(chunk);
                        for (const QString &line : lines.split("\n")) {
                            if (line.startsWith("data: ")) {
                                QString data = line.mid(6);
                                if (data == "[DONE]") continue;
                                QJsonParseError pe;
                                QJsonDocument doc = QJsonDocument::fromJson(data.toUtf8(), &pe);
                                if (pe.error == QJsonParseError::NoError) {
                                    QJsonArray choices = doc.object()["choices"].toArray();
                                    if (!choices.isEmpty()) {
                                        QString delta = choices[0].toObject()["delta"].toObject()["content"].toString();
                                        accumulated += delta;
                                        result->setMarkdown(accumulated);
                                    }
                                }
                            }
                        }
                    }
                });
                connect(reply, &QNetworkReply::finished, page, [=, &accumulated]() mutable {
                    status->setText(accumulated.isEmpty() ? "完成（无输出）" : "完成");
                    reply->deleteLater();
                });
                connect(reply, &QNetworkReply::sslErrors, reply, [reply](const QList<QSslError>&) {
                    reply->ignoreSslErrors();
                });
            });
        }
        btnRow->addStretch(1);
        inputLay->addLayout(btnRow);
        inputLay->addWidget(status);
        lay->addWidget(inputHost);

        // 结果区
        lay->addWidget(result, 1);
        return page;
    };

    // ========== 第 2 页：远程运维 Agent ==========
    tabs->addTab(makeAgentPage(
        "远程运维 Agent · SSH 自动执行任务",
        "你是一个专业的远程运维专家。请根据用户提供的服务器信息和任务需求，给出详细的执行步骤、命令和预期结果。"
        "用简体中文回答，使用 Markdown 格式，包含具体的命令、配置文件示例和注意事项。",
        {
            {"服务器IP", "例如 192.168.1.100", {}},
            {"用户名",   "例如 root", {}},
            {"密码",     "SSH 登录密码", {}},
            {"操作系统", "", {
                "Ubuntu 24.04 LTS", "Ubuntu 22.04 LTS", "Ubuntu 20.04 LTS", "Ubuntu 18.04 LTS",
                "Debian 12", "Debian 11", "Debian 10",
                "CentOS 7", "CentOS Stream 8", "CentOS Stream 9",
                "RHEL 9", "RHEL 8",
                "Rocky Linux 9", "Rocky Linux 8",
                "AlmaLinux 9", "AlmaLinux 8",
                "Fedora 40", "Fedora 39",
                "Arch Linux", "openSUSE Leap",
                "Kylin V10（银河麒麟）",
                "Windows Server 2022", "Windows Server 2019", "Windows Server 2016"
            }}
        },
        {
            {"搭建编译环境", "请为以下服务器搭建 C++ 编译环境（gcc、g++、cmake、make）：服务器IP={服务器IP}，用户名={用户名}，操作系统={操作系统}。给出完整的 apt/yum 安装命令和验证步骤。"},
            {"跑测试代码",  "请指导我在以下服务器上克隆并运行测试代码：服务器IP={服务器IP}，用户名={用户名}。给出 git clone、编译、运行的完整命令流程。"},
            {"系统巡检",    "请对以下服务器进行一次完整的系统巡检：服务器IP={服务器IP}。需要检查 CPU、内存、磁盘、网络、进程、日志，并给出优化建议。"},
            {"部署服务",    "请给出在以下服务器上部署一个 Web 服务的完整步骤（Nginx + 后端）：服务器IP={服务器IP}，操作系统={操作系统}。"}
        }
    ), "远程运维");

    // ========== 第 3 页：代码分析 Agent ==========
    tabs->addTab(makeAgentPage(
        "代码分析 Agent · AI 自动代码审查",
        "你是一个资深代码审查专家。请分析用户提供的代码或工程路径，自动识别涉及的编程语言，指出潜在问题、性能瓶颈、安全漏洞，并给出具体的优化建议。"
        "用简体中文回答，使用 Markdown 格式，按严重程度分级（严重/警告/建议）。",
        {
            {"代码路径", "本地文件或工程文件夹路径，例如 D:\\project\\myapp"}
        },
        {
            {"全面审查", "请对以下工程进行全面代码审查：{代码路径}。自动识别各语言文件，指出 bug、安全漏洞、性能问题、代码风格问题，并给出优化后的代码示例。"},
            {"性能优化", "请分析以下工程的性能瓶颈：{代码路径}。给出具体的优化建议和预期提升效果。"},
            {"安全审计", "请对以下工程进行安全审计：{代码路径}。检查注入、越权、敏感信息泄露、硬编码密钥等风险，并给出修复方案。"},
            {"重构建议", "请对以下工程提出重构建议：{代码路径}。如何提高可读性、可维护性和模块化程度？"}
        }
    ), "代码分析");

    // ========== 第 4 页：黑客工具 Agent（自定义页面，扫描模式切换） ==========
    {
        auto *page = new QWidget();
        auto *lay = new QVBoxLayout(page);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(0);

        auto *topBar = new QHBoxLayout();
        topBar->setContentsMargins(16, 10, 16, 10);
        auto *btnBack = new QPushButton("← 返回");
        btnBack->setCursor(Qt::PointingHandCursor);
        btnBack->setStyleSheet(
            "QPushButton{background:#242a31;color:#cfd6df;border:1px solid #2a333d;"
            "border-radius:6px;padding:5px 14px;font-size:13px;}"
            "QPushButton:hover{background:#2f3946;}");
        auto *lblTitle = new QLabel("黑客工具 Agent · 渗透测试助手");
        lblTitle->setStyleSheet("font-size:15px;font-weight:bold;color:#e6e6e6;margin-left:8px;");
        topBar->addWidget(btnBack);
        topBar->addWidget(lblTitle);
        topBar->addStretch(1);
        lay->addLayout(topBar);
        connect(btnBack, &QPushButton::clicked, tabs, [tabs]() { tabs->setCurrentIndex(0); });

        auto *inputHost = new QWidget();
        inputHost->setStyleSheet("background:#161b22;border-bottom:1px solid #30363d;");
        auto *inputLay = new QVBoxLayout(inputHost);
        inputLay->setContentsMargins(20, 12, 20, 12);
        inputLay->setSpacing(8);

        // 扫描模式选择
        auto *modeRow = new QHBoxLayout();
        auto *modeLbl = new QLabel("扫描模式：");
        modeLbl->setStyleSheet("color:#8b95a1;font-size:13px;");
        modeRow->addWidget(modeLbl);
        auto *modeCombo = new QComboBox();
        modeCombo->addItems({"单目标扫描（输入 IP 或域名）", "整网段扫描（输入 CIDR 网段）"});
        modeCombo->setStyleSheet(
            "QComboBox{background:#0d1117;color:#e6edf5;border:1px solid #30363d;"
            "border-radius:6px;padding:6px 10px;min-width:240px;}");
        modeRow->addWidget(modeCombo, 1);
        inputLay->addLayout(modeRow);

        // 单目标输入框
        auto *singleRow = new QHBoxLayout();
        auto *singleLbl = new QLabel("目标：");
        singleLbl->setFixedWidth(60);
        singleLbl->setStyleSheet("color:#8b95a1;font-size:13px;");
        singleRow->addWidget(singleLbl);
        auto *singleEdit = new QLineEdit();
        singleEdit->setPlaceholderText("例如 192.168.1.100 或 example.com");
        singleEdit->setStyleSheet(
            "QLineEdit{background:#0d1117;color:#e6edf5;border:1px solid #30363d;"
            "border-radius:6px;padding:6px 10px;font-size:13px;}");
        singleRow->addWidget(singleEdit, 1);
        auto *singleWidget = new QWidget();
        singleWidget->setLayout(singleRow);
        inputLay->addWidget(singleWidget);

        // 网段输入框（默认隐藏）
        auto *rangeRow = new QHBoxLayout();
        auto *rangeLbl = new QLabel("网段：");
        rangeLbl->setFixedWidth(60);
        rangeLbl->setStyleSheet("color:#8b95a1;font-size:13px;");
        rangeRow->addWidget(rangeLbl);
        auto *rangeEdit = new QLineEdit();
        rangeEdit->setPlaceholderText("例如 192.168.1.0/24 或 10.0.0.0/16");
        rangeEdit->setStyleSheet(
            "QLineEdit{background:#0d1117;color:#e6edf5;border:1px solid #30363d;"
            "border-radius:6px;padding:6px 10px;font-size:13px;}");
        rangeRow->addWidget(rangeEdit, 1);
        auto *rangeWidget = new QWidget();
        rangeWidget->setLayout(rangeRow);
        rangeWidget->setVisible(false);
        inputLay->addWidget(rangeWidget);

        // 模式切换联动
        QObject::connect(modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), page,
            [=](int idx) mutable {
                bool isSingle = (idx == 0);
                singleWidget->setVisible(isSingle);
                rangeWidget->setVisible(!isSingle);
            });

        lay->addWidget(inputHost);

        auto *result = new QTextBrowser();
        result->setReadOnly(true);
        result->setStyleSheet(
            "QTextBrowser{background:#0d1117;color:#e6edf5;border:none;"
            "font-family:'Consolas','Courier New';font-size:13px;padding:16px;}");
        auto *status = new QLabel("就绪");
        status->setStyleSheet("color:#8b95a1;font-size:12px;padding:4px 0;");

        // 获取当前目标文本
        auto getTarget = [=]() -> QString {
            if (modeCombo->currentIndex() == 0) {
                return singleEdit->text().trimmed();
            } else {
                return rangeEdit->text().trimmed();
            }
        };

        // 执行 AI 请求的通用函数
        auto runAi = [=](const QString &taskPrompt) mutable {
            result->clear();
            status->setText("AI 分析中...");
            auto target = getTarget();
            if (target.isEmpty()) {
                result->setPlainText("错误：请先输入目标 IP/域名 或 网段。");
                status->setText("错误");
                return;
            }
            auto *settings = AppSettings::instance();
            const QString model = settings->aiModel();
            const QString provider = settings->providerForModel(model);
            if (provider.isEmpty()) {
                result->setPlainText("错误：未配置 AI 模型，请先在设置中选择模型。");
                status->setText("错误");
                return;
            }
            auto *auth = AuthManager::instance();
            const QString server = auth->serverBaseUrl().trimmed();
            const QString token = auth->token();
            if (server.isEmpty() || token.isEmpty()) {
                result->setPlainText("错误：请先登录并配置服务端。");
                status->setText("错误");
                return;
            }
            QString userPrompt = taskPrompt;
            userPrompt.replace("{目标}", target);
            userPrompt.replace("{网段}", target);

            QJsonObject req;
            req.insert("provider", provider);
            req.insert("model", model);
            req.insert("stream", true);
            QJsonArray msgs;
            QJsonObject sys;
            sys.insert("role", "system");
            sys.insert("content", "你是一个授权渗透测试专家。请在合法授权的前提下，指导用户进行安全测试。用简体中文回答，使用 Markdown 格式，包含具体的工具命令、参数说明和结果解读。");
            msgs.append(sys);
            QJsonObject userMsg;
            userMsg.insert("role", "user");
            userMsg.insert("content", userPrompt);
            msgs.append(userMsg);
            req.insert("messages", msgs);
            QByteArray body = QJsonDocument(req).toJson(QJsonDocument::Compact);

            QNetworkRequest request(QUrl(server + "/api/v1/assistant/ai/chat"));
            request.setRawHeader("Authorization", ("Bearer " + token).toUtf8());
            request.setRawHeader("Content-Type", "application/json");
            request.setRawHeader("Accept", "text/event-stream");
            request.setTransferTimeout(120000);
            auto *reply = AppNetwork::instance()->post(request, body);
            QString accumulated;
            QObject::connect(reply, &QNetworkReply::readyRead, page, [=, &accumulated]() mutable {
                while (reply->canReadLine()) {
                    QByteArray line = reply->readLine();
                    if (!line.startsWith("data:")) continue;
                    QByteArray payload = line.mid(5).trimmed();
                    if (payload == "[DONE]") break;
                    QJsonDocument d = QJsonDocument::fromJson(payload);
                    QString delta = d.object()["choices"].toArray()
                            .first().toObject()["delta"].toObject()["content"].toString();
                    if (!delta.isEmpty()) {
                        accumulated += delta;
                        result->setMarkdown(accumulated);
                    }
                }
            });
            QObject::connect(reply, &QNetworkReply::finished, page, [=, &accumulated]() mutable {
                status->setText(accumulated.isEmpty() ? "完成（无输出）" : "完成");
                reply->deleteLater();
            });
            QObject::connect(reply, &QNetworkReply::sslErrors, reply, [reply](const QList<QSslError>&) {
                reply->ignoreSslErrors();
            });
        };

        // 任务按钮
        auto *btnRow = new QHBoxLayout();
        btnRow->setSpacing(8);
        auto addBtn = [&](const QString &text, const QString &prompt) {
            auto *b = new QPushButton(text);
            b->setCursor(Qt::PointingHandCursor);
            b->setStyleSheet(
                "QPushButton{background:#21262d;color:#e6edf5;border:1px solid #30363d;"
                "border-radius:6px;padding:8px 16px;font-size:13px;}"
                "QPushButton:hover{background:#30363d;border:1px solid #e94560;}");
            QObject::connect(b, &QPushButton::clicked, page, [=]() mutable { runAi(prompt); });
            btnRow->addWidget(b);
        };
        addBtn("端口扫描",   "请指导我对以下目标进行端口扫描：{目标}。使用 nmap，给出常用命令、参数说明和如何解读开放端口结果。");
        addBtn("整网段扫描", "请指导我扫描整个网段：{网段}。给出完整流程：1) 存活主机探测（nmap -sn） 2) 端口扫描（nmap -p- --open） 3) 服务版本识别（nmap -sV） 4) 漏洞脚本扫描（nmap --script=vuln） 5) 结果导出。给出每个阶段的具体命令、预期输出、如何筛选高价值目标。");
        addBtn("Web 漏洞检测", "请指导我对以下 Web 目标进行漏洞检测：{目标}。使用 sqlmap、xsser 等工具，给出完整命令和风险等级评估方法。");
        addBtn("信息收集",   "请指导我对以下目标进行被动信息收集：{目标}。包括子域名、邮箱、IP 段、指纹识别等方法和工具。");
        addBtn("密码爆破",   "请指导我对以下目标的 SSH 服务进行密码强度评估（仅授权测试）：{目标}。使用 hydra，给出安全的测试方法和字典建议。");

        auto *btnContainer = new QWidget();
        btnContainer->setLayout(btnRow);
        btnContainer->setStyleSheet("background:#161b22;padding:8px 20px;border-bottom:1px solid #30363d;");
        lay->addWidget(btnContainer);
        lay->addWidget(result, 1);
        lay->addWidget(status);

        tabs->addTab(page, "黑客工具");
    }

    // ========== 第 5 页：股票行情 Agent ==========
    tabs->addTab(makeAgentPage(
        "股票分析 Agent · 智能投研助手",
        "你是一个专业的股票分析师。请基于用户提供的股票代码和市场信息，给出技术面、基本面分析和投资建议。"
        "用简体中文回答，使用 Markdown 格式，包含风险提示。",
        {
            {"股票代码", "例如 600519 / AAPL / 00700.HK"},
            {"持仓情况", "例如 已持有 100 股，成本价 150 元"}
        },
        {
            {"技术面分析", "请对以下股票进行技术面分析：{股票代码}。结合 K 线、均线、MACD、RSI，给出短期走势预判和买卖建议。当前持仓情况：{持仓情况}。"},
            {"基本面分析", "请对以下股票进行基本面分析：{股票代码}。从营收、利润、PE、PB、行业地位等维度评估投资价值。"},
            {"买入建议",  "请分析是否应该买入以下股票：{股票代码}。给出建仓价位、止损位、目标价和仓位建议。"},
            {"卖出建议",  "请分析是否应该卖出以下股票：{股票代码}。当前持仓：{持仓情况}。给出止盈/止损策略。"}
        }
    ), "股票行情");

    // ========== 第 6 页：LOL 对局分析 Agent（自动抓取当前对局） ==========
    {
        auto *page = new QWidget();
        auto *lay = new QVBoxLayout(page);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(0);

        auto *topBar = new QHBoxLayout();
        topBar->setContentsMargins(16, 10, 16, 10);
        auto *btnBack = new QPushButton("← 返回");
        btnBack->setCursor(Qt::PointingHandCursor);
        btnBack->setStyleSheet(
            "QPushButton{background:#242a31;color:#cfd6df;border:1px solid #2a333d;"
            "border-radius:6px;padding:5px 14px;font-size:13px;}"
            "QPushButton:hover{background:#2f3946;}");
        auto *lblTitle = new QLabel("LOL 对局分析 Agent · 自动抓取当前对局");
        lblTitle->setStyleSheet("font-size:15px;font-weight:bold;color:#e6e6e6;margin-left:8px;");
        topBar->addWidget(btnBack);
        topBar->addWidget(lblTitle);
        topBar->addStretch(1);
        lay->addLayout(topBar);
        connect(btnBack, &QPushButton::clicked, tabs, [tabs]() { tabs->setCurrentIndex(0); });

        auto *inputHost = new QWidget();
        inputHost->setStyleSheet("background:#161b22;border-bottom:1px solid #30363d;");
        auto *inputLay = new QVBoxLayout(inputHost);
        inputLay->setContentsMargins(20, 12, 20, 12);
        inputLay->setSpacing(8);

        auto *connStatus = new QLabel("正在检测客户端...");
        connStatus->setStyleSheet("color:#8b95a1;font-size:13px;");
        inputLay->addWidget(connStatus);

        // 当前对局数据展示（只读）
        auto *gameInfo = new QTextBrowser();
        gameInfo->setReadOnly(true);
        gameInfo->setMaximumHeight(160);
        gameInfo->setStyleSheet(
            "QTextBrowser{background:#0d1117;color:#7ee787;border:1px solid #30363d;"
            "border-radius:6px;font-family:'Consolas';font-size:12px;padding:10px;}");
        inputLay->addWidget(new QLabel("当前对局快照（自动从客户端读取）："));
        inputLay->addWidget(gameInfo);

        auto *result = new QTextBrowser();
        result->setReadOnly(true);
        result->setStyleSheet(
            "QTextBrowser{background:#0d1117;color:#e6edf5;border:none;"
            "font-family:'Consolas','Courier New';font-size:13px;padding:16px;}");
        auto *status = new QLabel("就绪");
        status->setStyleSheet("color:#8b95a1;font-size:12px;padding:4px 0;");

        // 抓取当前对局数据
        auto *client = new LcuClient();
        auto *svc = new lol::LolServices(client);
        QString snapshot;
        bool ok = client->tryConnect();
        if (ok) {
            QList<lol::ChampSelectPlayer> blue, red;
            if (svc->championSelect(blue, red)) {
                snapshot += "【蓝色方】\n";
                for (const auto &p : blue)
                    snapshot += QString("  %1%2  英雄ID:%3  位置:%4\n")
                        .arg(p.summonerName).arg(p.isSelf ? "（我）" : "")
                        .arg(p.championId).arg(p.position);
                snapshot += "【红色方】\n";
                for (const auto &p : red)
                    snapshot += QString("  %1%2  英雄ID:%3  位置:%4\n")
                        .arg(p.summonerName).arg(p.isSelf ? "（我）" : "")
                        .arg(p.championId).arg(p.position);
                int myChamp = 0;
                svc->selectedChampion(myChamp);
                if (myChamp > 0)
                    snapshot += QString("\n我已选英雄ID: %1\n").arg(myChamp);
                connStatus->setText("✓ 已连接客户端，已抓取当前选人数据");
                connStatus->setStyleSheet("color:#3fb950;font-size:13px;");
            } else {
                connStatus->setText("客户端已连接，但当前无选人对局（未在BP界面）");
                connStatus->setStyleSheet("color:#d29922;font-size:13px;");
                snapshot = "（当前未在英雄选择界面，无法获取双方阵容。请进入BP后再分析）";
            }
        } else {
            connStatus->setText("✗ 未检测到英雄联盟客户端（请先启动并登录客户端）");
            connStatus->setStyleSheet("color:#f85149;font-size:13px;");
            snapshot = "（未连接到英雄联盟客户端）";
        }
        gameInfo->setPlainText(snapshot);

        // 任务按钮：把快照拼进提示词，发给 AI
        const QString snapshotCopy = snapshot;
        auto runAi = [result, status, snapshotCopy, page](const QString &taskPrompt) mutable {
            result->clear();
            status->setText("AI 分析中...");
            auto *settings = AppSettings::instance();
            const QString model = settings->aiModel();
            const QString provider = settings->providerForModel(model);
            if (provider.isEmpty()) {
                result->setPlainText("错误：未配置 AI 模型，请先在设置中选择模型。");
                status->setText("错误");
                return;
            }
            auto *auth = AuthManager::instance();
            const QString server = auth->serverBaseUrl().trimmed();
            const QString token = auth->token();
            if (server.isEmpty() || token.isEmpty()) {
                result->setPlainText("错误：请先登录并配置服务端。");
                status->setText("错误");
                return;
            }
            QJsonObject req;
            req.insert("provider", provider);
            req.insert("model", model);
            req.insert("stream", true);
            QJsonArray msgs;
            QJsonObject sys;
            sys.insert("role", "system");
            sys.insert("content", "你是一个职业级英雄联盟教练，拥有多年LPL/LCK执教经验。请基于提供的真实对局选人数据，给出专业、具体、可执行的战术建议。\n\n要求：\n1. 用简体中文回答，使用Markdown格式排版\n2. 分析要具体到英雄名称、技能机制、数值优势，不要泛泛而谈\n3. 出装推荐要分核心装备、鞋子、神话装备、后期备选，说明顺序和理由\n4. 符文要分主系、副系、小符文属性，说明为什么这样选\n5. 对线策略要分几级、前中后期、打野刷新时间点\n6. 团战思路要明确技能释放顺序、目标优先级、站位位置\n7. 语气专业但易懂，像一个真正的教练在指导选手");
            msgs.append(sys);
            QJsonObject userMsg;
            userMsg.insert("role", "user");
            userMsg.insert("content", "【当前对局快照】\n" + snapshotCopy + "\n\n【任务】" + taskPrompt);
            msgs.append(userMsg);
            req.insert("messages", msgs);
            QByteArray body = QJsonDocument(req).toJson(QJsonDocument::Compact);

            QNetworkRequest request(QUrl(server + "/api/v1/assistant/ai/chat"));
            request.setRawHeader("Authorization", ("Bearer " + token).toUtf8());
            request.setRawHeader("Content-Type", "application/json");
            request.setRawHeader("Accept", "text/event-stream");
            request.setTransferTimeout(120000);
            auto *reply = AppNetwork::instance()->post(request, body);
            QString accumulated;
            QObject::connect(reply, &QNetworkReply::readyRead, page, [=, &accumulated]() mutable {
                while (reply->canReadLine()) {
                    QByteArray line = reply->readLine();
                    if (!line.startsWith("data:")) continue;
                    QByteArray payload = line.mid(5).trimmed();
                    if (payload == "[DONE]") break;
                    QJsonDocument d = QJsonDocument::fromJson(payload);
                    QString delta = d.object()["choices"].toArray()
                            .first().toObject()["delta"].toObject()["content"].toString();
                    if (!delta.isEmpty()) {
                        accumulated += delta;
                        result->setMarkdown(accumulated);
                    }
                }
            });
            QObject::connect(reply, &QNetworkReply::finished, page, [=, &accumulated]() mutable {
                status->setText(accumulated.isEmpty() ? "完成（无输出）" : "完成");
                reply->deleteLater();
            });
            QObject::connect(reply, &QNetworkReply::sslErrors, reply, [reply](const QList<QSslError>&) {
                reply->ignoreSslErrors();
            });
        };

        auto *btnRow = new QHBoxLayout();
        btnRow->setSpacing(8);
        auto addBtn = [&](const QString &text, const QString &prompt) {
            auto *b = new QPushButton(text);
            b->setCursor(Qt::PointingHandCursor);
            b->setStyleSheet(
                "QPushButton{background:#21262d;color:#e6edf5;border:1px solid #30363d;"
                "border-radius:6px;padding:8px 16px;font-size:13px;}"
                "QPushButton:hover{background:#30363d;border:1px solid #e94560;}");
            connect(b, &QPushButton::clicked, page, [=]() mutable { runAi(prompt); });
            btnRow->addWidget(b);
        };
        addBtn("分析当前阵容", "基于以上双方阵容，分析各路线的克制关系、优劣势分布，给出本局整体战术思路。");
        addBtn("英雄选择建议", "根据对方已选英雄，为我推荐当前位置最优的英雄（给出2-3个备选），说明克制理由。");
        addBtn("对线策略", "针对我对线的对手英雄，给出对线技巧、补刀节奏、打野刷新时间提醒。");
        addBtn("团战思路", "分析本局团战我应该承担的角色，给出技能释放顺序和站位建议。");
        btnRow->addStretch(1);

        inputLay->addLayout(btnRow);
        inputLay->addWidget(status);
        lay->addWidget(inputHost);
        lay->addWidget(result, 1);

        tabs->addTab(page, "LOL对局");
        delete client;
        delete svc;
    }

    connect(backBtn, &QPushButton::clicked, tabs, [tabs]() { tabs->setCurrentIndex(0); });
    connect(m_model, &QComboBox::currentTextChanged, this, &AITab::onModelChanged);
    connect(m_sendBtn, &QPushButton::clicked, this, &AITab::send);
    connect(m_stopBtn, &QPushButton::clicked, this, &AITab::stop);
    connect(m_newBtn, &QPushButton::clicked, this, &AITab::newSession);
    connect(m_delBtn, &QPushButton::clicked, this, &AITab::deleteSession);
    connect(m_clearBtn, &QPushButton::clicked, this, &AITab::clearSession);
    connect(m_sessionList, &QListWidget::currentItemChanged,
            this, &AITab::onSessionChanged);
    connect(m_browseDirBtn, &QPushButton::clicked, this, &AITab::browseDir);
    connect(m_workDir, &QLineEdit::returnPressed, this, &AITab::openTypedDir);
    connect(m_fileTree, &QTreeWidget::itemDoubleClicked,
            this, &AITab::onFileActivated);
    connect(m_input, &QPlainTextEdit::textChanged, this, [this]() {
        m_sendBtn->setEnabled(!m_running && !m_input->toPlainText().trimmed().isEmpty());
    });
    auto *enter = new QShortcut(QKeySequence(Qt::Key_Return), m_input);
    connect(enter, &QShortcut::activated, this, [this]() {
        if (!m_running) send();
    });

    // 模型已由设置 tab 管理，这里仅展示并同步当前选择
    const int idx = m_model->findText(AppSettings::instance()->aiModel());
    m_model->setCurrentIndex(idx < 0 ? 0 : idx);

    // 文件树图标 + 恢复上次工作目录
    m_dirIcon = style()->standardIcon(QStyle::SP_DirIcon);
    m_fileIcon = style()->standardIcon(QStyle::SP_FileIcon);
    const QString lastDir = QSettings(QStringLiteral("HKEY_CURRENT_USER\\Software\\EvWang"),
                                      QSettings::NativeFormat)
                                .value(QStringLiteral("ai/workingDir")).toString();
    if (!lastDir.isEmpty() && QFileInfo::exists(lastDir))
        loadDir(lastDir);

    loadSessions();
    root->addWidget(tabs);
}

void AITab::onModelChanged()
{
    AppSettings::instance()->setAiModel(m_model->currentText());
}

// ===================== 工作目录 / 文件树 =====================

void AITab::browseDir()
{
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("选择工作目录"), m_workDir->text().trimmed().isEmpty()
            ? QDir::homePath() : m_workDir->text().trimmed());
    if (dir.isEmpty())
        return;
    m_workDir->setText(QDir::cleanPath(dir));
    loadDir(dir);
}

void AITab::openTypedDir()
{
    const QString dir = m_workDir->text().trimmed();
    if (dir.isEmpty())
        return;
    if (!QFileInfo::exists(dir) || !QFileInfo(dir).isDir()) {
        QMessageBox::warning(this, tr("提示"), tr("目录不存在，请重新输入。"));
        return;
    }
    loadDir(QDir::cleanPath(dir));
}

QString AITab::workDirFilePath(const QTreeWidgetItem *item) const
{
    if (!item)
        return QString();
    return item->data(0, Qt::UserRole).toString();
}

void AITab::loadDir(const QString &path)
{
    m_fileTree->clear();
    auto *root = new QTreeWidgetItem(m_fileTree);
    root->setText(0, QDir::toNativeSeparators(QDir::cleanPath(path)));
    root->setData(0, Qt::UserRole, QDir::cleanPath(path));
    root->setIcon(0, m_dirIcon);
    populateDirRec(QDir::cleanPath(path), root, 0);
    root->setExpanded(true);

    QSettings(QStringLiteral("HKEY_CURRENT_USER\\Software\\EvWang"), QSettings::NativeFormat)
        .setValue(QStringLiteral("ai/workingDir"), QDir::cleanPath(path));
}

void AITab::populateDirRec(const QString &path, QTreeWidgetItem *parentItem, int depth)
{
    if (depth > 10)
        return;
    QDir dir(path);
    if (!dir.exists())
        return;
    static const QStringList skipDirs = {
        "node_modules", ".git", ".svn", ".hg", "__pycache__",
        ".idea", ".vscode", "build", "dist", "target", "Debug", "Release"
    };
    const QFileInfoList infos = dir.entryInfoList(
        QDir::NoDotAndDotDot | QDir::Dirs | QDir::Files,
        QDir::DirsFirst | QDir::Name);
    for (const QFileInfo &fi : infos) {
        const QString name = fi.fileName();
        if (fi.isDir() && (name.startsWith('.') || skipDirs.contains(name)))
            continue;
        auto *it = new QTreeWidgetItem(parentItem);
        it->setText(0, name);
        it->setData(0, Qt::UserRole, fi.absoluteFilePath());
        it->setIcon(0, fi.isDir() ? m_dirIcon : m_fileIcon);
        if (fi.isDir())
            populateDirRec(fi.absoluteFilePath(), it, depth + 1);
    }
}

void AITab::onFileActivated(QTreeWidgetItem *item, int column)
{
    Q_UNUSED(column);
    const QString path = workDirFilePath(item);
    if (path.isEmpty())
        return;
    if (QFileInfo(path).isDir())
        return;   // 目录交给树自带展开折叠
    attachFileToChat(path);
}

void AITab::attachFileToChat(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_status->setText(tr("无法读取：%1").arg(QFileInfo(path).fileName()));
        return;
    }
    QByteArray bytes = f.readAll();
    f.close();
    if (bytes.size() > 60000)
        bytes = bytes.left(60000);   // 控制上下文体积

    const QString text = QStringLiteral("（已引用工作区文件：%1）\n```\n%2\n```")
                             .arg(QDir::toNativeSeparators(path),
                                  QString::fromUtf8(bytes));
    appendUser(text);
}

void AITab::appendUser(const QString &text)
{
    Session &s = cur();
    s.history.append({"user", text});
    s.bubbles.append({"user", text});
    s.title = titleOf(s);
    renderAll();
    refreshSessionList();
    saveSessions();
}

void AITab::startAssistant()
{
    m_assistantText.clear();
    Session &s = cur();
    s.bubbles.append({"ai", QString()});
    renderAll();
}

void AITab::appendDelta(const QString &text)
{
    m_assistantText += text;
    Session &s = cur();
    if (!s.bubbles.isEmpty() && s.bubbles.last().first == "ai")
        s.bubbles.last().second += text;
    else
        s.bubbles.append({"ai", text});
    renderAll();
}

void AITab::renderAll()
{
    const Session &s = cur();
    const QString base =
        "font-family:'Segoe UI','Microsoft YaHei',sans-serif;font-size:14px;line-height:1.7;";

    QString body;
    body.reserve(16384);
    for (const auto &b : s.bubbles) {
        if (b.first == "user") {
            // 用户气泡：右侧蓝调卡片
            body += QString(
                "<div style='margin:12px 0 4px 0;'>"
                "<div style='color:#8ab4ff;font-weight:bold;font-size:12px;margin-bottom:4px;'>"
                "用户</div>"
                "<div style='background:#1e2f45;border:1px solid #2c4464;border-radius:12px;"
                "padding:10px 14px;color:#dbe7f5;white-space:pre-wrap;word-wrap:break-word;" + base + "'>"
                "%1</div></div>")
                    .arg(b.second.toHtmlEscaped());
        } else {
            // 智能体气泡：左侧深色卡片
            body += QString(
                "<div style='margin:4px 0 12px 0;'>"
                "<div style='color:#7ee787;font-weight:bold;font-size:12px;margin-bottom:4px;'>"
                "智能体</div>"
                "<div style='background:#1b2128;border:1px solid #2a333d;border-radius:12px;"
                "padding:10px 14px;color:#e6e6e6;word-wrap:break-word;" + base + "'>"
                "%1</div></div>")
                    .arg(MdRender::render(b.second));
        }
    }
    m_chat->setHtml(MdRender::pageHtml(body));
    m_chat->verticalScrollBar()->setValue(m_chat->verticalScrollBar()->maximum());
}

void AITab::send()
{
    QString text = m_input->toPlainText().trimmed();
    if (text.isEmpty() || m_running) return;
    auto *settings = AppSettings::instance();
    const QString model = m_model->currentText().trimmed();
    if (model.isEmpty()) {
        m_status->setText("请选择 AI 模型");
        return;
    }
    const QString provider = settings->providerForModel(model);
    if (provider.isEmpty()) {
        m_status->setText("该模型未绑定供应商");
        return;
    }

    auto *auth = AuthManager::instance();
    const QString server = auth->serverBaseUrl().trimmed();
    const QString token = auth->token();
    if (server.isEmpty()) {
        m_status->setText("请先在“设置”中配置服务端地址");
        return;
    }
    if (token.isEmpty()) {
        m_status->setText("请先登录（需要后端授权令牌）");
        return;
    }
    QUrl u(server + "/api/v1/assistant/ai/chat");
    if (!u.isValid() || u.host().isEmpty()) {
        m_status->setText("服务端地址无效");
        return;
    }

    m_input->clear();
    appendUser(text);

    // 组装 OpenAI 兼容请求体（转发由后端代理完成，本地不再持有/直传第三方 key）
    QJsonObject req;
    req.insert("provider", provider);   // openai / deepseek / doubao
    req.insert("model", model);
    req.insert("stream", true);
    QJsonArray msgs;
    // 注入一个轻量 system 提示
    QJsonObject sys; sys.insert("role", "system");
    sys.insert("content", "你是一个可靠的助手，请用简体中文回答。");
    msgs.append(sys);
    for (const auto &m : cur().history) {
        QJsonObject o; o.insert("role", m.role); o.insert("content", m.content);
        msgs.append(o);
    }
    req.insert("messages", msgs);
    QByteArray body = QJsonDocument(req).toJson(QJsonDocument::Compact);

    startAssistant();
    m_running = true;
    m_sendBtn->setEnabled(false);
    m_stopBtn->setEnabled(true);
    m_status->setText("连接中…");

    m_bodyBuf.clear();
    m_eventData.clear();

    QNetworkRequest request(u);
    request.setRawHeader("Authorization", ("Bearer " + token).toUtf8());
    request.setRawHeader("Content-Type", "application/json");
    request.setRawHeader("Accept", "text/event-stream");
    request.setTransferTimeout(120000);

    // 走全局 QNetworkAccessManager：自动支持系统代理 / TLS / 证书
    m_reply = AppNetwork::instance()->post(request, body);
    connect(m_reply, &QNetworkReply::readyRead, this, &AITab::onReadyData);
    connect(m_reply, &QNetworkReply::finished, this, &AITab::onReplyFinished);
    connect(m_reply, &QNetworkReply::sslErrors, this,
            [this](const QList<QSslError> &) {
        if (m_reply) m_reply->ignoreSslErrors();
    });
}

void AITab::onReadyData()
{
    if (!m_reply) return;
    m_bodyBuf.append(m_reply->readAll());
    QList<QString> deltas;
    bool done = false;
    decodeSseLines(m_bodyBuf, m_eventData, deltas, done);
    for (const QString &d : deltas) appendDelta(d);
    if (done && m_running) {
        m_running = false;
        finishAssistant("完成");
    }
}

// 非流式 / 出错 / 结束均在此统一收尾（residual 数据可能在 finished 前才到）
void AITab::onReplyFinished()
{
    QNetworkReply *reply = m_reply;
    const int httpStatus = reply ? reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() : 0;
    QByteArray errBody;
    if (reply) {
        errBody = reply->readAll();
        m_bodyBuf.append(errBody);
        QList<QString> deltas;
        bool done = false;
        decodeSseLines(m_bodyBuf, m_eventData, deltas, done);
        for (const QString &d : deltas) appendDelta(d);
    }

    QString status = "完成";
    if (m_reply && m_reply->error() != QNetworkReply::NoError) {
        status = QString("请求错误(HTTP %1): ").arg(httpStatus) + m_reply->errorString();
        if (!errBody.isEmpty() && errBody.size() < 4096)
            status += "\n" + QString::fromUtf8(errBody).trimmed();
        // 把详细错误回显到聊天区，便于查看服务端真实原因
        appendDelta("（请求失败）" + status);
        if (!m_assistantText.isEmpty())
            cur().history.append({"assistant", m_assistantText});
        m_assistantText.clear();
    }

    if (m_reply) { m_reply->deleteLater(); m_reply = nullptr; }
    finishAssistant(status);
}

void AITab::finishAssistant(const QString &status)
{
    m_running = false;
    if (!m_assistantText.isEmpty())
        cur().history.append({"assistant", m_assistantText});
    m_status->setText(status);
    m_stopBtn->setEnabled(false);
    m_sendBtn->setEnabled(!m_input->toPlainText().trimmed().isEmpty());
    saveSessions();
}

void AITab::stop()
{
    if (!m_running) return;
    m_status->setText("已手动停止");
    if (m_reply) m_reply->abort();
    finishAssistant("已停止（保留已生成内容）");
}

// ===================== 多会话管理 =====================

AITab::Session &AITab::cur()
{
    static Session s_empty;
    if (m_curIndex < 0 || m_curIndex >= m_sessions.size())
        return s_empty;
    return m_sessions[m_curIndex];
}

const AITab::Session &AITab::cur() const
{
    static Session s_empty;
    if (m_curIndex < 0 || m_curIndex >= m_sessions.size())
        return s_empty;
    return m_sessions[m_curIndex];
}

QString AITab::genSessionId() const
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString AITab::titleOf(const Session &s) const
{
    for (const auto &m : s.history)
        if (m.role == "user")
            return m.content.trimmed().left(18).replace('\n', ' ');
    return "空会话";
}

// 会话数据与程序同目录，不写入 %APPDATA%
static QString sessionsPath()
{
    return QCoreApplication::applicationDirPath() + "/aisessions.json";
}

void AITab::loadSessions()
{
    m_sessions.clear();

    // 首次启动至少保留一个空会话
    auto ensureOne = [&]() {
        if (m_sessions.isEmpty()) {
            Session s;
            s.id = genSessionId();
            m_sessions.append(s);
        }
        m_curIndex = 0;
    };

    QFile f(sessionsPath());
    if (!f.exists()) { ensureOne(); refreshSessionList(); return; }
    if (!f.open(QIODevice::ReadOnly)) { ensureOne(); refreshSessionList(); return; }
    QJsonParseError perr;
    QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &perr);
    f.close();
    if (perr.error != QJsonParseError::NoError || !doc.isArray()) {
        ensureOne(); refreshSessionList(); return;
    }

    QJsonArray arr = doc.array();
    for (const QJsonValue &v : arr) {
        if (!v.isObject()) continue;
        QJsonObject o = v.toObject();
        Session s;
        s.id = o.value("id").toString().isEmpty() ? genSessionId()
                                                  : o.value("id").toString();
        s.title = o.value("title").toString();
        for (const QJsonValue &mv : o.value("history").toArray()) {
            QJsonObject mo = mv.toObject();
            Msg msg;
            msg.role = mo.value("role").toString();
            msg.content = mo.value("content").toString();
            s.history.append(msg);
        }
        for (const QJsonValue &bv : o.value("bubbles").toArray()) {
            QJsonObject bo = bv.toObject();
            s.bubbles.append({bo.value("kind").toString(),
                              bo.value("text").toString()});
        }
        if (s.title.isEmpty()) s.title = titleOf(s);
        m_sessions.append(s);
    }
    ensureOne();
    refreshSessionList();
}

void AITab::saveSessions()
{
    QJsonArray arr;
    for (const Session &s : m_sessions) {
        QJsonObject o;
        o.insert("id", s.id);
        o.insert("title", s.title);
        QJsonArray hist;
        for (const Msg &m : s.history) {
            QJsonObject mo; mo.insert("role", m.role); mo.insert("content", m.content);
            hist.append(mo);
        }
        o.insert("history", hist);
        QJsonArray bubbles;
        for (const auto &b : s.bubbles) {
            QJsonObject bo; bo.insert("kind", b.first); bo.insert("text", b.second);
            bubbles.append(bo);
        }
        o.insert("bubbles", bubbles);
        arr.append(o);
    }

    QString dir = QFileInfo(sessionsPath()).absolutePath();
    QDir().mkpath(dir);
    QFile f(sessionsPath());
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
        f.close();
    }
}

void AITab::switchTo(int index)
{
    if (index < 0 || index >= m_sessions.size()) return;
    m_curIndex = index;
    renderAll();
}

void AITab::refreshSessionList()
{
    m_switchingSessions = true;
    m_sessionList->blockSignals(true);
    m_sessionList->clear();
    for (int i = 0; i < m_sessions.size(); ++i) {
        auto *it = new QListWidgetItem(m_sessions[i].title);
        it->setToolTip(m_sessions[i].title);
        it->setData(Qt::UserRole, i);
        m_sessionList->addItem(it);
    }
    if (m_curIndex >= 0 && m_curIndex < m_sessionList->count())
        m_sessionList->setCurrentRow(m_curIndex);
    m_sessionList->blockSignals(false);
    m_switchingSessions = false;
}

void AITab::newSession()
{
    if (m_running) return;
    Session s;
    s.id = genSessionId();
    s.title = titleOf(s);
    m_sessions.append(s);
    m_curIndex = m_sessions.size() - 1;
    refreshSessionList();
    renderAll();
    saveSessions();
    m_status->setText("已新建会话");
}

void AITab::deleteSession()
{
    if (m_running) return;
    if (m_curIndex < 0 || m_curIndex >= m_sessions.size()) return;
    m_sessions.removeAt(m_curIndex);
    if (m_sessions.isEmpty()) {
        Session s; s.id = genSessionId();
        m_sessions.append(s);
    }
    if (m_curIndex >= m_sessions.size()) m_curIndex = m_sessions.size() - 1;
    refreshSessionList();
    renderAll();
    saveSessions();
    m_status->setText("已删除会话");
}

void AITab::clearSession()
{
    if (m_running) return;
    Session &s = cur();
    s.history.clear();
    s.bubbles.clear();
    s.title = titleOf(s);
    refreshSessionList();
    renderAll();
    saveSessions();
    m_status->setText("已清空当前会话");
}

void AITab::onSessionChanged(QListWidgetItem *curItem, QListWidgetItem *)
{
    if (m_switchingSessions) return;
    if (!curItem) return;
    bool ok = false;
    int idx = curItem->data(Qt::UserRole).toInt(&ok);
    if (!ok) return;
    if (m_running) {
        // 生成中禁止切走，回滚选中
        refreshSessionList();
        m_status->setText("生成中，请先停止再切换会话");
        return;
    }
    switchTo(idx);
}
