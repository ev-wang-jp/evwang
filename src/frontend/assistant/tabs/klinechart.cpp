#include "klinechart.h"

#include <QPainter>
#include <QPaintEvent>
#include <QMouseEvent>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QColor>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QNetworkAccessManager>
#include "../common/appnetwork.h"
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QPolygonF>
#include <QPointF>

// ---------------- KLineWidget ----------------
KLineWidget::KLineWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(480, 320);
    setMouseTracking(true);
    setAutoFillBackground(true);
}

double KLineWidget::maValue(int n, int idx) const
{
    double sum = 0; int cnt = 0;
    for (int i = idx; i > idx - n && i >= 0; --i) { sum += m_bars.at(i).close; ++cnt; }
    return cnt ? sum / cnt : 0.0;
}

void KLineWidget::setData(const QVector<KBar> &d)
{
    m_bars = d;
    m_hover = -1;
    update();
}

void KLineWidget::leaveEvent(QEvent *) { m_hover = -1; update(); }

void KLineWidget::mouseMoveEvent(QMouseEvent *e)
{
    if (m_bars.isEmpty()) return;
    const int padL = 8, padR = 60;                             // 右侧给价格刻度
    int plotW = width() - padL - padR;
    if (plotW <= 0 || m_bars.isEmpty()) return;
    int idx = (e->pos().x() - padL) * m_bars.size() / plotW;
    idx = qBound(0, idx, m_bars.size() - 1);
    if (idx != m_hover) { m_hover = idx; update(); }
}

void KLineWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), palette().base());

    if (m_bars.isEmpty()) {
        p.setPen(palette().text().color());
        p.drawText(rect(), Qt::AlignCenter, "暂无数据");
        return;
    }

    const int padL = 8, padR = 60, padT = 26, padB = 8;
    const int hPrice = height() - padT - padB - 80;   // 价格区高度
    const int volTop = padT + hPrice;                 // 成交量区顶部
    const int plotW = width() - padL - padR;

    // 标题
    if (!m_title.isEmpty()) {
        p.setPen(palette().highlight().color());
        QFont f = p.font(); f.setBold(true); p.setFont(f);
        p.drawText(QRect(padL, 2, plotW, 22), Qt::AlignLeft, m_title);
        f.setBold(false); p.setFont(f);
    }

    // 价格范围
    double maxH = m_bars.at(0).high, minL = m_bars.at(0).low;
    for (const auto &b : m_bars) {
        if (b.high > maxH) maxH = b.high;
        if (b.low < minL) minL = b.low;
    }
    double padP = (maxH - minL) * 0.05;
    if (padP <= 0) padP = 1;
    maxH += padP; minL -= padP;
    auto yOf = [&](double price) {
        return padT + hPrice - hPrice * (price - minL) / (maxH - minL);
    };

    int n = m_bars.size();
    double bw = double(plotW) / n;         // 每根宽度
    double bodyW = qMax(1.0, bw * 0.6);    // 蜡烛实体宽

    auto barColor = [](bool up) {
        return up ? QColor(0xC8, 0x2E, 0x2E) : QColor(0x0A, 0x8F, 0x3C); // 红涨绿跌
    };

    // 网格 + 价格刻度
    p.setPen(QPen(palette().midlight(), 1, Qt::DotLine));
    for (int g = 0; g <= 5; ++g) {
        double price = minL + (maxH - minL) * g / 5;
        int y = yOf(price);
        p.drawLine(padL, y, width() - padR, y);
        p.setPen(palette().text().color());
        p.drawText(QRect(width() - padR + 4, y - 8, padR - 4, 16), Qt::AlignLeft,
                   QString::number(price, 'f', 2));
        p.setPen(QPen(palette().midlight(), 1, Qt::DotLine));
    }

    // 蜡烛 + 成交量
    double maxVol = 1;
    for (const auto &b : m_bars) if (b.vol > maxVol) maxVol = b.vol;
    for (int i = 0; i < n; ++i) {
        const KBar &b = m_bars.at(i);
        double cx = padL + bw * i + bw / 2;
        double x = padL + bw * i + (bw - bodyW) / 2;
        bool up = b.close >= b.open;
        QColor c = barColor(up);
        p.setPen(QPen(c, 1));
        p.setBrush(c);
        // 上下影线
        double top = yOf(b.high), bot = yOf(b.low);
        int yo = yOf(b.open), yc = yOf(b.close);
        p.drawLine(QPointF(cx, top), QPointF(cx, qMin(yo, yc)));
        p.drawLine(QPointF(cx, bot), QPointF(cx, qMax(yo, yc)));
        // 实体
        double bodyTop = qMin(yo, yc), bodyH = qMax(2.0, double(qAbs(yo - yc)));
        p.drawRect(QRectF(x, bodyTop, bodyW, bodyH));
        // 成交量（底部区域，颜色同蜡烛、透明度）
        QColor vc = c; vc.setAlpha(150);
        p.fillRect(QRectF(x, volTop + (80 - 80 * b.vol / maxVol), bodyW,
                          80 * b.vol / maxVol), vc);
    }

    // 均线 MA5/MA10/MA20
    struct { int n; QColor c; } mas[3] = {{5, QColor(0xF5,0x93,0x00)},
                                          {10, QColor(0x2D,0x7D,0xF5)},
                                          {20, QColor(0x8E,0x2D,0xF5)}};
    for (const auto &ma : mas) {
        QPolygonF pts;
        for (int i = 0; i < n; ++i) {
            double v = maValue(ma.n, i);
            if (v <= 0) continue;
            pts << QPointF(padL + bw * i + bw / 2, yOf(v));
        }
        if (pts.size() > 1) {
            p.setPen(QPen(ma.c, 1.4));
            p.setBrush(Qt::NoBrush);
            p.drawPolyline(pts);
        }
    }

    // 十字线 + 该根信息
    if (m_hover >= 0 && m_hover < n) {
        const KBar &b = m_bars.at(m_hover);
        double cx = padL + bw * m_hover + bw / 2;
        int yc = yOf(b.close);
        p.setPen(QPen(palette().text(), 1, Qt::DashLine));
        p.drawLine(QPointF(cx, padT), QPointF(cx, volTop + 80));
        p.drawLine(QPointF(padL, yc), QPointF(width() - padR, yc));
        p.setPen(palette().text().color());
        p.drawText(QRect(width() - padR + 4, yc - 8, padR - 4, 16),
                   QString::number(b.close, 'f', 2));

        QString info = QString("%1  开%2 高%3 低%4 收%5 量%6")
            .arg(b.date).arg(b.open,0,'f',2).arg(b.high,0,'f',2)
            .arg(b.low,0,'f',2).arg(b.close,0,'f',2)
            .arg(b.vol,1,'f',0);
        p.setPen(palette().highlight().color());
        p.setBrush(palette().alternateBase());
        QRect r(padL, 2, plotW, 20);
        p.fillRect(r, palette().alternateBase());
        p.drawText(r, Qt::AlignLeft, "  " + info);
    }
}

