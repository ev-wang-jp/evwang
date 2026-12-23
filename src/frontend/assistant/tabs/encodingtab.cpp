#include "encodingtab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPlainTextEdit>
#include <QComboBox>
#include <QPushButton>
#include <QLabel>
#include <QCryptographicHash>
#include <QUrl>
#include <QUuid>
#include <QDateTime>
#include <QByteArray>

EncodingTab::EncodingTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    auto *bar = new QHBoxLayout();
    bar->addWidget(new QLabel("操作:"));
    m_op = new QComboBox();
    m_op->addItems({
        "生成 UUID (v4)",
        "生成 MD5",
        "生成 SHA1",
        "生成 SHA256",
        "生成 SHA512",
        "Base64 编码",
        "Base64 解码",
        "URL 编码",
        "URL 解码",
        "HTML 转义",
        "Hex 编码(UTF-8)",
        "Hex 解码→文本",
        "Hex 解码→二进制字符串",
        "时间戳(秒)→日期",
        "时间戳(毫秒)→日期",
        "当前时间→时间戳(秒)",
        "转大写",
        "转小写",
    });
    bar->addWidget(m_op, 1);
    auto *go = new QPushButton("执行");
    bar->addWidget(go);
    auto *cp = new QPushButton("复制结果");
    bar->addWidget(cp);
    root->addLayout(bar);

    m_input = new QPlainTextEdit();
    m_input->setPlaceholderText("输入待转换内容…");
    m_output = new QPlainTextEdit();
    m_output->setReadOnly(true);
    root->addWidget(m_input, 1);
    root->addWidget(m_output, 1);

    m_status = new QLabel("就绪");
    root->addWidget(m_status);

    connect(go, &QPushButton::clicked, this, &EncodingTab::run);
    connect(cp, &QPushButton::clicked, this, &EncodingTab::copyOutput);
}

void EncodingTab::run()
{
    QString op = m_op->currentText();
    QByteArray in = m_input->toPlainText().toUtf8();
    QString result;
    bool ok = true;

    // 生成/单值类操作：整段处理一次（忽略输入行拆分）
    const bool singleShot = op.startsWith("生成 ") || op == "当前时间→时间戳(秒)";

    auto transform = [&](const QString &line, bool &okRef) -> QString {
        QByteArray lb = line.toUtf8();
        QString r;
        auto hash = [&](QCryptographicHash::Algorithm a) {
            return QString::fromLatin1(QCryptographicHash::hash(lb, a).toHex());
        };
        if (op == "生成 UUID (v4)") r = QUuid::createUuid().toString(QUuid::WithoutBraces);
        else if (op == "生成 MD5") r = hash(QCryptographicHash::Md5);
        else if (op == "生成 SHA1") r = hash(QCryptographicHash::Sha1);
        else if (op == "生成 SHA256") r = hash(QCryptographicHash::Sha256);
        else if (op == "生成 SHA512") r = hash(QCryptographicHash::Sha512);
        else if (op == "Base64 编码") r = QString::fromUtf8(lb.toBase64());
        else if (op == "Base64 解码") {
            QByteArray b = QByteArray::fromBase64(lb);
            if (b.isEmpty() && !lb.isEmpty()) okRef = false;
            else r = QString::fromUtf8(b);
        }
        else if (op == "URL 编码") r = QUrl::toPercentEncoding(line);
        else if (op == "URL 解码") r = QUrl::fromPercentEncoding(lb);
        else if (op == "HTML 转义") r = line.toHtmlEscaped();
        else if (op == "Hex 编码(UTF-8)") r = QString::fromLatin1(lb.toHex());
        else if (op == "Hex 解码→文本") {
            QByteArray b = QByteArray::fromHex(lb);
            if (b.isEmpty() && !lb.isEmpty()) okRef = false;
            else r = QString::fromUtf8(b);
        }
        else if (op == "Hex 解码→二进制字符串") {
            QByteArray b = QByteArray::fromHex(lb);
            if (b.isEmpty() && !lb.isEmpty()) okRef = false;
            for (char ch : b) {
                for (int i = 7; i >= 0; --i)
                    r += (ch & (1 << i)) ? '1' : '0';
            }
        }
        else if (op == "时间戳(秒)→日期") {
            bool num = false; qint64 t = line.trimmed().toLongLong(&num);
            r = num ? QDateTime::fromSecsSinceEpoch(t).toString("yyyy-MM-dd hh:mm:ss")
                    : (okRef = false, QString());
        }
        else if (op == "时间戳(毫秒)→日期") {
            bool num = false; qint64 t = line.trimmed().toLongLong(&num);
            r = num ? QDateTime::fromMSecsSinceEpoch(t).toString("yyyy-MM-dd hh:mm:ss")
                    : (okRef = false, QString());
        }
        else if (op == "当前时间→时间戳(秒)") r = QString::number(QDateTime::currentSecsSinceEpoch());
        else if (op == "转大写") r = line.toUpper();
        else if (op == "转小写") r = line.toLower();
        return r;
    };

    if (singleShot) {
        result = transform(m_input->toPlainText(), ok);
    } else {
        // 多行批量：逐行独立转换后再拼接
        const QStringList lines = m_input->toPlainText().split('\n');
        QStringList out;
        bool allOk = true;
        for (const QString &line : lines) {
            if (line.isEmpty()) { out << ""; continue; }
            bool lineOk = true;
            out << transform(line, lineOk);
            if (!lineOk) allOk = false;
        }
        result = out.join('\n');
        ok = allOk;
    }

    m_output->setPlainText(result);
    m_status->setText(ok ? ("结果 " + QString::number(result.size()) + " 字符")
                         : "输入无效，请检查格式");
}

void EncodingTab::copyOutput()
{
    m_output->selectAll();
    m_output->copy();
}