#include "mdrender.h"

#include <QStringList>
#include <QRegularExpression>

namespace MdRender {

static QString esc(const QString &s)
{
    QString r = s;
    r.replace('&', "&amp;").replace('<', "&lt;").replace('>', "&gt;");
    return r;
}

// 处理行内：code / 加粗 / 斜体 / 链接
static QString inlineFormat(QString s)
{
    // 先转义原始文本，避免后续生成的 HTML 标签被误转义
    s = esc(s);
    // 行内代码
    static QRegularExpression codeRe("`([^`]+)`");
    s.replace(codeRe, "<code>\\1</code>");
    // 粗体
    static QRegularExpression boldRe("\\*\\*([^*]+)\\*\\*");
    s.replace(boldRe, "<strong>\\1</strong>");
    static QRegularExpression boldRe2("__([^_]+)__");
    s.replace(boldRe2, "<strong>\\1</strong>");
    // 斜体
    static QRegularExpression italRe("(?<![*])\\*([^*\\n]+)\\*");
    s.replace(italRe, "<em>\\1</em>");
    // 链接 [t](u)
    static QRegularExpression linkRe("\\[([^\\]]+)\\]\\(([^)\\s]+)\\)");
    s.replace(linkRe, "<a href=\"\\2\">\\1</a>");
    return s;
}

QString render(const QString &md)
{
    QString md2 = md;
    md2.replace("\r\n", "\n");
    QStringList lines = md2.split('\n');
    QString html;
    bool inCode = false;      // 是否在代码块中
    QString codeLang;         // 代码块语言标签头
    bool inList = false;      // 无序列表
    bool inOList = false;     // 有序列表
    int listCount = 0;
    bool inQuote = false;

    auto closeBlocks = [&]() {
        if (inList) { html += "</ul>\n"; inList = false; }
        if (inOList) { html += "</ol>\n"; inOList = false; }
        if (inQuote) { html += "</blockquote>\n"; inQuote = false; }
    };

    for (const QString &raw : lines) {
        QString line = raw;
        if (!inCode && line.trimmed().startsWith("```")) {
            closeBlocks();
            if (!inCode) {
                inCode = true;
                codeLang = line.trimmed().mid(3).trimmed();
                QString header = codeLang.isEmpty() ? "代码" : codeLang.toHtmlEscaped();
                html += QString("<div style='background:#252526;border:1px solid #3c3c3c;"
                               "border-radius:6px;'><div style='padding:2px 10px;color:#888;"
                               "font-size:12px;border-bottom:1px solid #3c3c3c;'>%1</div>"
                               "<pre style='margin:0;padding:10px;overflow:auto;'>")
                            .arg(header.toHtmlEscaped());
            } else {
                html += "</pre></div>\n";
                inCode = false;
            }
            continue;
        }
        if (inCode) {
            html += esc(line) + "\n";
            continue;
        }

        QString t = line.trimmed();
        if (t.isEmpty()) { closeBlocks(); continue; }

        // 标题
        if (t.startsWith('#')) {
            int n = 0;
            while (n < t.size() && t[n] == '#') ++n;
            if (n <= 6) {
                closeBlocks();
                QString h = t.mid(n); if (h.startsWith(' ')) h.remove(0, 1);
                html += QString("<h%1 style='margin:.5em 0 .3em;'>%2</h%1>\n")
                            .arg(n).arg(inlineFormat(h));
                continue;
            }
        }
        // 分隔线
        if (t == "---" || t == "***" || t == "___") {
            closeBlocks();
            html += "<hr style='border:none;border-top:1px solid #3c3c3c;margin:12px 0;'>\n";
            continue;
        }
        // 引用
        if (t.startsWith('>')) {
            if (!inQuote) { html += "<blockquote style='margin:6px 0;padding:4px 12px;"
                        "border-left:3px solid #4a9eff;color:#b0b0b0;'>"; inQuote = true; }
            html += inlineFormat(t.mid(1)) + "<br>\n";
            continue;
        } else if (inQuote) { html += "</blockquote>\n"; inQuote = false; }

        // 无序列表
        if (t.startsWith("- ") || t.startsWith("* ")) {
            if (!inList) { html += "<ul style='margin:6px 0;padding-left:24px;'>"; inList = true; }
            html += "<li>" + inlineFormat(t.mid(2)) + "</li>\n";
            continue;
        }
        // 有序列表
        QRegularExpression oRe("^\\d+\\.\\s+(.*)$");
        QRegularExpressionMatch om = oRe.match(t);
        if (om.hasMatch()) {
            if (!inOList) { html += "<ol style='margin:6px 0;padding-left:24px;'>"; inOList = true; listCount = 1; }
            html += "<li>" + inlineFormat(om.captured(1)) + "</li>\n";
            continue;
        }

        // 普通段落
        closeBlocks();
        html += "<p>" + inlineFormat(t) + "</p>\n";
    }
    closeBlocks();
    if (inCode) html += "</pre></div>\n";
    return html;
}

QString pageHtml(const QString &body)
{
    return "<!doctype html><html><head><meta charset='utf-8'></head>"
           "<body style='font-family:\"Segoe UI\",\"Microsoft YaHei\",sans-serif;"
           "font-size:14px;line-height:1.6;color:#e6e6e6;background:transparent;"
           "max-width:860px;margin:0 auto;padding:12px 18px;'>"
           + body + "</body></html>";
}

} // namespace MdRender