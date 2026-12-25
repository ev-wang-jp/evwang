#include "difftab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSplitter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QLabel>
#include <QComboBox>
#include <QCheckBox>
#include <QFrame>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QColor>
#include <QFont>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextCharFormat>
#include <algorithm>
#include <vector>

namespace {
const int MAX_DIFF = 400;      // 文本单侧行数上限，超出退化为朴素比对（防 LCS 矩阵过大）
const int MAX_HEX_ROWS = 200000; // 二进制展示最大行数(安全上限)
const qint64 MAX_RAW = 4LL * 1024 * 1024;       // 单个文件读取上限 4MB，防大文件卡主线程
const qint64 PREVIEW_BYTES = 256LL * 1024;      // 文本编辑框预览字节上限 256KB
const int PREVIEW_LINES = 3000;                  // 文本编辑框预览行数上限，防 QPlainTextEdit 布局卡死
const int PREVIEW_LINE_LEN = 2000;               // 单行预览字符上限，防超长行(压缩JSON等)卡死布局
const int MAX_RESULT_ROWS = 20000;               // 单次对比展示的差异行数上限

// 带行哈希的行集合，加速相等判断（hash 命中后再比原文）
struct Lines {
    QStringList text;
    QList<quint64> hash;
    Lines() = default;
    explicit Lines(const QStringList &t) : text(t) {
        hash.reserve(t.size());
        for (const QString &s : t) hash.append(qHash(s));
    }
    int size() const { return text.size(); }
    QString at(int i) const { return text.at(i); }
    bool same(int i, int j) const { return hash[i] == hash[j] && text[i] == text[j]; }
};

struct DiffOp { int aIdx = -1; int bIdx = -1; };
using Ops = QList<DiffOp>;
}

// 中间差分区 LCS 对齐
static void diffCore(const Lines &A, const Lines &B, int lo, int ah, int bh, Ops &out)
{
    const int n = ah - lo, m = bh - lo;
    if (n > MAX_DIFF || m > MAX_DIFF) { // 超大差分区：朴素配对，保证速度
        for (int i = lo; i < ah; ++i) out.append({i, -1});
        for (int j = lo; j < bh; ++j) out.append({-1, j});
        return;
    }
    std::vector<std::vector<int>> dp(n + 1, std::vector<int>(m + 1, 0));
    for (int i = 1; i <= n; ++i)
        for (int j = 1; j <= m; ++j)
            dp[i][j] = A.same(lo + i - 1, lo + j - 1)
                       ? dp[i - 1][j - 1] + 1
                       : std::max(dp[i - 1][j], dp[i][j - 1]);
    Ops tmp;
    int i = n, j = m;
    while (i > 0 && j > 0) {
        if (A.same(lo + i - 1, lo + j - 1)) {
            tmp.prepend({lo + i - 1, lo + j - 1}); --i; --j;
        } else if (dp[i - 1][j] >= dp[i][j - 1]) {
            --i; tmp.prepend({lo + i, -1});
        } else {
            --j; tmp.prepend({-1, lo + j});
        }
    }
    while (i > 0) { --i; tmp.prepend({lo + i, -1}); }
    while (j > 0) { --j; tmp.prepend({-1, lo + j}); }
    out += tmp;
}

// 跳过公共前后缀后，对中间差异区做对齐
static void diffRows(const Lines &A, const Lines &B, Ops &out)
{
    int s = 0;
    while (s < A.size() && s < B.size() && A.at(s) == B.at(s)) ++s;
    int ae = A.size(), be = B.size();
    while (ae > s && be > s && A.at(ae - 1) == B.at(be - 1)) { --ae; --be; }

    // 公共前缀行：作为相同操作加入（修复"文件相同就消失"的 bug）
    for (int i = 0; i < s; ++i) out.append({i, i});

    // 中间差异区
    diffCore(A, B, s, ae, be, out);

    // 公共后缀行：A[ae] 对应 B[be]，依次往后
    for (int i = ae; i < A.size(); ++i) out.append({i, be + (i - ae)});
}

