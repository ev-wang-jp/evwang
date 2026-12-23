#include "dataconverttab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QComboBox>
#include <QPushButton>
#include <QFont>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QXmlStreamWriter>
#include <QXmlStreamReader>
#include <functional>

namespace {

// JSON → XML（对象/数组递归转成简洁结构）
QString jsonToXml(const QByteArray &raw)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
    if (doc.isNull())
        return QString(QStringLiteral("[] JSON 解析失败: %1")).arg(err.errorString());

    QByteArray out;
    QXmlStreamWriter xml(&out);
    xml.setAutoFormatting(true);

    std::function<void(const QString &, const QJsonValue &)> recurse;
    recurse = [&](const QString &tag, const QJsonValue &v) {
        if (v.isObject()) {
            if (tag.isEmpty()) {
                const QJsonObject o = v.toObject();
                for (auto it = o.begin(); it != o.end(); ++it)
                    recurse(it.key(), it.value());
            } else {
                xml.writeStartElement(tag);
                const QJsonObject o = v.toObject();
                for (auto it = o.begin(); it != o.end(); ++it)
                    recurse(it.key(), it.value());
                xml.writeEndElement();
            }
        } else if (v.isArray()) {
            const QJsonArray arr = v.toArray();
            const QString child = tag.isEmpty() ? QStringLiteral("item") : tag;
            for (const QJsonValue &el : arr)
                recurse(child, el);
        } else if (v.isString()) {
            if (!tag.isEmpty())
                xml.writeTextElement(tag, v.toString());
        } else if (v.isDouble()) {
            if (!tag.isEmpty())
                xml.writeTextElement(tag, QString::number(v.toDouble()));
        } else if (v.isBool()) {
            if (!tag.isEmpty())
                xml.writeTextElement(tag, v.toBool() ? QStringLiteral("true")
                                                     : QStringLiteral("false"));
        } else if (v.isNull()) {
            if (!tag.isEmpty())
                xml.writeTextElement(tag, QString());
        }
    };
    recurse(QString(), doc.toVariant().toList().isEmpty()
                          ? QJsonValue(doc.object())
                          : QJsonValue(doc.array()));
    return QString::fromUtf8(out).replace(QStringLiteral("\n\n"), QStringLiteral("\n"));
}

// 简易 CSV 解析（支持逗号分隔与引号转义）
QString jsonToCsv(const QByteArray &raw)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
    if (doc.isNull())
        return QString(QStringLiteral("CSV 导出失败: %1")).arg(err.errorString());

    QStringList rows;
    auto cell = [](const QJsonValue &v) {
        QString s;
        if (v.isString()) s = v.toString();
        else if (v.isDouble()) s = QString::number(v.toDouble());
        else if (v.isBool()) s = v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
        else return QStringLiteral("\"\"");
        if (s.contains(QLatin1Char(',')) || s.contains(QLatin1Char('"'))
                || s.contains(QLatin1Char('\n'))) {
            s.replace(QLatin1Char('"'), QLatin1String("\"\""));
            s = QLatin1Char('"') + s + QLatin1Char('"');
        }
        return s;
    };

    if (doc.isArray()) {
        const QJsonArray arr = doc.array();
        // 表头 = 首元素键
        QStringList header;
        bool headerDone = false;
        for (const QJsonValue &el : arr) {
            if (!el.isObject())
                continue;
            const QJsonObject o = el.toObject();
            if (!headerDone) {
                for (auto it = o.begin(); it != o.end(); ++it)
                    header << it.key();
                rows << header.join(QLatin1Char(','));
                headerDone = true;
            }
            QStringList vals;
            for (auto it = o.begin(); it != o.end(); ++it)
                vals << cell(it.value());
            rows << vals.join(QLatin1Char(','));
        }
    } else if (doc.isObject()) {
        const QJsonObject o = doc.object();
        QStringList vals;
        for (auto it = o.begin(); it != o.end(); ++it)
            vals << cell(it.value());
        rows << vals.join(QLatin1Char(','));
    }
    return rows.isEmpty() ? QStringLiteral("(无可转换的表格数据)") : rows.join(QLatin1Char('\n'));
}

