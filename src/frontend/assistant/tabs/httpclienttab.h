#ifndef HTTPCLIENTTAB_H
#define HTTPCLIENTTAB_H

#include <QWidget>

class QComboBox;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTextBrowser;
class QCheckBox;
class QNetworkAccessManager;
class QNetworkReply;
class QListWidget;
class QLabel;
class QTableWidget;
class QTableWidgetItem;

// HTTP 请求客户端（轻量 Postman）
class HttpClientTab : public QWidget
{
    Q_OBJECT
public:
    explicit HttpClientTab(QWidget *parent = nullptr);
private slots:
    void send();
    void onReply(QNetworkReply *reply);
private:
    void loadHistory();
    void saveHistory();
    void addHeaderRow(const QString &k = QString(), const QString &v = QString());
    QString headersToText() const;
    void headersFromText(const QString &txt);

    QComboBox *m_method = nullptr;
    QLineEdit *m_url = nullptr;
    QTableWidget *m_headersTable = nullptr;
    QPushButton *m_addHeaderBtn = nullptr;
    QComboBox *m_bodyContentType = nullptr;
    QPlainTextEdit *m_body = nullptr;
    QLineEdit *m_timeout = nullptr;
    QCheckBox *m_json = nullptr;
    QPushButton *m_sendBtn = nullptr;
    QTextBrowser *m_response = nullptr;
    QNetworkAccessManager *m_nam = nullptr;
    QListWidget *m_history = nullptr;
    QLabel *m_hint = nullptr;
    QPushButton *m_saveBtn = nullptr;
};

#endif