// 渲染行：kind 0 相同，1 修改，2 仅左(删除)，3 仅右(新增)
struct RenderRow { int kind = 0; QString L; QString R; int ln = -1; int rn = -1; };

// 把对齐操作序列聚合成“相同/修改/仅左/仅右”渲染行。
// 相邻的“仅左”块 + “仅右”块按行配对成“修改”，两侧内容都会保留，
// 保证左右两侧都完整显示、只是差异处着色 + 中间槽标记。
static QVector<RenderRow> buildRows(const Lines &A, const Lines &B, const Ops &ops)
{
    QVector<RenderRow> out;
    const int n = ops.size();
    int i = 0;
    while (i < n) {
        const DiffOp &op = ops[i];
        if (op.aIdx >= 0 && op.bIdx >= 0) {
            out.append({0, A.at(op.aIdx), B.at(op.bIdx), op.aIdx + 1, op.bIdx + 1});
            ++i; continue;
        }
        QStringList Ll; QList<int> Ln;
        while (i < n && ops[i].bIdx < 0) { Ll << A.at(ops[i].aIdx); Ln << ops[i].aIdx + 1; ++i; }
        QStringList Rr; QList<int> Rn;
        while (i < n && ops[i].aIdx < 0) { Rr << B.at(ops[i].bIdx); Rn << ops[i].bIdx + 1; ++i; }
        const int p = qMin(Ll.size(), Rr.size());
        for (int k = 0; k < p; ++k) out.append({1, Ll[k], Rr[k], Ln[k], Rn[k]});
        for (int k = p; k < Ll.size(); ++k) out.append({2, Ll[k], QString(), Ln[k], -1});
        for (int k = p; k < Rr.size(); ++k) out.append({3, QString(), Rr[k], -1, Rn[k]});
    }
    return out;
}

// ===== 词级高亮：把修改行内不同的词单独着色（Beyond Compare 核心体验）=====
// 把字符串拆成 token 序列：连续 [alnum] 为一个词，其余字符各自成 token
struct Token { QString text; int start; }; // start = 该 token 在原串的起始字符位置
static QVector<Token> tokenize(const QString &s)
{
    QVector<Token> toks;
    int i = 0, n = s.size();
    while (i < n) {
        int j = i;
        if (s[i].isLetterOrNumber()) {
            while (j < n && s[j].isLetterOrNumber()) ++j;
        } else {
            j = i + 1; // 非 alnum：单字符 token
        }
        toks.append({s.mid(i, j - i), i});
        i = j;
    }
    return toks;
}

// 返回每侧需要高亮的字符 [start, end) 区间列表
static void wordDiff(const QString &a, const QString &b,
                     QVector<QPair<int,int>> &hlA, QVector<QPair<int,int>> &hlB)
{
    const QVector<Token> ta = tokenize(a);
    const QVector<Token> tb = tokenize(b);
    const int na = ta.size(), nb = tb.size();
    if (na > 400 || nb > 400) return; // 防爆，词太多就整行高亮

    // token 文本比较（可选忽略大小写）
    auto eq = [&](int i, int j) {
        return ta[i].text.compare(tb[j].text, Qt::CaseInsensitive) == 0;
    };

    std::vector<std::vector<int>> dp(na + 1, std::vector<int>(nb + 1, 0));
    for (int i = 1; i <= na; ++i)
        for (int j = 1; j <= nb; ++j)
            dp[i][j] = eq(i - 1, j - 1) ? dp[i-1][j-1] + 1 : std::max(dp[i-1][j], dp[i][j-1]);

    // 回溯：找出不匹配的 token
    int i = na, j = nb;
    QVector<bool> keepA(na, false), keepB(nb, false);
    while (i > 0 && j > 0) {
        if (eq(i - 1, j - 1)) { keepA[i-1] = true; keepB[j-1] = true; --i; --j; }
        else if (dp[i-1][j] >= dp[i][j-1]) --i;
        else --j;
    }
    for (int k = 0; k < na; ++k)
        if (!keepA[k]) hlA.append({ta[k].start, ta[k].start + ta[k].text.size()});
    for (int k = 0; k < nb; ++k)
        if (!keepB[k]) hlB.append({tb[k].start, tb[k].start + tb[k].text.size()});
}

