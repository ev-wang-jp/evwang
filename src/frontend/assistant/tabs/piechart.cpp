#include "piechart.h"

#include <QPainter>
#include <QFontMetrics>

PieChart::PieChart(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(220, 220);
}

void PieChart::setTitle(const QString &title)
{
    m_title = title;
    update();
}

void PieChart::setSlices(const QList<Slice> &slices)
{
    m_slices = slices;
    update();
}

void PieChart::setData(const QStringList &labels, const QList<double> &values,
                       const QList<QColor> &colors)
{
    m_slices.clear();
    for (int i = 0; i < labels.size(); ++i) {
        Slice s;
        s.label = labels[i];
        s.value = i < values.size() ? values[i] : 0.0;
        s.color = i < colors.size() ? colors[i] : QColor(Qt::gray);
        m_slices << s;
    }
    update();
}

void PieChart::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    const int w = width();
    const int h = height();

    QFont titleFont = font();
    titleFont.setBold(true);
    titleFont.setPixelSize(15);
    QFontMetrics tm(titleFont);

    int titleY = 4;
    if (!m_title.isEmpty()) {
        p.setFont(titleFont);
        p.setPen(QColor(30, 30, 30));
        p.drawText(QRect(0, titleY, w, tm.height()),
                   Qt::AlignHCenter | Qt::AlignVCenter, m_title);
        titleY += tm.height() + 4;
    }

    // 计算可用区域分成左右两栏：左图右图例
    int availH = h - titleY - 4 - 8;
    int pieSize = qMin(w * 2 / 5, availH);
    QRect pieRect(8, titleY + (availH - pieSize) / 2, pieSize, pieSize);

    double total = 0.0;
    for (const Slice &s : m_slices)
        total += s.value;

    if (total <= 0.0) {
        p.setPen(QPen(QColor(150, 150, 150), 2));
        p.setBrush(QColor(240, 240, 240));
        p.drawEllipse(pieRect);
        p.setPen(QColor(150, 150, 150));
        p.drawText(pieRect, Qt::AlignCenter, "无数据");
        return;
    }

    double startAngle = 90.0; // QPainter 的 0 度在 3 点钟，从 12 点开始
    for (const Slice &s : m_slices) {
        double span = s.value / total * 360.0;
        p.setPen(QPen(QColor(255, 255, 255), 2));
        p.setBrush(s.color);
        p.drawPie(pieRect, static_cast<int>(startAngle * 16),
                  static_cast<int>(-span * 16));
        startAngle -= span;
    }

    // 中心文字：总值
    QFont centerFont = font();
    centerFont.setPixelSize(13);
    p.setFont(centerFont);
    p.setPen(QColor(40, 40, 40));
    QString centerText = QString::number(total, 'f', 0);
    p.drawText(pieRect, Qt::AlignCenter, centerText);

    // 图例
    int legendX = pieRect.right() + 16;
    int legendW = w - legendX - 8;
    if (legendW > 40) {
        QFont legendFont = font();
        legendFont.setPixelSize(12);
        QFontMetrics lm(legendFont);
        p.setFont(legendFont);

        int i = 0;
        for (const Slice &s : m_slices) {
            int itemY = titleY + i * (lm.height() + 6) + 10;
            p.setPen(Qt::NoPen);
            p.setBrush(s.color);
            p.drawRect(legendX, itemY, 14, 14);
            p.setPen(QColor(40, 40, 40));
            double pct = total > 0 ? s.value / total * 100.0 : 0.0;
            QString text = QString("%1  %2%").arg(s.label).arg(pct, 0, 'f', 1);
            p.drawText(QRect(legendX + 20, itemY, legendW - 20, lm.height()),
                       Qt::AlignLeft | Qt::AlignVCenter, text);
            ++i;
        }
    }
}

QSize PieChart::sizeHint() const
{
    return QSize(260, 220);
}