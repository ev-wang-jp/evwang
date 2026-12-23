#ifndef KLINECHART_H
#define KLINECHART_H

#include <QWidget>
#include <QDialog>
#include <QVector>

class QComboBox;
class QNetworkAccessManager;
class QNetworkReply;
class QLabel;

// 单根 K 线
struct KBar {
    QString date;
    double open = 0, high = 0, low = 0, close = 0, vol = 0;
};

// 自绘 K 线图：蜡烛/均线/成交量，无第三方依赖
class KLineWidget : public QWidget
{
    Q_OBJECT
public:
    explicit KLineWidget(QWidget *parent = nullptr);
    void setData(const QVector<KBar> &d);
    void setTitle(const QString &t) { m_title = t; update(); }
protected:
    void paintEvent(QPaintEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;
private:
    double maValue(int n, int idx) const;
    QVector<KBar> m_bars;
    QString m_title;
    int m_hover = -1;
};

// 弹窗：拉取 K 线数据，供周期切换
class KLineDialog : public QDialog
{
    Q_OBJECT
public:
    explicit KLineDialog(QWidget *parent = nullptr);
    void openStock(const QString &secid, const QString &name);
private slots:
    void load();
    void onReply(QNetworkReply *reply);
private:
    QString m_secid;
    QNetworkAccessManager *m_nam = nullptr;
    QComboBox *m_period = nullptr;
    QLabel *m_hint = nullptr;
    KLineWidget *m_chart = nullptr;
};

#endif // KLINECHART_H