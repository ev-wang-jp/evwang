#include "stocktab.h"
#include "klinechart.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLineEdit>
#include <QCheckBox>
#include <QComboBox>
#include <QTableWidget>
#include <QHeaderView>
#include <QLabel>
#include <QTimer>
#include <QNetworkAccessManager>
#include "../common/appnetwork.h"
#include "../common/authmanager.h"
#include "../common/liveapi.h"
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>
#include <QScrollBar>
#include <QStringDecoder>
#include <QBrush>
#include <QUrl>

// 新浪接口返回 GBK 编码的中文，需要转成 QString（兜底用 UTF-8）
static QString decodeSina(const QByteArray &b)
{
    QStringDecoder dec("GB18030");
    if (dec.isValid()) {
        QString s = dec.decode(b);
        if (!s.isEmpty())
            return s;
    }
    return QString::fromUtf8(b);
}

// 市场下拉 -> 新浪行情列表 node
static QString marketNode(int idx)
{
    switch (idx) {
    case 0: return "hs_a";   // 沪深A股
    case 1: return "sh_a";   // 沪市
    case 2: return "sz_a";   // 深市
    case 3: return "cyb";    // 创业板
    case 4: return "kcb";    // 科创板
    case 5: return "hk";     // 港股
    default: return "us";    // 美股
    }
}

StockTab::StockTab(QWidget *parent)
    : QWidget(parent)
{
    m_nam = AppNetwork::instance();
    connect(m_nam, &QNetworkAccessManager::finished, this, &StockTab::onReply);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    // 顶部操作行
    auto *bar = new QHBoxLayout();
    bar->addWidget(new QLabel("代码/指数:"));
    m_input = new QLineEdit();
    m_input->setPlaceholderText("如 sh600519 / sz000001 / hk00700 / usAAPL / 100.NDX");
    bar->addWidget(m_input, 1);
    auto *go = new QPushButton("查询");
    bar->addWidget(go);
    auto *ref = new QPushButton("刷新全部");
    bar->addWidget(ref);
    m_auto = new QCheckBox("自动刷新(10s)");
    bar->addWidget(m_auto);
    bar->addSpacing(12);
    m_marketSel = new QComboBox();
    m_marketSel->addItems({"沪深A股", "沪市", "深市", "创业板", "科创板", "港股", "美股"});
    bar->addWidget(m_marketSel);
    root->addLayout(bar);

    // 常用指数快捷按钮（与输入框查询功能重复，已移除）

    // 行情表格
    m_table = new QTableWidget(0, 11);
    m_table->setHorizontalHeaderLabels(
        {"名称", "代码", "现价", "涨跌幅", "涨跌额", "今开", "昨收", "最高", "最低", "时间", "状态"});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setStyleSheet(
        "QHeaderView::section{color:#ff5a5a;border:none;background:#1c1f24;padding:4px;}");
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    root->addWidget(m_table, 1);

    connect(go, &QPushButton::clicked, this, &StockTab::queryByInput);
    connect(m_input, &QLineEdit::returnPressed, this, &StockTab::queryByInput);
    connect(ref, &QPushButton::clicked, this, &StockTab::refreshAll);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, &StockTab::openKLine);
    connect(m_table->verticalScrollBar(), &QScrollBar::valueChanged,
            this, &StockTab::loadMoreOnScroll);
    // 切换市场即重新加载列表（取代原来的“加载该市场列表”按钮）
    connect(m_marketSel, &QComboBox::currentIndexChanged, this, &StockTab::loadList);

    m_timer = new QTimer(this);
    m_timer->setInterval(10000);
    connect(m_timer, &QTimer::timeout, this, &StockTab::refreshAll);
    connect(m_auto, &QCheckBox::toggled, this, [this](bool on) {
        if (on) m_timer->start(); else m_timer->stop();
    });

    // 打开 tab 自动加载沪深A股列表，一进来就是整片股票
    QTimer::singleShot(0, this, [this] {
        loadList();
    });
}

