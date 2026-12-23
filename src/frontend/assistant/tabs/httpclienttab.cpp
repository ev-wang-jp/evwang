#include "httpclienttab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QComboBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTextBrowser>
#include <QCheckBox>
#include <QLabel>
#include <QSplitter>
#include <QNetworkAccessManager>
#include "../common/appnetwork.h"
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QHttpMultiPart>
#include <QElapsedTimer>
#include <QListWidget>
#include <QListWidgetItem>
#include <QSettings>
#include <QJsonArray>
#include <QJsonObject>
#include <QGroupBox>
#include <QTableWidget>
#include <QHeaderView>
#include <QTableWidgetItem>

HttpClientTab::HttpClientTab(QWidget *parent)
    : QWidget(parent)
{
    m_nam = AppNetwork::instance();

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    // 请求行
    auto *row = new QHBoxLayout();
    m_method = new QComboBox();
    m_method->addItems({"GET", "POST", "PUT", "DELETE", "PATCH", "HEAD"});
    row->addWidget(m_method);
    m_url = new QLineEdit();
    m_url->setPlaceholderText("https://example.com/api");
    row->addWidget(m_url, 1);
    m_sendBtn = new QPushButton("发送");
    row->addWidget(m_sendBtn);
    m_saveBtn = new QPushButton("收藏");
    row->addWidget(m_saveBtn);
    row->addWidget(new QLabel("超时ms:"));
    m_timeout = new QLineEdit("10000");
    m_timeout->setFixedWidth(70);
    row->addWidget(m_timeout);
    root->addLayout(row);

    // Headers 表格（Key-Value 交互编辑）
    auto *headersGroup = new QGroupBox("请求头");
    auto *headersLay = new QVBoxLayout(headersGroup);
    m_headersTable = new QTableWidget(0, 2);
    m_headersTable->setHorizontalHeaderLabels({"Key", "Value"});
    m_headersTable->horizontalHeader()->setStretchLastSection(true);
    m_headersTable->verticalHeader()->setVisible(false);
    m_headersTable->setMaximumHeight(140);
    headersLay->addWidget(m_headersTable);

    auto *headerBtnRow = new QHBoxLayout();
    m_addHeaderBtn = new QPushButton("+ 添加 Header");
    headerBtnRow->addWidget(m_addHeaderBtn);
    headerBtnRow->addStretch();
    headersLay->addLayout(headerBtnRow);
    root->addWidget(headersGroup);

    // Body 区域
    auto *bodyGroup = new QGroupBox("请求体");
    auto *bodyLay = new QVBoxLayout(bodyGroup);

    auto *bodyTypeRow = new QHBoxLayout();
    bodyTypeRow->addWidget(new QLabel("Content-Type:"));
    m_bodyContentType = new QComboBox();
    m_bodyContentType->addItems({
        "application/json",
        "application/x-www-form-urlencoded",
        "text/plain",
        "text/xml",
        "application/octet-stream",
        "自定义..."
    });
    m_bodyContentType->setEditable(true);
    bodyTypeRow->addWidget(m_bodyContentType, 1);
    bodyLay->addLayout(bodyTypeRow);

    m_body = new QPlainTextEdit();
    m_body->setMaximumHeight(110);
    m_body->setEnabled(false);
    m_body->setPlaceholderText("POST/PUT 的请求体（可选）\n\n例如 JSON:\n{\n  \"name\": \"test\",\n  \"value\": 123\n}");
    bodyLay->addWidget(m_body);
    root->addWidget(bodyGroup);

    m_json = new QCheckBox("JSON 美化显示响应");
    root->addWidget(m_json);

    // 响应
    m_response = new QTextBrowser();
    m_response->setOpenExternalLinks(true);
    m_response->setStyleSheet("QTextBrowser{background:#1e1e1e;color:#e6e6e6;"
            "font-family:'Segoe UI',Consolas,'Microsoft YaHei';font-size:13px;}");

    // 响应区 + 历史收藏侧栏
    auto *respSplit = new QSplitter(Qt::Horizontal);
    respSplit->addWidget(m_response);
    auto *histWrap = new QWidget();
    auto *histLay = new QVBoxLayout(histWrap);
    histLay->setContentsMargins(0, 0, 0, 0);
    auto *histBar = new QHBoxLayout();
    m_hint = new QLabel("请求收藏 (双击回放)");
    histBar->addWidget(m_hint);
    histLay->addLayout(histBar);
    m_history = new QListWidget();
    m_history->setMinimumWidth(220);
    histLay->addWidget(m_history, 1);
    respSplit->addWidget(histWrap);
    respSplit->setStretchFactor(0, 1);
    respSplit->setStretchFactor(1, 0);
    root->addWidget(respSplit, 1);

    // 添加默认空行
    addHeaderRow();

    connect(m_addHeaderBtn, &QPushButton::clicked, this, [this] { addHeaderRow(); });

    connect(m_saveBtn, &QPushButton::clicked, this, [this] {
        QString method = m_method->currentText();
        QString url = m_url->text().trimmed();
        if (url.isEmpty()) return;
        QString hs = headersToText();
        QString bs = m_body->toPlainText().trimmed();
        if (m_history->findItems(url, Qt::MatchExactly).isEmpty() == false) {
            // 已存在则忽略
        } else {
            auto *item = new QListWidgetItem(QString("%1  %2").arg(method, url));
            QStringList payload;
            payload << method << url << hs << bs << (m_json->isChecked() ? "1" : "0");
            payload << m_bodyContentType->currentText();
            item->setData(Qt::UserRole, payload.join('\034'));
            m_history->addItem(item);
        }
        saveHistory();
    });

    connect(m_history, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *it) {
        QStringList parts = it->data(Qt::UserRole).toString().split('\034');
        if (parts.size() < 5) return;
        m_method->setCurrentIndex(m_method->findText(parts.at(0)));
        m_url->setText(parts.at(1));
        headersFromText(parts.at(2));
        m_body->setPlainText(parts.at(3));
        m_json->setChecked(parts.at(4) == "1");
        if (parts.size() >= 6)
            m_bodyContentType->setCurrentText(parts.at(5));
        send();
    });

    connect(m_sendBtn, &QPushButton::clicked, this, &HttpClientTab::send);
    connect(m_url, &QLineEdit::returnPressed, this, &HttpClientTab::send);

    connect(m_method, &QComboBox::currentTextChanged, this, [this](const QString &m) {
        bool needBody = (m == "POST" || m == "PUT" || m == "PATCH");
        m_body->setEnabled(needBody);
    });

    // Content-Type 变化时自动同步到 Headers 表格
    connect(m_bodyContentType, &QComboBox::currentTextChanged, this, [this](const QString &ct) {
        // 在 Headers 表格中查找 Content-Type 行，存在则更新，不存在则添加
        for (int i = 0; i < m_headersTable->rowCount(); ++i) {
            QTableWidgetItem *kItem = m_headersTable->item(i, 0);
            if (kItem && kItem->text().compare("Content-Type", Qt::CaseInsensitive) == 0) {
                m_headersTable->setItem(i, 1, new QTableWidgetItem(ct));
                return;
            }
        }
        // 没找到则新增一行
        if (!ct.isEmpty()) {
            addHeaderRow("Content-Type", ct);
        }
    });

    loadHistory();
}

