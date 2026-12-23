#include "difftab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSplitter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QLabel>
#include <QComboBox>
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
#include <algorithm>
#include <vector>

namespace {
const int MAX_DIFF = 1500;     // 文本单侧行数上限，超出退化为朴素比对
const int MAX_HEX_ROWS = 200000; // 二进制展示最大行数(安全上限)
const qint64 MAX_RAW = 64LL * 1024 * 1024;      // 单个文件读取上限 64MB，防大文件卡主线程
const qint64 PREVIEW_BYTES = 1LL * 1024 * 1024; // 文本编辑框预览字节上限 1MB
const int PREVIEW_LINES = 20000;                 // 文本编辑框预览行数上限，防 QPlainTextEdit 布局卡死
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
    diffCore(A, B, s, ae, be, out);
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

// 把多行文本 + 逐行背景写入一个 pane
static void fillPane(QPlainTextEdit *view, const QStringList &texts,
                     const QVector<QColor> &bgs)
{
    QTextDocument *doc = view->document();
    doc->clear();
    doc->setMaximumBlockCount(-1); // 对比数据已由 PREVIEW/MAX 上限约束，这里放开预览期的块数限制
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
        cur.insertText(texts[i]);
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
    bar->addStretch();
    m_go = new QPushButton("比较");
    bar->addWidget(m_go);
    root->addLayout(bar);

    // 中间：左「行号+内容」| 差异标记槽 | 右「行号+内容」
    auto *split = new QSplitter(Qt::Horizontal);
    split->setChildrenCollapsible(false);
    split->setHandleWidth(0);

    auto buildSide = [this](bool left) -> QFrame* {
        auto *no = new QPlainTextEdit();
        no->setReadOnly(true);
        no->setLineWrapMode(QPlainTextEdit::NoWrap);
        no->setFixedWidth(62);
        no->setFocusPolicy(Qt::NoFocus);
        no->setStyleSheet("QPlainTextEdit{background:#14181d;color:#8a97a5;"
                          "border:none;padding:2px 4px;}");
        auto *view = new QPlainTextEdit();
        view->setLineWrapMode(QPlainTextEdit::NoWrap);
        view->setStyleSheet("QPlainTextEdit{background:#161a1f;color:#d0d8e0;"
                            "border:none;padding:2px 4px;}");

        auto *side = new QSplitter(Qt::Horizontal);
        side->setChildrenCollapsible(false);
        side->addWidget(no);
        side->addWidget(view);
        side->setStretchFactor(0, 0);
        side->setStretchFactor(1, 1);
        side->setHandleWidth(0);

        if (left) { m_leftNo = no; m_leftView = view; }
        else { m_rightNo = no; m_rightView = view; }

        // 用带边框的容器把左右两块各自包起来，形成清晰的左右对比块
        auto *frame = new QFrame();
        frame->setObjectName(left ? "diffLeftBlock" : "diffRightBlock");
        frame->setStyleSheet(
            "QFrame#diffLeftBlock{background:#161a1f;border:2px solid #55627a;border-radius:6px;}"
            "QFrame#diffRightBlock{background:#161a1f;border:2px solid #55627a;border-radius:6px;}");
        auto *fl = new QVBoxLayout(frame);
        fl->setContentsMargins(0, 0, 0, 0);
        fl->setSpacing(0);
        fl->addWidget(side);
        return frame;
    };
    QFrame *lside = buildSide(true);
    QFrame *rside = buildSide(false);

    // 中间差异标记槽
    m_gutter = new QPlainTextEdit();
    m_gutter->setReadOnly(true);
    m_gutter->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_gutter->setFixedWidth(24);
    m_gutter->setFocusPolicy(Qt::NoFocus);
    m_gutter->setStyleSheet("QPlainTextEdit{background:#14181d;color:#9a9a9a;"
                            "border:none;padding:2px 0px;}");

    split->addWidget(lside);
    split->addWidget(m_gutter);
    split->addWidget(rside);
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 0);
    split->setStretchFactor(2, 1);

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
    QString text = lines.join('\n');
    if (cut)
        text += QStringLiteral("\n… 内容过大，仅展示前 %1 行，其余请用“比较”查看差异").arg(PREVIEW_LINES);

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
    raw = readRaw(path);

    setPreviewText(view, raw);
    resetScroll();

    QString msg = QString("%1文件已载入：%2 字节，预览 %3 行")
                      .arg(who).arg(sz).arg(view->blockCount());
    if (sz > MAX_RAW)
        msg += QStringLiteral("。超过读取上限，已限读前 64MB；二进制对比仅覆盖前段");
    else if (sz > PREVIEW_BYTES)
        msg += QStringLiteral("。超大文件仅预览前段，完整对比建议用二进制模式");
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
    const Lines A(toLines(decodeBytes(lr)));
    const Lines B(toLines(decodeBytes(rr)));

    Ops ops;
    diffRows(A, B, ops);
    const QVector<RenderRow> rr2 = buildRows(A, B, ops);

    int same = 0, chg = 0, del = 0, add = 0;
    for (const RenderRow &r : rr2) {
        if (r.kind == 0) same++;
        else if (r.kind == 1) chg++;
        else if (r.kind == 2) del++;
        else add++;
    }

    // 深色主题红绿标记（同编号对比）：修改=黄，仅左=红，仅右=绿
    const QColor chgBg(0x4A, 0x3A, 0x16); // 修改：深黄/橙
    const QColor delBg(0x47, 0x28, 0x2A); // 仅左(删除)：深红
    const QColor addBg(0x1E, 0x3D, 0x2A); // 仅右(新增)：深绿
    const QColor blankBg(0x3A, 0x41, 0x4B); // 对应空位：深灰
    const QColor gDel(0xD0, 0x34, 0x2C);  // 槽：删除（亮红）
    const QColor gAdd(0x2E, 0x9E, 0x4F);  // 槽：新增（亮绿）
    const QColor gChg(0xE0, 0xA0, 0x40);  // 槽：修改（亮黄）

    QStringList lt, rt, lnums, rnums, gchars;
    QVector<QColor> lbg, rbg, gcol;
    const int renderCount = qMin(rr2.size(), MAX_RESULT_ROWS);
    for (int k = 0; k < renderCount; ++k) {
        const RenderRow &r = rr2[k];
        lt << r.L; rt << r.R;
        lnums << (r.ln >= 0 ? QString::number(r.ln) : QString());
        rnums << (r.rn >= 0 ? QString::number(r.rn) : QString());
        QColor lb, rb, gg; QChar gc = QLatin1Char(' ');
        switch (r.kind) {
        case 1: lb = chgBg; rb = chgBg; gc = QLatin1Char('|'); gg = gChg; break;
        case 2: lb = delBg; rb = blankBg; gc = QLatin1Char('<'); gg = gDel; break;
        case 3: lb = blankBg; rb = addBg; gc = QLatin1Char('>'); gg = gAdd; break;
        default: lb = QColor(); rb = QColor(); break;
        }
        lbg << lb; rbg << rb; gchars << QString(gc); gcol << gg;
    }
    if (rr2.size() > renderCount) {
        lt << QStringLiteral("… 差异过多，仅展示前 %1 行").arg(renderCount);
        rt << QString(); lnums << QString(); rnums << QString(); gchars << QStringLiteral("…");
        lbg << blankBg; rbg << blankBg; gcol << QColor();
    }

    fillPane(m_leftView, lt, lbg);
    fillPanePlain(m_leftNo, lnums);
    fillPane(m_rightView, rt, rbg);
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