// 用户输入 → 新浪 symbol（兼容东财 secid / 6 位数字 / 各种前缀）
QString StockTab::inputToSymbol(const QString &textIn) const
{
    QString t = textIn.trimmed().toLower();
    if (t.isEmpty()) return QString();

    // 已是新浪符号
    if (t.startsWith("sh") || t.startsWith("sz") || t.startsWith("bj") ||
        t.startsWith("hk") || t.startsWith("gb_") || t.startsWith("rt_")) {
        if (t.size() > 2) return t;
    }
    // 指数对
    if (t == QLatin1String("100.ndx")) return QStringLiteral("gb_$ndx");
    if (t == QLatin1String("100.spx")) return QStringLiteral("gb_$inx");
    if (t == QLatin1String("100.djia")) return QStringLiteral("gb_$dji");
    if (t == QLatin1String("100.n225")) return QStringLiteral("gb_$nikkei");
    if (t == QLatin1String("100.hsi")) return QStringLiteral("rt_hkHSI");
    // 旧东财 secid：数字.xxx
    if (t.contains('.')) {
        const QString m = t.section('.', 0, 0);
        const QString c = t.section('.', 1);
        if (m == "1") return "sh" + c;
        if (m == "0")
            return (c.startsWith('8') || c.startsWith('4') || c.startsWith('9')) ? ("bj" + c) : ("sz" + c);
        if (m == "116") return "hk" + c;
        if (m == "105") return "gb_" + c;
    }
    // 纯 6 位数字
    if (t.size() == 6) {
        bool ok = false; t.toInt(&ok);
        if (ok && t[0] != '0') {
            if (t.startsWith('6') || t.startsWith('5')) return "sh" + t;
            if (t.startsWith('4') || t.startsWith('8') || t.startsWith('9')) return "bj" + t;
            return "sz" + t;
        }
        if (t == QLatin1String("000001")) return QStringLiteral("sh000001"); // 上证指数
    }
    return QString();
}

// 新浪 symbol -> 东财 secid（K线图仍走东财）
QString StockTab::eastmoneySecid(const QString &sym) const
{
    if (sym.startsWith("sh")) return "1." + sym.mid(2);
    if (sym.startsWith("sz")) return "0." + sym.mid(2);
    if (sym.startsWith("bj")) return "0." + sym.mid(2);
    if (sym.startsWith("hk")) return "116." + sym.mid(2);
    if (sym.startsWith("gb_")) {
        QString c = sym.mid(3).toUpper();
        if (c.isEmpty() || c.startsWith('$')) return QString();
        return "105." + c;
    }
    return QString();
}

// 批量请求实时行情（自动合并同一批次、去重）
void StockTab::requestQuotes(const QStringList &symbols)
{
    QStringList fresh;
    for (const QString &s : symbols) {
        if (s.isEmpty()) continue;
        if (!m_pending.contains(s)) { fresh << s; m_pending.insert(s); }
    }
    if (fresh.isEmpty()) return;

    // 业务数据统一走 evwang 后端代理（后端转发新浪，GBK 原样透传），本地不直连新浪
    const QString list = fresh.join(QLatin1Char(','));
    const QString urlStr = LiveService::baseUrl() + QStringLiteral("/api/v1/assistant/stock/quote?list=")
                           + QString::fromUtf8(QUrl::toPercentEncoding(list));
    QNetworkRequest req{QUrl(urlStr)};
    const QString tok = AuthManager::instance()->token();
    if (!tok.isEmpty())
        req.setRawHeader("Authorization", ("Bearer " + tok).toUtf8());
    req.setHeader(QNetworkRequest::UserAgentHeader, "QAccAssist/1.0");
    req.setAttribute(QNetworkRequest::User,
                     QVariant(QStringLiteral("Q|") + fresh.join(QLatin1Char(','))));
    m_nam->get(req);
}

void StockTab::queryByInput()
{
    QString sym = inputToSymbol(m_input->text());
    if (sym.isEmpty()) {
        m_input->setPlaceholderText("无法识别，示例：sh600519 / 100.NDX / usAAPL");
        return;
    }
    requestQuotes({sym});
    QTimer::singleShot(200, this, [this, sym] {
        int r = findRow(sym);
        if (r >= 0) {
            m_table->scrollToItem(m_table->item(r, 1), QAbstractItemView::PositionAtCenter);
            m_table->selectRow(r);
        }
    });
}

void StockTab::refreshAll()
{
    QStringList syms;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        auto *it = m_table->item(r, 1);
        if (it) {
            const QString s = it->data(Qt::UserRole).toString();
            if (!s.isEmpty()) syms << s;
        }
    }
    requestQuotes(syms);
}

void StockTab::onReply(QNetworkReply *reply)
{
    const QString tag = reply->request().attribute(QNetworkRequest::User).toString();
    if (tag.startsWith("Q|")) {
        const QStringList syms = tag.mid(2).split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (const QString &s : syms) m_pending.remove(s);
        const QByteArray body = reply->readAll();
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError)
            parseQuoteBody(body);
        return;
    }
    if (tag.startsWith("LIST|")) {
        const QByteArray body = reply->readAll();
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError)
            parseListBody(body, tag);
        return;
    }
    reply->deleteLater();
}