void HttpClientTab::addHeaderRow(const QString &k, const QString &v)
{
    int row = m_headersTable->rowCount();
    m_headersTable->insertRow(row);
    m_headersTable->setItem(row, 0, new QTableWidgetItem(k));
    m_headersTable->setItem(row, 1, new QTableWidgetItem(v));
}

QString HttpClientTab::headersToText() const
{
    QStringList lines;
    for (int i = 0; i < m_headersTable->rowCount(); ++i) {
        QTableWidgetItem *kItem = m_headersTable->item(i, 0);
        QTableWidgetItem *vItem = m_headersTable->item(i, 1);
        if (!kItem || !vItem) continue;
        QString k = kItem->text().trimmed();
        QString v = vItem->text().trimmed();
        if (!k.isEmpty()) {
            lines << QString("%1: %2").arg(k, v);
        }
    }
    return lines.join('\n');
}

void HttpClientTab::headersFromText(const QString &txt)
{
    m_headersTable->setRowCount(0);
    QStringList lines = txt.split('\n', Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        int ci = line.indexOf(':');
        if (ci > 0) {
            addHeaderRow(line.left(ci).trimmed(), line.mid(ci + 1).trimmed());
        }
    }
    if (m_headersTable->rowCount() == 0) {
        addHeaderRow();
    }
}

void HttpClientTab::loadHistory()
{
    m_history->clear();
    QSettings s;
    QStringList keys = s.value("http_history", QStringList()).toStringList();
    for (const QString &k : keys) {
        QStringList parts = k.split('\034');
        if (parts.size() < 5) continue;
        auto *item = new QListWidgetItem(QString("%1  %2").arg(parts.at(0), parts.at(1)));
        item->setData(Qt::UserRole, k);
        m_history->addItem(item);
    }
}

void HttpClientTab::saveHistory()
{
    QStringList keys;
    for (int i = 0; i < m_history->count(); ++i)
        keys << m_history->item(i)->data(Qt::UserRole).toString();
    QSettings s;
    s.setValue("http_history", keys);
}

