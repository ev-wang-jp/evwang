#include "regexptab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QCheckBox>
#include <QPushButton>
#include <QLabel>
#include <QTableWidget>
#include <QHeaderView>
#include <QRegularExpression>
#include <QTextCursor>
#include <QTextCharFormat>
#include <QGuiApplication>
#include <QClipboard>
#include <QComboBox>

RegexpTab::RegexpTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    auto *bar = new QHBoxLayout();
    bar->addWidget(new QLabel("正则:"));
    m_pattern = new QLineEdit();
    m_pattern->setPlaceholderText("e.g. (\\w+)\\s*=\\s*([^;]+);");
    bar->addWidget(m_pattern, 1);

    m_preset = new QComboBox();
    m_preset->setMinimumWidth(150);
    m_preset->addItem("常用预设…", QString());
    m_preset->addItem("IP 地址", "\\b(?:\\d{1,3}\\.){3}\\d{1,3}\\b");
    m_preset->addItem("IPv6", "[0-9a-fA-F]{1,4}(?::[0-9a-fA-F]{1,4}){7}");
    m_preset->addItem("邮箱", "\\b[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\\.[A-Za-z]{2,}\\b");
    m_preset->addItem("URL", "\\bhttps?://[\\w./?&=#%+-]+\\b");
    m_preset->addItem("时间戳(秒)", "\\b\\d{10}\\b");
    m_preset->addItem("时间戳(毫秒)", "\\b\\d{13}\\b");
    m_preset->addItem("中文", "[\\u4e00-\\u9fa5]");
    m_preset->addItem("手机号(中国)", "\\b1[3-9]\\d{9}\\b");
    m_preset->addItem("十六进制颜色", "#[0-9a-fA-F]{6}\\b");
    m_preset->addItem("HTML 标签", "<[^>]+>");
    m_preset->addItem("花括号内容", "\\{[^}]*\\}");
    m_preset->addItem("等号键值", "(\\w+)\\s*=\\s*([^,;]*)[;,]?");
    m_preset->addItem("GUID/UUID", "\\b[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}\\b");
    bar->addWidget(m_preset);

    m_caseSensitive = new QCheckBox("区分大小写");
    m_multiline = new QCheckBox("多行");
    bar->addWidget(m_caseSensitive);
    bar->addWidget(m_multiline);
    auto *cp = new QPushButton("复制匹配");
    bar->addWidget(cp);
    root->addLayout(bar);

    connect(m_preset, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int idx) {
        QString p = m_preset->itemData(idx).toString();
        if (!p.isEmpty()) m_pattern->setText(p);
    });

    auto *mid = new QHBoxLayout();
    m_input = new QPlainTextEdit();
    m_input->setPlaceholderText("在此粘贴待匹配文本…");
    m_output = new QTextEdit();
    m_output->setReadOnly(true);
    mid->addWidget(m_input, 1);
    mid->addWidget(m_output, 1);
    root->addLayout(mid, 2);

    m_groups = new QTableWidget(0, 3);
    m_groups->setHorizontalHeaderLabels({"分组序号", "捕获组内容", "起始位置"});
    m_groups->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_groups->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_groups->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_groups->setEditTriggers(QAbstractItemView::NoEditTriggers);
    root->addWidget(m_groups, 1);

    m_status = new QLabel("就绪");
    root->addWidget(m_status);

    connect(m_pattern, &QLineEdit::textChanged, this, &RegexpTab::evaluate);
    connect(m_input, &QPlainTextEdit::textChanged, this, &RegexpTab::evaluate);
    connect(m_caseSensitive, &QCheckBox::toggled, this, &RegexpTab::evaluate);
    connect(m_multiline, &QCheckBox::toggled, this, &RegexpTab::evaluate);
    connect(cp, &QPushButton::clicked, this, &RegexpTab::copyMatch);
}

void RegexpTab::evaluate()
{
    QString pattern = m_pattern->text();
    QString text = m_input->toPlainText();
    m_output->clear();
    m_groups->setRowCount(0);
    m_input->setExtraSelections({});

    if (pattern.isEmpty()) {
        m_status->setText("就绪（输入正则后实时高亮）");
        return;
    }

    QRegularExpression::PatternOptions opts = QRegularExpression::NoPatternOption;
    if (m_multiline->isChecked()) opts |= QRegularExpression::MultilineOption;
    if (!m_caseSensitive->isChecked()) opts |= QRegularExpression::CaseInsensitiveOption;

    QRegularExpression re(pattern, opts);
    if (!re.isValid()) {
        m_status->setText("正则语法错误: " + re.errorString());
        return;
    }
    m_status->setText("语法有效");

    QString out;
    out.reserve(1024);
    int count = 0;

    // 高亮输入框中所有匹配
    QList<QTextEdit::ExtraSelection> sels;
    QTextCharFormat highlight;
    highlight.setBackground(QColor(255, 220, 120));
    highlight.setForeground(QColor(0x111111));

    auto it = re.globalMatch(text);
    while (it.hasNext()) {
        auto m = it.next();
        count++;
        out += QString("匹配 #%1\t[%2, %3)\t%4\n").arg(count)
                   .arg(m.capturedStart()).arg(m.capturedEnd()).arg(m.captured(0));
        if (!text.isEmpty()) {
            QTextEdit::ExtraSelection s;
            QTextCursor c(m_input->document());
            c.setPosition(m.capturedStart());
            c.setPosition(m.capturedEnd(), QTextCursor::KeepAnchor);
            s.cursor = c;
            s.format = highlight;
            sels.append(s);
        }
        // 分组
        for (int g = 1; g <= m.lastCapturedIndex(); ++g) {
            if (!m.hasCaptured(g)) continue;
            QString cap = m.captured(g);
            int row = m_groups->rowCount();
            m_groups->insertRow(row);
            m_groups->setItem(row, 0, new QTableWidgetItem(QString::number(g)));
            m_groups->setItem(row, 1, new QTableWidgetItem(cap));
            m_groups->setItem(row, 2, new QTableWidgetItem(QString::number(m.capturedStart(g))));
        }
    }

    m_input->setExtraSelections(sels);
    m_status->setText(QString("共 %1 处匹配 / %2 个捕获组").arg(count).arg(m_groups->rowCount()));
    if (!out.isEmpty()) {
        QTextCursor c(m_output->document());
        QTextCharFormat f; f.setForeground(QColor(0x2aa198));
        c.insertText(out, f);
    }
}

void RegexpTab::copyMatch()
{
    QGuiApplication::clipboard()->setText(m_output->toPlainText());
}