void StockTab::parseQuoteBody(const QByteArray &body)
{
    const QString text = decodeSina(body);
    const QStringList lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    const QString prefix = QStringLiteral("var hq_str_");
    for (const QString &line : lines) {
        QString l = line.trimmed();
        if (!l.startsWith(prefix)) continue;
        int eq = l.indexOf(QLatin1Char('='));
        int q1 = l.indexOf(QLatin1Char('"'));
        int q2 = l.lastIndexOf(QLatin1Char('"'));
        if (eq < 0 || q1 < 0 || q2 <= q1) continue;
        const QString symbol = l.mid(prefix.size(), eq - prefix.size()).trimmed();
        const QString csv = l.mid(q1 + 1, q2 - q1 - 1);
        applyQuote(symbol, csv);
    }
}

void StockTab::applyQuote(const QString &symbol, const QString &csv)
{
    const QStringList f = csv.split(QLatin1Char(','));
    if (f.size() < 34) return;

    const QString name = f.at(0).trimmed();
    const double open = f.at(1).toDouble();
    const double prev = f.at(2).toDouble();
    const double price = f.at(3).toDouble();
    const double high = f.at(4).toDouble();
    const double low = f.at(5).toDouble();
    const double chgAmt = price - prev;
    const double chgPct = prev != 0.0 ? chgAmt / prev * 100.0 : 0.0;
    const QString time = f.size() > 31 ? QStringLiteral("%1 %2").arg(f.at(30), f.at(31)) : QString();

    int row = findRow(symbol);
    if (row < 0) {
        row = m_table->rowCount();
        m_table->insertRow(row);
        auto *st = new QTableWidgetItem("已加载");
        st->setData(Qt::UserRole, symbol);
        m_table->setItem(row, 10, st);
    }
    upsertQuote(row, name, symbol, price, chgPct, chgAmt, open, prev, high, low, time);
}

void StockTab::upsertQuote(int row, const QString &name, const QString &symbol,
                           double price, double chgPct, double chgAmt,
                           double open, double prev, double high, double low,
                           const QString &time)
{
    const QColor upCol(0xC8, 0x2E, 0x2E);

    auto setItem = [&](int col, const QString &txt, const QBrush &fg = QBrush()) {
        auto *it = m_table->item(row, col);
        if (!it) { it = new QTableWidgetItem(); m_table->setItem(row, col, it); }
        it->setText(txt);
        it->setTextAlignment(Qt::AlignCenter);
        if (fg.style() != Qt::NoBrush)
            it->setForeground(fg);
    };

    auto *c = m_table->item(row, 1);
    if (!c) { c = new QTableWidgetItem(); m_table->setItem(row, 1, c); }
    c->setText(symbol);
    c->setData(Qt::UserRole, symbol);
    c->setTextAlignment(Qt::AlignCenter);

    if (!name.isEmpty()) setItem(0, name);
    // 现价 / 涨跌幅 / 涨跌额固定用红色，不再随平盘变灰
    const QBrush redBr(upCol);
    setItem(2, QString::number(price, 'f', 2), redBr);
    setItem(3, QString::number(chgPct, 'f', 2) + "%", redBr);
    setItem(4, QString::number(chgAmt, 'f', 2), redBr);
    setItem(5, QString::number(open, 'f', 2));
    setItem(6, QString::number(prev, 'f', 2));
    setItem(7, QString::number(high, 'f', 2));
    setItem(8, QString::number(low, 'f', 2));
    setItem(9, time);

    // 强制整行所有单元格字体为红色
    const QBrush allRed(upCol);
    for (int col = 0; col < 11; ++col)
        if (auto *it = m_table->item(row, col))
            it->setForeground(allRed);
}

int StockTab::findRow(const QString &symbol) const
{
    for (int r = 0; r < m_table->rowCount(); ++r) {
        auto *it = m_table->item(r, 1);
        if (it && it->data(Qt::UserRole).toString() == symbol)
            return r;
    }
    return -1;
}

void StockTab::loadList()
{
    m_listNode = marketNode(m_marketSel->currentIndex());
    m_listPage = 1;
    m_listTotal = 100; // 重置：当作还有更多
    if (m_table) m_table->setRowCount(0);
    requestListPage(1);
}

void StockTab::loadMoreOnScroll()
{
    if (!m_table || m_listNode.isEmpty()) return;
    QScrollBar *sb = m_table->verticalScrollBar();
    if (!sb || sb->maximum() == 0) return;
    if (m_listTotal < 100) return;               // 上一页不足 100 条 => 已是末页
    if (sb->value() >= sb->maximum() - 8)
        requestListPage(m_listPage + 1);
}