// 把多行文本 + 逐行背景写入一个 pane；
// wordHl 可选：每行内需要高亮的字符 [start,end) 区间（词级 diff）
static void fillPane(QPlainTextEdit *view, const QStringList &texts,
                     const QVector<QColor> &bgs,
                     const QVector<QVector<QPair<int,int>>> *wordHl = nullptr,
                     const QColor *hlColor = nullptr)
{
    QTextDocument *doc = view->document();
    doc->clear();
    doc->setMaximumBlockCount(-1);
    QTextCursor cur(doc);
    cur.beginEditBlock();
    const int n = texts.size();
    for (int i = 0; i < n; ++i) {
        if (i > 0) cur.insertBlock();
        if (i < bgs.size() && bgs[i].isValid()) {
            QTextBlockFormat bf;
            bf.setBackground(bgs[i]);
            cur.mergeBlockFormat(bf);
        }
        // 词级高亮：分段插入，高亮区间用更深的 charFormat 背景
        const bool hasHl = wordHl && i < wordHl->size() && !(*wordHl)[i].isEmpty() && hlColor;
        if (hasHl) {
            const auto &spans = (*wordHl)[i];
            int pos = 0;
            for (const auto &sp : spans) {
                if (sp.first > pos) cur.insertText(texts[i].mid(pos, sp.first - pos));
                QTextCharFormat cf;
                cf.setBackground(*hlColor);
                cur.setCharFormat(cf);
                cur.insertText(texts[i].mid(sp.first, sp.second - sp.first));
                cur.setCharFormat(QTextCharFormat());
                pos = sp.second;
            }
            if (pos < texts[i].size()) cur.insertText(texts[i].mid(pos));
        } else {
            cur.insertText(texts[i]);
        }
    }
    cur.endEditBlock();
}

// 用纯文本(行号/标记槽)填充，速度快
static void fillPanePlain(QPlainTextEdit *view, const QStringList &texts)
{
    view->setPlainText(texts.join('\n'));
}

// 16 字节一行的十六进制转储
static QVector<QString> hexDump(const QByteArray &b)
{
    QVector<QString> rows;
    int i = 0;
    while (i < b.size() && rows.size() < MAX_HEX_ROWS) {
        const QByteArray chunk = b.mid(i, 16);
        QString hex;
        for (int k = 0; k < chunk.size(); ++k)
            hex += (k ? " " : QString()) +
                   QStringLiteral("%1").arg(uchar(chunk[k]), 2, 16, QLatin1Char('0')).toUpper();
        for (int k = chunk.size(); k < 16; ++k) hex += "   ";
        QString ascii;
        for (char c : chunk)
            ascii += (c >= 32 && c < 127) ? QChar(c) : QLatin1Char('.');
        rows.append(QStringLiteral("%1  %2  %3")
                        .arg(i, 8, 16, QLatin1Char('0')).toUpper() + "  " + hex + "  " + ascii);
        i += 16;
    }
    if (b.size() > 0 && rows.size() >= MAX_HEX_ROWS)
        rows.append(QStringLiteral("… （内容过大，仅展示前 %1 行）").arg(MAX_HEX_ROWS));
    return rows;
}

