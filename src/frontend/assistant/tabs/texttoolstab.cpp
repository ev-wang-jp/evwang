#include "texttoolstab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSplitter>
#include <QPlainTextEdit>
#include <QComboBox>
#include <QSpinBox>
#include <QPushButton>
#include <QLabel>
#include <QSet>
#include <QRandomGenerator>
#include <algorithm>

TextToolsTab::TextToolsTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    auto *bar = new QHBoxLayout();
    bar->addWidget(new QLabel("操作:"));
    m_op = new QComboBox();
    m_op->addItems({
        "删除重复行(保留首个)", "删除重复行(保留末个)",
        "字典序排序", "数值序排序", "反转行顺序", "随机打乱",
        "删除空行", "压缩连续空行", "删除每行首尾空白",
        "转大写", "转小写", "每行首字母大写",
        "保留前 N 行", "每行加序号", "反转每行内容",
        "文本统计"
    });
    bar->addWidget(m_op, 1);
    bar->addWidget(new QLabel("N:"));
    m_param = new QSpinBox();
    m_param->setRange(1, 1000000);
    m_param->setValue(100);
    bar->addWidget(m_param);
    bar->addWidget(new QLabel("换行:"));
    m_encodeNewline = new QComboBox();
    m_encodeNewline->addItems({"\\n", "\\r\\n", "\\r"});
    bar->addWidget(m_encodeNewline);
    m_go = new QPushButton("执行");
    bar->addWidget(m_go);
    root->addLayout(bar);

    auto *split = new QSplitter(Qt::Vertical);
    m_input = new QPlainTextEdit();
    m_input->setPlaceholderText("在此粘贴文本（每行一条）…");
    m_output = new QPlainTextEdit();
    m_output->setReadOnly(true);
    split->addWidget(m_input);
    split->addWidget(m_output);
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 1);
    root->addWidget(split, 1);

    m_status = new QLabel("就绪");
    root->addWidget(m_status);

    connect(m_go, &QPushButton::clicked, this, &TextToolsTab::process);
}

void TextToolsTab::process()
{
    QString text = m_input->toPlainText();
    text.replace("\r\n", "\n").replace("\r", "\n");
    QStringList lines = text.split('\n');
    // 去掉 split 末端多余空串（当文本以 \n 结尾时）
    if (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
    if (!lines.isEmpty() && lines.first().isEmpty()
        && text.startsWith('\n')) lines.removeFirst();

    const int op = m_op->currentIndex();
    QSet<QString> seen;
    QStringList out;

    switch (op) {
    case 0: // 去重(留首)
        for (const QString &l : lines) { if (seen.contains(l)) continue; seen.insert(l); out << l; }
        break;
    case 1: { // 去重(留末) —— 从后往前扫
        QSet<QString> used;
        for (int i = lines.size() - 1; i >= 0; --i) {
            if (used.contains(lines[i])) continue;
            used.insert(lines[i]); out.append(lines[i]);
        }
        std::reverse(out.begin(), out.end());
        break;
    }
    case 2: out = lines; out.sort(); break;
    case 3: { // 数值序
        out = lines;
        std::sort(out.begin(), out.end(), [](const QString &a, const QString &b){
            bool oka, okb; double da = a.toDouble(&oka), db = b.toDouble(&okb);
            if (oka && okb) return da < db;
            return a < b;
        });
        break;
    }
    case 4: out = lines; std::reverse(out.begin(), out.end()); break;
    case 5: { // 乱序
        out = lines;
        for (int i = out.size() - 1; i > 0; --i) {
            int j = QRandomGenerator::global()->bounded(i + 1);
            std::swap(out[i], out[j]);
        }
        break;
    }
    case 6: for (const QString &l : lines) if (!l.trimmed().isEmpty()) out << l; break;
    case 7: { // 压缩连续空行 -> 单个空行
        bool prevBlank = false;
        for (const QString &l : lines) {
            bool blank = l.trimmed().isEmpty();
            if (blank && prevBlank) continue;
            out << l; prevBlank = blank;
        }
        break;
    }
    case 8: for (const QString &l : lines) out << l.trimmed(); break;
    case 9: for (const QString &l : lines) out << l.toUpper(); break;
    case 10: for (const QString &l : lines) out << l.toLower(); break;
    case 11: for (const QString &l : lines) {
        QString s = l.trimmed();
        if (!s.isEmpty()) s[0] = s[0].toUpper();
        out << s;
    } break;
    case 12: for (int i = 0; i < lines.size() && i < m_param->value(); ++i) out << lines[i]; break;
    case 13: for (int i = 0; i < lines.size(); ++i) out << QString("%1\t%2").arg(i + 1).arg(lines[i]); break;
    case 14: for (const QString &l : lines) { QString r = l; std::reverse(r.begin(), r.end()); out << r; } break;
    case 15: {
        int chars = 0, words = 0, nonEmpty = 0;
        for (const QString &l : lines) {
            chars += l.size();
            if (!l.trimmed().isEmpty()) { ++nonEmpty; words += l.split(' ', Qt::SkipEmptyParts).size(); }
        }
        m_status->setText(QString("行数:%1  非空行:%2  字符:%3  单词:%4")
                          .arg(lines.size()).arg(nonEmpty).arg(chars).arg(words));
        m_output->clear();
        return;
    }
    default: break;
    }

    QString nl = "\n";
    if (m_encodeNewline->currentIndex() == 1) nl = "\r\n";
    else if (m_encodeNewline->currentIndex() == 2) nl = "\r";
    m_output->setPlainText(out.join(nl));
    m_status->setText(QString("输入 %1 行 -> 输出 %2 行").arg(lines.size()).arg(out.size()));
}