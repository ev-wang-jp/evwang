#ifndef STOCKTAB_H
#define STOCKTAB_H

#include <QWidget>
#include <QSet>

class QTableWidget;
class QLineEdit;
class QComboBox;
class QCheckBox;
class QTimer;
class QNetworkAccessManager;
class QNetworkReply;

// 股市行情 tab：通过新浪财经公开行情接口获取指数/股票/基金实时数据
// （东方财富接口在本机被网络断连，新浪更稳定，故数据源统一用新浪）
class StockTab : public QWidget
{
    Q_OBJECT

public:
    explicit StockTab(QWidget *parent = nullptr);

private slots:
    void queryByInput();
    void refreshAll();
    void onReply(QNetworkReply *reply);
    void loadList();
    void openKLine();
    void loadMoreOnScroll();

private:
    QString inputToSymbol(const QString &text) const;
    QString eastmoneySecid(const QString &sym) const;
    void requestQuotes(const QStringList &symbols);
    void parseQuoteBody(const QByteArray &body);
    void applyQuote(const QString &symbol, const QString &csv);
    void parseListBody(const QByteArray &body, const QString &tag);
    void upsertQuote(int row, const QString &name, const QString &symbol,
                     double price, double chgPct, double chgAmt,
                     double open, double prev, double high, double low,
                     const QString &time);
    void requestListPage(int page);
    int findRow(const QString &symbol) const;

    QNetworkAccessManager *m_nam = nullptr;
    QTableWidget *m_table = nullptr;
    QLineEdit *m_input = nullptr;
    QCheckBox *m_auto = nullptr;
    QComboBox *m_marketSel = nullptr;
    QTimer *m_timer = nullptr;
    QSet<QString> m_pending;   // 进行中(去重)的行情请求符号

    // 市场列表分页
    QString m_listNode;    // 当前市场 node（如 hs_a / sh_a / hk / us）
    int m_listPage = 1;    // 已加载到的页
    int m_listTotal = 0;   // 后端总条数（判断是否还有更多）
};

#endif // STOCKTAB_H