DiffTab::DiffTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    auto *bar = new QHBoxLayout();
    bar->addWidget(new QLabel("左(基准)"));
    m_leftOpen = new QPushButton("打开文件…");
    bar->addWidget(m_leftOpen);
    bar->addSpacing(12);
    bar->addWidget(new QLabel("右(对比)"));
    m_rightOpen = new QPushButton("打开文件…");
    bar->addWidget(m_rightOpen);
    bar->addSpacing(12);
    bar->addWidget(new QLabel("模式:"));
    m_mode = new QComboBox();
    m_mode->addItems({"文本（行对比）", "二进制（十六进制）"});
    bar->addWidget(m_mode);
    bar->addSpacing(8);
    m_ignoreSpace = new QCheckBox("忽略空白");
    m_ignoreCase = new QCheckBox("忽略大小写");
    m_onlyDiff = new QCheckBox("仅显示差异");
    bar->addWidget(m_ignoreSpace);
    bar->addWidget(m_ignoreCase);
    bar->addWidget(m_onlyDiff);
    bar->addStretch();
    m_prevBtn = new QPushButton("↑ 上一处");
    m_nextBtn = new QPushButton("下一处 ↓");
    bar->addWidget(m_prevBtn);
    bar->addWidget(m_nextBtn);
    m_go = new QPushButton("比较");
    bar->addWidget(m_go);
    root->addLayout(bar);

    // 布局对标 Beyond Compare：左行号 | 左正文 | 差异条 | 右正文 | 右行号
    auto *split = new QSplitter(Qt::Horizontal);
    split->setChildrenCollapsible(false);
    split->setHandleWidth(1);
    split->setStyleSheet("QSplitter::handle{background:#2a2f36;}");

    auto makeNo = [this](bool left) {
        auto *no = new QPlainTextEdit();
        no->setReadOnly(true);
        no->setLineWrapMode(QPlainTextEdit::NoWrap);
        no->setFixedWidth(42);
        no->setFocusPolicy(Qt::NoFocus);
        no->setStyleSheet("QPlainTextEdit{background:#1a1e23;color:#6a7380;"
                          "border:none;border-right:1px solid #2a2f36;padding:0px;margin:0px;}");
        no->document()->setDefaultStyleSheet("p{margin:0px;padding:0px;}");
        if (left) m_leftNo = no; else m_rightNo = no;
        return no;
    };
    auto makeView = [this](bool left) {
        auto *view = new QPlainTextEdit();
        view->setLineWrapMode(QPlainTextEdit::NoWrap);
        view->setStyleSheet("QPlainTextEdit{background:#14181d;color:#d0d8e0;"
                            "border:none;padding:0px 8px;margin:0px;}");
        view->document()->setDefaultStyleSheet("p{margin:0px;padding:0px;}");
        if (left) m_leftView = view; else m_rightView = view;
        return view;
    };

    QPlainTextEdit *lno = makeNo(true);
    QPlainTextEdit *lview = makeView(true);

    // 中间差异标记条
    m_gutter = new QPlainTextEdit();
    m_gutter->setReadOnly(true);
    m_gutter->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_gutter->setFixedWidth(16);
    m_gutter->setFocusPolicy(Qt::NoFocus);
    m_gutter->setStyleSheet("QPlainTextEdit{background:#1a1e23;color:#9a9a9a;"
                            "border:none;border-left:1px solid #2a2f36;border-right:1px solid #2a2f36;"
                            "padding:0px;margin:0px;}");
    m_gutter->document()->setDefaultStyleSheet("p{margin:0px;padding:0px;}");

    QPlainTextEdit *rview = makeView(false);
    QPlainTextEdit *rno = makeNo(false);

    split->addWidget(lno);      // 0 左行号
    split->addWidget(lview);     // 1 左正文
    split->addWidget(m_gutter);  // 2 差异条
    split->addWidget(rview);     // 3 右正文
    split->addWidget(rno);       // 4 右行号
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setStretchFactor(2, 0);
    split->setStretchFactor(3, 1);
    split->setStretchFactor(4, 0);

    QFont mono("Consolas", 10);
    mono.setStyleHint(QFont::Monospace);
    m_leftNo->setFont(mono);
    m_rightNo->setFont(mono);
    m_leftView->setFont(mono);
    m_rightView->setFont(mono);
    m_gutter->setFont(mono);

    root->addWidget(split, 1);

    m_status = new QLabel("就绪");
    root->addWidget(m_status);

    connect(m_leftOpen, &QPushButton::clicked, this, &DiffTab::openLeft);
    connect(m_rightOpen, &QPushButton::clicked, this, &DiffTab::openRight);
    connect(m_go, &QPushButton::clicked, this, &DiffTab::compare);
    connect(m_nextBtn, &QPushButton::clicked, this, &DiffTab::nextDiff);
    connect(m_prevBtn, &QPushButton::clicked, this, &DiffTab::prevDiff);

    // 联动滚动：内容左右互相同步，行号与中间槽跟随左内容
    connect(m_leftView->verticalScrollBar(), &QScrollBar::valueChanged,
            m_rightView->verticalScrollBar(), &QScrollBar::setValue);
    connect(m_rightView->verticalScrollBar(), &QScrollBar::valueChanged,
            m_leftView->verticalScrollBar(), &QScrollBar::setValue);
    connect(m_leftView->verticalScrollBar(), &QScrollBar::valueChanged,
            m_leftNo->verticalScrollBar(), &QScrollBar::setValue);
    connect(m_rightView->verticalScrollBar(), &QScrollBar::valueChanged,
            m_rightNo->verticalScrollBar(), &QScrollBar::setValue);
    connect(m_leftView->verticalScrollBar(), &QScrollBar::valueChanged,
            m_gutter->verticalScrollBar(), &QScrollBar::setValue);
    connect(m_gutter->verticalScrollBar(), &QScrollBar::valueChanged,
            m_leftView->verticalScrollBar(), &QScrollBar::setValue);
}