// ---------------- KLineDialog ----------------
KLineDialog::KLineDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("K 线图");
    resize(680, 460);
    m_nam = AppNetwork::instance();
    connect(m_nam, &QNetworkAccessManager::finished, this, &KLineDialog::onReply);

    auto *root = new QVBoxLayout(this);
    auto *bar = new QHBoxLayout();
    bar->addWidget(new QLabel("周期:"));
    m_period = new QComboBox();
    m_period->addItems({"日K", "周K", "月K"});
    m_period->setProperty("klt", QVariantList{101, 102, 103});
    bar->addWidget(m_period);
    m_hint = new QLabel();
    m_hint->setStyleSheet("color:#8a93a0;");
    bar->addWidget(m_hint);
    bar->addStretch();
    auto *closeBtn = new QPushButton("关闭");
    bar->addWidget(closeBtn);
    root->addLayout(bar);

    m_chart = new KLineWidget();
    root->addWidget(m_chart, 1);

    connect(m_period, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &KLineDialog::load);
    connect(closeBtn, &QPushButton::clicked, this, &KLineDialog::close);
}

void KLineDialog::openStock(const QString &secid, const QString &name)
{
    m_secid = secid;
    m_chart->setTitle(name);
    load();
    show();
    raise();
    activateWindow();
}

void KLineDialog::load()
{
    if (m_secid.isEmpty()) return;
    QVariantList kl = m_period->property("klt").toList();
    int klt = 101;
    if (m_period->currentIndex() >= 0 && kl.size() > m_period->currentIndex())
        klt = kl.at(m_period->currentIndex()).toInt();
    QUrl url(QString(
        "https://push2his.eastmoney.com/api/qt/stock/kline/get?secid=%1"
        "&fields1=f1,f2,f3,f4,f5,f6"
        "&fields2=f51,f52,f53,f54,f55,f56,f57,f58"
        "&klt=%2&fqt=1&end=20500101&lmt=180").arg(m_secid).arg(klt));
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  "Mozilla/5.0 (Windows NT 10.0; Win64; x64)");
    req.setAttribute(QNetworkRequest::User, m_secid);
    m_hint->setText("加载中…");
    m_nam->get(req);
}

void KLineDialog::onReply(QNetworkReply *reply)
{
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
        m_hint->setText("加载失败: " + reply->errorString());
        return;
    }
    QJsonObject data = QJsonDocument::fromJson(reply->readAll())
                           .object().value("data").toObject();
    QJsonArray arr = data.value("klines").toArray();
    if (arr.isEmpty()) { m_hint->setText("无数据"); return; }

    QVector<KBar> bars;
    bars.reserve(arr.size());
    for (const auto &v : arr) {
        QStringList f = v.toString().split(',');
        if (f.size() < 6) continue;
        KBar b;
        b.date = f.at(0);
        b.open = f.at(1).toDouble();
        b.close = f.at(2).toDouble();
        b.high = f.at(3).toDouble();
        b.low = f.at(4).toDouble();
        b.vol = f.at(5).toDouble();
        bars.append(b);
    }
    m_chart->setData(bars);
    m_hint->setText(QString("共 %1 根 · 前复权").arg(bars.size()));
}