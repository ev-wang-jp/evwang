#include "formattab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPlainTextEdit>
#include <QComboBox>
#include <QPushButton>
#include <QLabel>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>

FormatTab::FormatTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    auto *bar = new QHBoxLayout();
    bar->addWidget(new QLabel("操作:"));
    m_op = new QComboBox();
    m_op->addItems({"JSON 格式化(2空格)", "JSON 格式化(4空格)", "JSON 压缩", "JSON 转义",
                    "JSON 反转义", "XML 格式化", "SQL 格式化(简单)"});
    bar->addWidget(m_op, 1);
    auto *go = new QPushButton("执行");
    bar->addWidget(go);
    auto *cp = new QPushButton("复制结果");
    bar->addWidget(cp);
    root->addLayout(bar);

    m_input = new QPlainTextEdit();
    m_input->setPlaceholderText("粘贴 JSON / XML / 文本…");
    m_output = new QPlainTextEdit();
    m_output->setReadOnly(true);
    root->addWidget(m_input, 2);
    root->addWidget(m_output, 2);

    m_status = new QLabel("就绪");
    root->addWidget(m_status);

    connect(go, &QPushButton::clicked, this, &FormatTab::run);
    connect(cp, &QPushButton::clicked, this, &FormatTab::copyOutput);
}

// 简易 XML 缩进格式化（容错：标签保持原样，仅重排缩进）
static QString xmlFormat(const QString &src)
{
    QString out;
    int indent = 0;
    // 折叠标签与文本
    const QRegularExpression tagRe("<[^>]+>");
    int lastPos = 0;
    bool inDeclOrCdata = false;
    auto emitLine = [&](int depth, QString content) {
        out += QString(depth, QLatin1Char(' ')) + content.trimmed() + "\n";
    };
    (void)inDeclOrCdata;
    QRegularExpressionMatchIterator it = tagRe.globalMatch(src);
    QString textBuf;
    auto flushText = [&]() {
        if (!textBuf.trimmed().isEmpty())
            emitLine(indent, textBuf.trimmed());
        textBuf.clear();
    };
    while (it.hasNext()) {
        auto m = it.next();
        textBuf += src.mid(lastPos, m.capturedStart() - lastPos);
        flushText();
        QString tag = m.captured(0);
        if (tag.startsWith("<!--")) { emitLine(indent, tag); }
        else if (tag.startsWith("<?") || tag.startsWith("<!") ) emitLine(indent, tag);
        else if (tag.startsWith("</")) { indent = qMax(0, indent - 2); emitLine(indent, tag); }
        else if (tag.endsWith("/>")) emitLine(indent, tag);
        else { emitLine(indent, tag); indent += 2; }
        lastPos = m.capturedEnd();
    }
    textBuf += src.mid(lastPos);
    flushText();
    return out;
}

// 简单 SQL 关键字换行（粗略但实用）
static QString sqlFormat(const QString &src)
{
    QString s = src.trimmed();
    QStringList kws = {"select", "from", "where", "join", "left join", "right join",
                       "inner join", "group by", "order by", "having", "limit",
                       "union", "values", "and", "or", "set", "insert into", "update"};
    for (const QString &kw : kws) {
        QRegularExpression re("\\b" + kw + "\\b", QRegularExpression::CaseInsensitiveOption);
        s.replace(re, "\n" + kw.toUpper() + " ");
    }
    // 逗号跟随换行
    QRegularExpression commaRe(",(?!\\s*\\n)");
    s.replace(commaRe, ",\n    ");
    return s;
}

void FormatTab::run()
{
    QString op = m_op->currentText();
    QString src = m_input->toPlainText();
    QString result;
    QString status = "完成";

    if (op.startsWith("JSON")) {
        QJsonParseError err;
        QJsonDocument doc = QJsonDocument::fromJson(src.toUtf8(), &err);
        if (err.error != QJsonParseError::NoError) {
            status = "JSON 解析错误: " + err.errorString();
        } else if (op.contains("压缩")) {
            result = QString::fromUtf8(doc.toJson(QJsonDocument::Compact));
        } else if (op.contains("转义")) {
            result = src; result.replace('\\', "\\\\").replace('"', "\\\"")
                            .replace('\n', "\\n").replace('\t', "\\t");
            status = "已完成 JSON 转义";
        } else {
            // 反转义
            if (op.contains("反转义")) {
                QString t = src; t.replace("\\n", "\n").replace("\\t", "\t")
                                  .replace("\\\"", "\"").replace("\\\\", "\\");
                result = t;
                status = "已完成 JSON 反转义";
            } else {
                int indent = op.contains("4空格") ? 4 : 2;
                result = QString::fromUtf8(doc.toJson(QJsonDocument::Indented));
                // QJsonDocument Indented 固定 4 空格，2 空格时手动减半
                if (indent == 2) {
                    QString out; int last = 0;
                    QRegularExpression re("\n +");
                    auto it = re.globalMatch(result);
                    QRegularExpressionMatch mm;
                    while (it.hasNext()) {
                        mm = it.next();
                        out += result.mid(last, mm.capturedStart(0) - last);
                        QString sp = mm.captured(0);
                        sp = sp.left(sp.size() - sp.size() / 2);
                        out += "\n" + sp;
                        last = mm.capturedStart(0) + mm.capturedLength(0);
                    }
                    out += result.mid(last);
                    result = out;
                }
            }
        }
    }
    else if (op.startsWith("XML")) {
        result = xmlFormat(src);
    }
    else if (op.startsWith("SQL")) {
        result = sqlFormat(src);
    }

    m_output->setPlainText(result);
    m_status->setText(status);
}

void FormatTab::copyOutput()
{
    m_output->selectAll();
    m_output->copy();
}