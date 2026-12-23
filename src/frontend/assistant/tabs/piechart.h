#ifndef PIECHART_H
#define PIECHART_H

#include <QWidget>
#include <QList>
#include <QString>

// 简单的饼图控件，使用 QPainter 手绘，无需额外依赖
class PieChart : public QWidget
{
    Q_OBJECT

public:
    struct Slice {
        QString label;
        double value = 0.0;
        QColor color;
    };

    explicit PieChart(QWidget *parent = nullptr);

    void setTitle(const QString &title);
    void setSlices(const QList<Slice> &slices);
    void setData(const QStringList &labels, const QList<double> &values, const QList<QColor> &colors);

protected:
    void paintEvent(QPaintEvent *event) override;
    QSize sizeHint() const override;

private:
    QString m_title;
    QList<Slice> m_slices;
};

#endif // PIECHART_H