QByteArray DiffTab::readRaw(const QString &path) const
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return QByteArray();
    return file.read(MAX_RAW); // 最多读前 64MB，避免大文件把主线程卡死
}

QString DiffTab::decodeBytes(const QByteArray &raw) const
{
    const QString u = QString::fromUtf8(raw);
    if (!u.contains(QChar::ReplacementCharacter)) return u;
    return QString::fromLocal8Bit(raw); // UTF-8 解码失败，退回本机本地编码
}

// 生成安全的预览文本：同时限字节与限行，避免 QPlainTextEdit 渲染超大文档卡死主线程
void DiffTab::setPreviewText(QPlainTextEdit *view, const QByteArray &raw)
{
    QByteArray part = raw;
    if (part.size() > PREVIEW_BYTES) part = part.left(PREVIEW_BYTES);

    QString s = decodeBytes(part);
    s.replace("\r\n", "\n").replace('\r', '\n');
    QStringList lines = s.split('\n');

    bool cut = false;
    if (lines.size() > PREVIEW_LINES) {
        lines = lines.mid(0, PREVIEW_LINES);
        cut = true;
    }
    // 截断超长行（压缩JSON/minified JS 单行可能几十KB，QPlainTextEdit 布局会卡死）
    bool lineCut = false;
    for (QString &ln : lines) {
        if (ln.size() > PREVIEW_LINE_LEN) {
            ln = ln.left(PREVIEW_LINE_LEN) + QStringLiteral(" …[行过长已截断]");
            lineCut = true;
        }
    }
    QString text = lines.join('\n');
    if (cut)
        text += QStringLiteral("\n… 内容过大，仅展示前 %1 行，其余请用“比较”查看差异").arg(PREVIEW_LINES);
    if (lineCut)
        text += QStringLiteral("\n… 部分行过长已截断显示，完整内容请用“比较”");

    // 硬性限制文档块数，防止布局阶段 block 数量膨胀
    view->document()->setMaximumBlockCount(PREVIEW_LINES + 2);
    view->setPlainText(text);
}

void DiffTab::loadInto(int side)
{
    const bool isLeft = side == 0;
    QPlainTextEdit *view = isLeft ? m_leftView : m_rightView;
    const QString &path = isLeft ? m_leftPath : m_rightPath;
    QByteArray &raw = isLeft ? m_leftRaw : m_rightRaw;
    const QString who = isLeft ? "左" : "右";

    QFileInfo info(path);
    const qint64 sz = info.size();

    // 大文件：预览框直接显示占位提示，跳过 decode/setPlainText，避免主线程卡死
    // raw 仍然读取（限 MAX_RAW），供后续“比较”使用
    if (sz > PREVIEW_BYTES) {
        raw = readRaw(path);
        view->document()->setMaximumBlockCount(10);
        view->setPlainText(QStringLiteral(
            "文件较大（%1 字节）\n\n"
            "已载入路径，预览已禁用以防界面卡顿。\n"
            "请点击下方「比较」按钮查看差异结果。\n\n"
            "路径：%2").arg(sz).arg(path));
        resetScroll();
        m_status->setText(QString("%1文件已载入：%2 字节（%3 MB），预览已禁用，点「比较」查看差异")
            .arg(who).arg(sz).arg(sz / 1024 / 1024));
        return;
    }

    raw = readRaw(path);

    setPreviewText(view, raw);
    resetScroll();

    QString msg = QString("%1文件已载入：%2 字节，预览 %3 行")
                      .arg(who).arg(sz).arg(view->blockCount());
    if (sz > MAX_RAW)
        msg += QStringLiteral("。超过读取上限，已限读前 4MB；二进制对比仅覆盖前段");
    m_status->setText(msg);
}

