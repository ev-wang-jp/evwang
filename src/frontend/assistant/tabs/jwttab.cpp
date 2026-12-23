#include "jwttab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QPushButton>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDateTime>
#include <QGuiApplication>
#include <QClipboard>

namespace {
QString b64urlDecode(const QString &seg, bool &ok)
{
    ok = false;
    QString b64 = seg;
    b64 = b64.replace('-', '+').replace('_', '/');
    while (b64.size() % 4) b64 += '=';
    QByteArray raw = QByteArray::fromBase64(b64.toUtf8());
    ok = true;
    return QString::fromUtf8(raw);
}
}

JwtTab::JwtTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    auto *row = new QHBoxLayout();
    row->addWidget(new QLabel("JWT Token:"));
    root->addLayout(row);

    m_input = new QPlainTextEdit();
    m_input->setPlaceholderText("粘贴 eyJ... .eyJ... .签名（支持完整 token 或单一 JWT payload 段）");
    root->addWidget(m_input, 1);

    auto *bar = new QHBoxLayout();
    auto *dec = new QPushButton("解码");
    auto *cp = new QPushButton("复制 payload");
    bar->addWidget(dec);
    bar->addWidget(cp);
    bar->addStretch();
    root->addLayout(bar);

    m_output = new QTextEdit();
    m_output->setReadOnly(true);
    m_output->setStyleSheet("font-family:Consolas;font-size:12px;");
    root->addWidget(m_output, 2);

    connect(dec, &QPushButton::clicked, this, &JwtTab::decode);
    connect(cp, &QPushButton::clicked, this, &JwtTab::copyPayload);
    connect(m_input, &QPlainTextEdit::textChanged, this, &JwtTab::decode);
}

void JwtTab::decode()
{
    QString t = m_input->toPlainText().trimmed();
    m_output->clear();
    if (t.isEmpty()) return;

    QStringList parts = t.split('.');
    if (parts.size() == 1) {
        // 可能用户只贴了 payload 段
        parts = QStringList{t, "", ""};
    }
    if (parts.size() < 2) {
        m_output->setPlainText("不是合法 JWT（至少应含 header.payload）");
        return;
    }

    bool ok;
    QString header = b64urlDecode(parts.at(0), ok);
    QString payload = b64urlDecode(parts.at(1), ok);
    QStringList lines;
    lines << "===== HEADER =====";
    lines << prettyJson(header);
    lines << "";
    lines << "===== PAYLOAD =====";
    lines << prettyJson(payload);
    lines << "";
    lines << "===== 关键字段解读 =====";
    auto po = QJsonDocument::fromJson(payload.toUtf8()).object();
    if (po.contains("exp")) {
        qint64 exp = po.value("exp").toVariant().toLongLong();
        lines << "exp (过期): " + QDateTime::fromSecsSinceEpoch(exp).toString("yyyy-MM-dd hh:mm:ss") +
                 QString("  [%1 后失效]").arg(remaining(exp));
    }
    if (po.contains("iat"))
        lines << "iat (签发): " + QDateTime::fromSecsSinceEpoch(po.value("iat").toVariant().toLongLong()).toString("yyyy-MM-dd hh:mm:ss");
    for (auto &k : {"sub", "iss", "aud", "jti"}) {
        if (po.contains(QString::fromLatin1(k)))
            lines << QString("%1: %2").arg(k, po.value(QString::fromLatin1(k)).toString());
    }
    if (po.value("role").isString())
        lines << "role: " + po.value("role").toString();

    m_output->setPlainText(lines.join("\n"));
}

void JwtTab::copyPayload()
{
    QString t = m_input->toPlainText().trimmed();
    if (t.isEmpty()) return;
    QStringList parts = t.split('.');
    if (parts.size() < 2) return;
    bool ok;
    QString payload = b64urlDecode(parts.at(1), ok);
    QGuiApplication::clipboard()->setText(payload);
}

QString JwtTab::prettyJson(const QString &in)
{
    auto doc = QJsonDocument::fromJson(in.toUtf8());
    if (doc.isNull()) return in;
    return QString::fromUtf8(doc.toJson(QJsonDocument::Indented));
}

QString JwtTab::remaining(qint64 exp)
{
    qint64 left = exp - QDateTime::currentSecsSinceEpoch();
    if (left <= 0) return "已过期";
    if (left < 3600) return QString("%1 分").arg(left / 60);
    if (left < 86400) return QString("%1 时").arg(left / 3600);
    return QString("%1 天").arg(left / 86400);
}