void HttpClientTab::send()
{
    QUrl url(m_url->text().trimmed());
    if (!url.isValid() || url.host().isEmpty()) {
        m_response->setHtml("<span style='color:#ff8080'>URL 无效</span>");
        return;
    }

    QNetworkRequest req(url);
    // 默认 UA
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  "Mozilla/5.0 (Windows NT 10.0; Win64; x64)");

    // 从表格读取自定义请求头
    for (int i = 0; i < m_headersTable->rowCount(); ++i) {
        QTableWidgetItem *kItem = m_headersTable->item(i, 0);
        QTableWidgetItem *vItem = m_headersTable->item(i, 1);
        if (!kItem || !vItem) continue;
        QString k = kItem->text().trimmed();
        QString v = vItem->text().trimmed();
        if (k.isEmpty()) continue;

        if (k.startsWith("Content-Type", Qt::CaseInsensitive))
            req.setHeader(QNetworkRequest::ContentTypeHeader, v);
        else
            req.setRawHeader(k.toUtf8(), v.toUtf8());
    }

    // 超时
    bool okT = false;
    int ms = m_timeout->text().toInt(&okT);
    if (okT && ms > 0) {
        req.setTransferTimeout(ms);
    }

    QString method = m_method->currentText();
    QByteArray body = m_body->toPlainText().toUtf8();
    QNetworkReply *reply = nullptr;
    if (method == "GET") reply = m_nam->get(req);
    else if (method == "POST") reply = m_nam->post(req, body);
    else if (method == "PUT") reply = m_nam->put(req, body);
    else if (method == "DELETE") reply = m_nam->deleteResource(req);
    else if (method == "PATCH") {
        reply = m_nam->sendCustomRequest(req, "PATCH", body);
    } else if (method == "HEAD") {
        QNetworkRequest h2 = req;
        reply = m_nam->head(h2);
    }
    if (!reply) return;

    m_sendBtn->setEnabled(false);
    m_sendBtn->setText("请求中…");
    connect(reply, &QNetworkReply::finished, this, [this, reply]() { onReply(reply); });
    connect(reply, &QNetworkReply::sslErrors, this, [reply](const QList<QSslError> &) {
        reply->ignoreSslErrors();
    });
}

void HttpClientTab::onReply(QNetworkReply *reply)
{
    reply->deleteLater();
    m_sendBtn->setEnabled(true);
    m_sendBtn->setText("发送");

    QByteArray data = reply->readAll();
    QVariant status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    QVariant reason = reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute);

    QString statusStr = status.isValid() ? QString::number(status.toInt()) : "???";
    QString reasonStr = reason.isValid() ? reason.toString() : "";

    // 响应头
    QStringList headerLines;
    const auto rawHeaders = reply->rawHeaderPairs();
    for (const auto &h : rawHeaders) {
        headerLines << QString("%1: %2").arg(QString::fromUtf8(h.first), QString::fromUtf8(h.second));
    }

    // 响应体：JSON 美化
    QString bodyText = QString::fromUtf8(data);
    if (m_json->isChecked() && bodyText.trimmed().startsWith('{')) {
        QJsonParseError perr;
        QJsonDocument doc = QJsonDocument::fromJson(data, &perr);
        if (perr.error == QJsonParseError::NoError) {
            bodyText = doc.toJson(QJsonDocument::Indented);
        }
    }

    QString html = QString(
        "<div style='background:#1a1e24;padding:10px;border-radius:6px;margin-bottom:8px;'>"
        "<span style='color:#4ec9b0;font-weight:bold;font-size:14px;'>%1 %2</span>"
        "<span style='color:#8b95a1;margin-left:12px;font-size:12px;'>耗时: %3 ms</span>"
        "</div>"
        "<div style='background:#1a1e24;padding:10px;border-radius:6px;margin-bottom:8px;'>"
        "<div style='color:#8b95a1;font-size:12px;margin-bottom:6px;'>响应头</div>"
        "<pre style='color:#cfd6df;font-size:12px;white-space:pre-wrap;margin:0;'>%4</pre>"
        "</div>"
        "<div style='background:#1a1e24;padding:10px;border-radius:6px;'>"
        "<div style='color:#8b95a1;font-size:12px;margin-bottom:6px;'>响应体 (%5 bytes)</div>"
        "<pre style='color:#e6edf5;font-size:13px;white-space:pre-wrap;margin:0;'>%6</pre>"
        "</div>"
    ).arg(statusStr, reasonStr)
     .arg("?")  // TODO: elapsed
     .arg(headerLines.join("\n").toHtmlEscaped())
     .arg(data.size())
     .arg(bodyText.toHtmlEscaped());

    m_response->setHtml(html);
}