void DiffTab::resetScroll()
{
    m_leftView->verticalScrollBar()->setValue(0);
    m_rightView->verticalScrollBar()->setValue(0);
    m_leftNo->verticalScrollBar()->setValue(0);
    m_rightNo->verticalScrollBar()->setValue(0);
    m_gutter->verticalScrollBar()->setValue(0);
    m_leftView->horizontalScrollBar()->setValue(0);
    m_rightView->horizontalScrollBar()->setValue(0);
}

void DiffTab::openLeft()
{
    QString f = QFileDialog::getOpenFileName(this, "选择左文件");
    if (f.isEmpty()) return;
    m_leftPath = f;
    loadInto(0);
}

void DiffTab::openRight()
{
    QString f = QFileDialog::getOpenFileName(this, "选择右文件");
    if (f.isEmpty()) return;
    m_rightPath = f;
    loadInto(1);
}

void DiffTab::compare()
{
    if (m_mode->currentIndex() == 1) compareBinary();
    else compareText();
    resetScroll();
}

void DiffTab::compareText()
{
    auto toLines = [](const QString &t) {
        QString x = t;
        x.replace("\r\n", "\n").replace("\r", "\n");
        QStringList ls = x.split('\n');
        if (!ls.isEmpty() && ls.last().isEmpty()) ls.removeLast();
        return ls;
    };
    // 优先用已打开文件的完整字节（预览框可能被截断），否则用编辑框当前文本
    const QByteArray lr = !m_leftRaw.isNull()
        ? m_leftRaw : m_leftView->toPlainText().toUtf8();
    const QByteArray rr = !m_rightRaw.isNull()
        ? m_rightRaw : m_rightView->toPlainText().toUtf8();

    const bool igSpace = m_ignoreSpace && m_ignoreSpace->isChecked();
    const bool igCase = m_ignoreCase && m_ignoreCase->isChecked();
    const bool onlyDiff = m_onlyDiff && m_onlyDiff->isChecked();

    // 规范化一行用于比较（显示仍用原文）
    auto norm = [&](const QString &s) -> QString {
        QString x = s;
        if (igSpace) { x = x.simplified(); x.remove(' '); }
        if (igCase) x = x.toLower();
        return x;
    };

    const QStringList origA = toLines(decodeBytes(lr));
    const QStringList origB = toLines(decodeBytes(rr));
    QStringList normA, normB;
    for (const QString &s : origA) normA << norm(s);
    for (const QString &s : origB) normB << norm(s);

    const Lines A(normA);
    const Lines B(normB);

    Ops ops;
    diffRows(A, B, ops);
    QVector<RenderRow> rows = buildRows(A, B, ops);
    // buildRows 用的是规范化文本，把显示文本换回原文
    for (auto &r : rows) {
        if (r.kind == 0 || r.kind == 1) {
            if (r.ln >= 1) r.L = origA.value(r.ln - 1);
            if (r.rn >= 1) r.R = origB.value(r.rn - 1);
        } else if (r.kind == 2 && r.ln >= 1) {
            r.L = origA.value(r.ln - 1);
        } else if (r.kind == 3 && r.rn >= 1) {
            r.R = origB.value(r.rn - 1);
        }
    }

    // 仅显示差异：过滤相同行
    if (onlyDiff) {
        QVector<RenderRow> filtered;
        for (const auto &r : rows) if (r.kind != 0) filtered << r;
        rows = filtered;
    }

    int same = 0, chg = 0, del = 0, add = 0;
    for (const RenderRow &r : rows) {
        if (r.kind == 0) same++;
        else if (r.kind == 1) chg++;
        else if (r.kind == 2) del++;
        else add++;
    }

    // 深色主题红绿标记（同编号对比）：修改=黄，仅左=红，仅右=绿
    const QColor chgBg(0x4A, 0x3A, 0x16);
    const QColor delBg(0x47, 0x28, 0x2A);
    const QColor addBg(0x1E, 0x3D, 0x2A);
    const QColor blankBg(0x3A, 0x41, 0x4B);
    const QColor gDel(0xD0, 0x34, 0x2C);
    const QColor gAdd(0x2E, 0x9E, 0x4F);
    const QColor gChg(0xE0, 0xA0, 0x40);
    const QColor hlWordL(0x80, 0x40, 0x20); // 词级高亮左侧（更深橙红）
    const QColor hlWordR(0x20, 0x60, 0x30); // 词级高亮右侧（更深绿）

    QStringList lt, rt, lnums, rnums, gchars;
    QVector<QColor> lbg, rbg, gcol;
    QVector<QVector<QPair<int,int>>> hlL, hlR; // 每行的词高亮区间
    m_diffKinds.clear();

    const int renderCount = qMin(rows.size(), MAX_RESULT_ROWS);
    // 行号右对齐：统一宽度，1位数前面补空格，紧贴正文
    const int lnW = QString::number(qMax(1, A.size())).length();
    const int rnW = QString::number(qMax(1, B.size())).length();
    for (int k = 0; k < renderCount; ++k) {
        const RenderRow &r = rows[k];
        lt << r.L; rt << r.R;
        lnums << (r.ln >= 0 ? QStringLiteral("%1").arg(r.ln, lnW) : QString());
        rnums << (r.rn >= 0 ? QStringLiteral("%1").arg(r.rn, rnW) : QString());
        m_diffKinds << r.kind;

        QVector<QPair<int,int>> wl, wr;
        QColor lb, rb, gg; QChar gc = QLatin1Char(' ');
        switch (r.kind) {
        case 1:
            lb = chgBg; rb = chgBg; gc = QLatin1Char('|'); gg = gChg;
            break;
        case 2: lb = delBg; rb = blankBg; gc = QLatin1Char('<'); gg = gDel; break;
        case 3: lb = blankBg; rb = addBg; gc = QLatin1Char('>'); gg = gAdd; break;
        default: lb = QColor(); rb = QColor(); break;
        }
        lbg << lb; rbg << rb; gchars << QString(gc); gcol << gg;
        hlL << wl; hlR << wr;
    }
    if (rows.size() > renderCount) {
        lt << QStringLiteral("… 差异过多，仅展示前 %1 行").arg(renderCount);
        rt << QString(); lnums << QString(); rnums << QString(); gchars << QStringLiteral("…");
        lbg << blankBg; rbg << blankBg; gcol << QColor();
        hlL << QVector<QPair<int,int>>(); hlR << QVector<QPair<int,int>>();
        m_diffKinds << 0;
    }

    fillPane(m_leftView, lt, lbg, &hlL, &hlWordL);
    fillPanePlain(m_leftNo, lnums);
    fillPane(m_rightView, rt, rbg, &hlR, &hlWordR);
    fillPanePlain(m_rightNo, rnums);
    fillPane(m_gutter, gchars, gcol);

    m_status->setText(QString("文本对比：相同 %1，修改 %2，仅左(删除) %3，仅右(新增) %4"
                              "（左 %5 行 / 右 %6 行）")
                      .arg(same).arg(chg).arg(del).arg(add).arg(A.size()).arg(B.size()));
}