void StockTab::requestListPage(int page)
{
    if (m_listNode.isEmpty() || page <= 0) return;
    m_listPage = page;
    const QString key = QStringLiteral("LIST|%1|%2").arg(m_listNode).arg(page);

    // 走 evwang 后端代理拉市场列表
    const QString urlStr = LiveService::baseUrl() + QStringLiteral("/api/v1/assistant/stock/list?node=")
                           + m_listNode + QStringLiteral("&page=") + QString::number(page);
    QNetworkRequest req{QUrl(urlStr)};
    const QString tok = AuthManager::instance()->token();
    if (!tok.isEmpty())
        req.setRawHeader("Authorization", ("Bearer " + tok).toUtf8());
    req.setHeader(QNetworkRequest::UserAgentHeader, "QAccAssist/1.0");
    req.setAttribute(QNetworkRequest::User, QVariant(key));
    m_nam->get(req);
}

void StockTab::parseListBody(const QByteArray &body, const QString &tag)
{
    const QStringList kl = tag.split('|');
    const int page = kl.size() >= 3 ? kl.at(2).toInt() : 1;
    if (page <= 1 && m_table) m_table->setRowCount(0);

    QString t = QString::fromUtf8(body).trimmed();
    int start = t.indexOf('[');
    if (start < 0) return;
    int end = t.lastIndexOf(']');
    if (end <= start) return;
    QJsonArray arr = QJsonDocument::fromJson(t.mid(start, end - start + 1).toUtf8()).array();
    if (arr.isEmpty()) {
        return;
    }

    m_listTotal = arr.size(); // <100 表示末页

    for (const QJsonValue &v : arr) {
        QJsonObject o = v.toObject();
        const QString symbol = o.value("symbol").toString();
        const QString code = o.value("code").toString();
        const QString name = o.value("name").toString();
        const double price = o.value("trade").toString().toDouble();
        const double cp = o.value("changepercent").toString().toDouble();
        const double chgAmt = o.value("pricechange").toString().toDouble();
        const double open = o.value("open").toString().toDouble();
        const double prev = o.value("settlement").toString().toDouble();
        const double high = o.value("high").toString().toDouble();
        const double low = o.value("low").toString().toDouble();
        const QString tick = o.value("ticktime").toString();

        const int r = m_table->rowCount();
        m_table->insertRow(r);

        auto *c = new QTableWidgetItem(code);
        c->setData(Qt::UserRole, symbol);
        c->setTextAlignment(Qt::AlignCenter);
        m_table->setItem(r, 1, c);
        auto *st = new QTableWidgetItem("已加载");
        st->setData(Qt::UserRole, symbol);
        m_table->setItem(r, 10, st);
        m_table->setItem(r, 0, new QTableWidgetItem(name));

        QColor cc = cp > 0 ? QColor(0xC8, 0x2E, 0x2E)
                           : (cp < 0 ? QColor(0x0A, 0x8F, 0x3C) : QColor(0x30, 0x30, 0x30));
        auto num = [&](int col, const QString &txt, bool painted = false) {
            auto *it = new QTableWidgetItem(txt);
            it->setTextAlignment(Qt::AlignCenter);
            if (painted) it->setForeground(cc);
            m_table->setItem(r, col, it);
        };
        num(2, QString::number(price, 'f', 2), true);
        num(3, QString::number(cp, 'f', 2) + "%", true);
        num(4, QString::number(chgAmt, 'f', 2), true);
        num(5, QString::number(open, 'f', 2));
        num(6, QString::number(prev, 'f', 2));
        num(7, QString::number(high, 'f', 2));
        num(8, QString::number(low, 'f', 2));
        num(9, tick);

        // 强制整行所有单元格字体为红色
        const QBrush allRed(QColor(0xC8, 0x2E, 0x2E));
        for (int col = 0; col < 11; ++col)
            if (auto *it = m_table->item(r, col))
                it->setForeground(allRed);
    }
}

void StockTab::openKLine()
{
    int row = m_table->currentRow();
    if (row < 0) return;
    auto *item = m_table->item(row, 1);
    if (!item) return;
    const QString sym = item->data(Qt::UserRole).toString();
    const QString secid = eastmoneySecid(sym);
    if (secid.isEmpty()) return;
    const QString name = m_table->item(row, 0) ? m_table->item(row, 0)->text() : sym;

    // 顶层独立窗口（不要挂到 UI 子树，避免退出时顶层窗口挂起）
    auto *kd = new KLineDialog();
    kd->setAttribute(Qt::WA_DeleteOnClose);
    kd->openStock(secid, name);
}