// 简单 XML → JSON
QString xmlToJson(const QByteArray &raw)
{
    QXmlStreamReader xml(raw);
    QJsonArray arr;
    QJsonObject cur;
    QString curTag;

    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            curTag = xml.name().toString();
            cur.insert(curTag, xml.readElementText());
        }
    }
    if (xml.hasError())
        return QString(QStringLiteral("XML 解析失败: %1 行%2列%3"))
                   .arg(xml.errorString()).arg(xml.lineNumber()).arg(xml.columnNumber());
    arr.append(cur);
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Indented));
}

} // namespace

DataConvertTab::DataConvertTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(8);

    // 格式选择栏
    auto *bar = new QHBoxLayout;
    bar->addWidget(new QLabel(QStringLiteral("从:")));
    m_from = new QComboBox;
    m_from->addItems({QStringLiteral("JSON"), QStringLiteral("XML")});
    bar->addWidget(m_from);
    bar->addWidget(new QLabel(QStringLiteral("转")));
    m_to = new QComboBox;
    m_to->addItems({QStringLiteral("XML"), QStringLiteral("CSV"), QStringLiteral("JSON")});
    bar->addWidget(m_to);
    auto *swapB = new QPushButton(QStringLiteral("⇄"));
    bar->addWidget(swapB);
    auto *goB = new QPushButton(QStringLiteral("转换"));
    bar->addWidget(goB);
    bar->addStretch(1);
    root->addLayout(bar);

    // 输入 / 输出
    m_in = new QPlainTextEdit;
    m_in->setPlaceholderText(QStringLiteral("在此粘贴源数据…"));
    m_in->setStyleSheet("QPlainTextEdit{background:#171d24;border:1px solid #2a323b;"
                        "border-radius:8px;padding:8px;color:#dfe6ee;font-family:Consolas;}");
    m_out = new QPlainTextEdit;
    m_out->setReadOnly(true);
    m_out->setStyleSheet(m_in->styleSheet());

    auto *split = new QHBoxLayout;
    split->addWidget(m_in, 1);
    split->addWidget(m_out, 1);
    root->addLayout(split, 1);

    m_status = new QLabel;
    m_status->setStyleSheet("color:#8b95a1;");
    root->addWidget(m_status);

    connect(goB, &QPushButton::clicked, this, &DataConvertTab::convert);
    connect(swapB, &QPushButton::clicked, this, &DataConvertTab::swapSides);
}

void DataConvertTab::swapSides()
{
    // 交换输入输出并将方向取反
    const QString tmp = m_in->toPlainText();
    m_in->setPlainText(m_out->toPlainText());
    m_out->setPlainText(tmp);
    const int fi = m_from->currentIndex();
    m_from->setCurrentIndex(m_to->currentIndex());
    m_to->setCurrentIndex(fi);
    m_status->clear();
}

void DataConvertTab::convert()
{
    const QString src = m_from->currentText();
    const QString dst = m_to->currentText();
    const QByteArray raw = m_in->toPlainText().toUtf8();
    m_out->clear();

    QString result;
    if (src == QStringLiteral("JSON") && dst == QStringLiteral("XML"))
        result = jsonToXml(raw);
    else if (src == QStringLiteral("JSON") && dst == QStringLiteral("CSV"))
        result = jsonToCsv(raw);
    else if (src == QStringLiteral("JSON") && dst == QStringLiteral("JSON"))
        result = QString::fromUtf8(QJsonDocument::fromJson(raw).toJson(QJsonDocument::Indented));
    else if (src == QStringLiteral("XML") && dst == QStringLiteral("JSON"))
        result = xmlToJson(raw);
    else if (src == QStringLiteral("XML") && dst == QStringLiteral("CSV"))
        result = QStringLiteral("暂不支持 XML→CSV，请先转 JSON。");
    else
        result = QStringLiteral("请选择不同的转换方向。");

    m_out->setPlainText(result);
    m_status->setText(QStringLiteral("完成"));
}