void DiffTab::compareBinary()
{
    // 优先用已打开文件的原始字节，否则退化为编辑框当前文本的 UTF-8
    const QByteArray A = m_leftRaw.isNull()
        ? m_leftView->toPlainText().toUtf8() : m_leftRaw;
    const QByteArray B = m_rightRaw.isNull()
        ? m_rightView->toPlainText().toUtf8() : m_rightRaw;

    const QVector<QString> lh = hexDump(A);
    const QVector<QString> rh = hexDump(B);
    const int rows = qMax(lh.size(), rh.size());

    // 深色主题红绿标记：行间差异=黄，仅左=红，仅右=绿
    const QColor diffBg(0x4A, 0x3A, 0x16); // 两段都存在的差异：深黄
    const QColor delBg(0x47, 0x28, 0x2A);   // 仅左存在：深红
    const QColor addBg(0x1E, 0x3D, 0x2A);   // 仅右存在：深绿
    const QColor blankBg(0x3A, 0x41, 0x4B); // 对应空位：深灰
    const QColor gDel(0xD0, 0x34, 0x2C);
    const QColor gAdd(0x2E, 0x9E, 0x4F);
    const QColor gChg(0xE0, 0xA0, 0x40);

    QStringList lt, rt, lnums, rnums, gchars;
    QVector<QColor> lbg, rbg, gcol;
    for (int i = 0; i < rows; ++i) {
        const bool hasL = i < lh.size();
        const bool hasR = i < rh.size();
        QString ls = hasL ? lh[i] : QString();
        QString rs = hasR ? rh[i] : QString();
        lt << ls; rt << rs;
        lnums << (hasL ? QString::number(i + 1) : QString());
        rnums << (hasR ? QString::number(i + 1) : QString());
        const bool differs = !ls.isEmpty() && !rs.isEmpty() && ls != rs;
        QColor lb, rb, gg; QChar gc = QLatin1Char(' ');
        if (differs) { lb = diffBg; rb = diffBg; gc = QLatin1Char('|'); gg = gChg; }
        else if (hasL && !hasR) { lb = delBg; rb = blankBg; gc = QLatin1Char('<'); gg = gDel; }
        else if (hasR && !hasL) { lb = blankBg; rb = addBg; gc = QLatin1Char('>'); gg = gAdd; }
        else { lb = QColor(); rb = QColor(); }
        lbg << lb; rbg << rb; gchars << QString(gc); gcol << gg;
    }
    fillPane(m_leftView, lt, lbg);
    fillPanePlain(m_leftNo, lnums);
    fillPane(m_rightView, rt, rbg);
    fillPanePlain(m_rightNo, rnums);
    fillPane(m_gutter, gchars, gcol);

    // 统计第一个不同的字节偏移
    long long firstDiff = -1;
    const int n = qMin(A.size(), B.size());
    for (int i = 0; i < n; ++i) { if (A[i] != B[i]) { firstDiff = i; break; } }
    if (firstDiff < 0 && A.size() != B.size()) firstDiff = n;

    m_status->setText(QString("二进制对比：左 %1 字节 / 右 %2 字节%3")
                      .arg(A.size()).arg(B.size())
                      .arg(firstDiff >= 0
                           ? QStringLiteral("，首个差异偏移 0x%1").arg(firstDiff, 8, 16, QLatin1Char('0')).toUpper()
                           : QStringLiteral("，完全一致")));
}

void DiffTab::jumpToDiff(int forward)
{
    if (m_diffKinds.isEmpty()) return;

    // 当前可视第一行号（0 基）
    int curLine = 0;
    {
        QTextCursor c = m_leftView->cursorForPosition(QPoint(0, 0));
        curLine = c.blockNumber();
    }

    int target = -1;
    if (forward > 0) {
        for (int i = curLine + 1; i < m_diffKinds.size(); ++i)
            if (m_diffKinds[i] != 0) { target = i; break; }
        if (target < 0) m_status->setText("已是最后一处差异");
    } else {
        for (int i = curLine - 1; i >= 0; --i)
            if (m_diffKinds[i] != 0) { target = i; break; }
        if (target < 0) m_status->setText("已是第一处差异");
    }
    if (target < 0) return;

    // 滚动到目标块
    QTextCursor c(m_leftView->document()->findBlockByNumber(qMin(target, m_leftView->document()->blockCount() - 1)));
    m_leftView->setTextCursor(c);
    m_leftView->ensureCursorVisible();
}

void DiffTab::nextDiff() { jumpToDiff(1); }
void DiffTab::prevDiff() { jumpToDiff(-1); }