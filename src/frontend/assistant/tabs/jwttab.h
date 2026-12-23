#ifndef JWTTAB_H
#define JWTTAB_H

#include <QWidget>

class QPlainTextEdit;
class QTextEdit;

// JWT / Token 解码器：xxx.yyy.zzz 解出 header/payload/sign，自动转成人话
class JwtTab : public QWidget
{
    Q_OBJECT
public:
    explicit JwtTab(QWidget *parent = nullptr);
private slots:
    void decode();
    void copyPayload();
private:
    static QString prettyJson(const QString &in);
    static QString remaining(qint64 exp);
    QPlainTextEdit *m_input = nullptr;
    QTextEdit *m_output = nullptr;
};

#endif