#include "pegraph.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QGraphicsPathItem>
#include <QPainter>
#include <QPainterPath>
#include <QLineF>
#include <QFile>
#include <QComboBox>
#include <QLabel>
#include <QSet>
#include <QQueue>
#include <QWheelEvent>
#include <QMouseEvent>
#include <QCoreApplication>
#include <QtMath>
#include <QDir>
#include <QRegularExpression>
#include <cmath>
#include <cstring>

// ===================== 小端读取 =====================
static inline quint32 rd32(const unsigned char *b)
{
    return quint32(b[0]) | (quint32(b[1]) << 8) | (quint32(b[2]) << 16) | (quint32(b[3]) << 24);
}
static inline quint16 rd16(const unsigned char *b)
{
    return quint16(b[0] | (quint16(b[1]) << 8));
}

// ===================== Jcc 助记符 =====================
static QString jccName(unsigned char op)
{
    switch (op) {
    case 0x70: return "jo"; case 0x71: return "jno"; case 0x72: return "jb"; case 0x73: return "jae";
    case 0x74: return "je"; case 0x75: return "jne"; case 0x76: return "jbe"; case 0x77: return "ja";
    case 0x78: return "js"; case 0x79: return "jns"; case 0x7A: return "jp"; case 0x7B: return "jnp";
    case 0x7C: return "jl"; case 0x7D: return "jge"; case 0x7E: return "jle"; default: return "jg";
    }
}
static QString jccName2(unsigned char op2)
{
    switch (op2 & 0x0F) {
    case 0x0: return "jo"; case 0x1: return "jno"; case 0x2: return "jb"; case 0x3: return "jae";
    case 0x4: return "je"; case 0x5: return "jne"; case 0x6: return "jbe"; case 0x7: return "ja";
    case 0x8: return "js"; case 0x9: return "jns"; case 0xA: return "jp"; case 0xB: return "jnp";
    case 0xC: return "jl"; case 0xD: return "jge"; case 0xE: return "jle"; default: return "jg";
    }
}

// ModRM/SIB/位移长度（不含 opcode 字节本身；返回 modrm 之后的多余字节数）
static int modrmTail(const unsigned char *p, int n, bool addr32)
{
    if (n < 1) return 0;
    unsigned char modrm = p[0];
    int mod = modrm >> 6, rm = modrm & 7;
    if (mod == 3) return 0;              // 寄存器形式，无后续
    Q_UNUSED(addr32);
    if (rm == 4) {                       // SIB
        int add = 1;
        if (mod == 1) add += 1;
        else if (mod == 2) add += 4;
        return add;
    }
    if (mod == 0 && rm == 5) return 4;   // RIP相对 / 32位绝对
    if (mod == 1) return 1;
    if (mod == 2) return 4;
    return 0;
}

// 最小 x86/x64 解码：计算长度并识别控制流指令
static int disasm(const unsigned char *p, int n, Dec &d)
{
    if (n <= 0) return 0;
    d = Dec();
    int i = 0;
    bool addr32 = false;

    for (;;) {
        if (i >= n) return 0;
        unsigned char b = p[i];
        if (b == 0x66 || b == 0x67 || b == 0xF0 || b == 0xF2 || b == 0xF3) {
            if (b == 0x67) addr32 = true;
            ++i; continue;
        }
        if (b >= 0x2E && b <= 0x3E) { ++i; continue; }
        if (b >= 0x40 && b <= 0x4F) { ++i; continue; } // REX
        break;
    }
    if (i >= n) return 0;
    unsigned char op = p[i];

    if (op == 0x0F) {
        if (i + 2 > n) return 0;
        unsigned char op2 = p[i + 1];
        if (op2 >= 0x80 && op2 <= 0x8F && i + 6 <= n) {
            d.kind = INS_JCC; d.hasTarget = true;
            d.rel = qint32(rd32(p + i + 2));
            d.len = 6; d.mnemo = jccName2(op2);
            return d.len;
        }
        if (op2 == 0x05) { d.len = 2; d.mnemo = "syscall"; return 2; }
        if (op2 == 0x31) { d.len = 2; d.mnemo = "rdtsc"; return 2; }
        if (op2 == 0x1F) { d.len = 2 + modrmTail(p + i + 2, n - i - 2, addr32); d.mnemo = "nop"; return d.len; }
        // 通用 0F 指令：多数含 ModRM
        d.len = 2 + modrmTail(p + i + 2, n - (i + 2), addr32);
        d.mnemo = "two-byte";
        return d.len;
    }

    switch (op) {
    case 0xE9: if (i + 5 > n) return 0; d.kind = INS_JMP; d.hasTarget = true;
               d.rel = qint32(rd32(p + i + 1)); d.len = 5; d.mnemo = "jmp"; return 5;
    case 0xEB: if (i + 2 > n) return 0; d.kind = INS_JMP; d.hasTarget = true;
               d.rel = qint32(qint8(p[i + 1])); d.len = 2; d.mnemo = "jmp"; return 2;
    case 0xE8: if (i + 5 > n) return 0; d.kind = INS_CALL; d.hasTarget = true;
               d.rel = qint32(rd32(p + i + 1)); d.len = 5; d.mnemo = "call"; return 5;
    case 0xC3: d.len = 1; d.kind = INS_RET; d.mnemo = "ret"; return 1;
    case 0xC2: if (i + 3 > n) return 0; d.len = 3; d.kind = INS_RET; d.mnemo = "ret"; return 3;
    case 0xCC: d.len = 1; d.mnemo = "int3"; return 1;
    case 0xF4: d.len = 1; d.kind = INS_HLT; d.mnemo = "hlt"; return 1;
    case 0x90: d.len = 1; d.mnemo = "nop"; return 1;
    default: break;
    }

    if (op >= 0x70 && op <= 0x7F) {
        if (i + 2 > n) return 0;
        d.kind = INS_JCC; d.hasTarget = true;
        d.rel = qint32(qint8(p[i + 1])); d.len = 2; d.mnemo = jccName(op);
        return d.len;
    }
    if ((op >= 0x50 && op <= 0x57) || (op >= 0x58 && op <= 0x5F)) {
        d.len = 1; d.mnemo = (op <= 0x57) ? "push r" : "pop r"; return 1;
    }
    if (op == 0x98 || op == 0x99 || op == 0xC9 || op == 0x9B || op == 0x9E || op == 0x9F) {
        d.len = 1; return 1;
    }
    // 缺省：含 ModRM 的最常见长度形式
    int tail = modrmTail(p + i, n - i, addr32);
    d.len = 1 + tail;
    d.mnemo = "…";
    return d.len;
}

// ===================== 控件主体 =====================
ControlFlowWidget::ControlFlowWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);

    auto *top = new QHBoxLayout();
    top->addWidget(new QLabel("函数:"));
    m_fnBox = new QComboBox();
    top->addWidget(m_fnBox, 1);
    layout->addLayout(top);

    m_scene = new QGraphicsScene(this);
    m_view = new QGraphicsView(m_scene);
    m_view->setRenderHints(QPainter::Antialiasing);
    m_view->setDragMode(QGraphicsView::ScrollHandDrag);
    m_view->setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    m_view->setResizeAnchor(QGraphicsView::AnchorViewCenter);
    m_view->viewport()->installEventFilter(this);
    layout->addWidget(m_view, 1);

    m_info = new QLabel("未加载可执行文件");
    m_info->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_info);

    connect(m_fnBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int idx) {
        if (idx >= 0 && idx < m_functionStarts.size()) {
            m_curFn = idx;
            renderFunction(m_functionStarts[idx]);
        }
    });
}

void ControlFlowWidget::clear()
{
    m_data.clear();
    m_secs.clear();
    m_exports.clear();
    m_functionStarts.clear();
    m_fnBox->clear();
    if (m_scene) m_scene->clear();
    m_info->setText("未加载可执行文件");
}

void ControlFlowWidget::setFile(const QString &path)
{
    m_path = path;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { clear(); return; }
    m_data = f.readAll();
    f.close();

    if (!parsePE(m_data)) { clear(); m_info->setText("不是有效 PE 文件"); return; }
    buildGraph();
}

bool ControlFlowWidget::parsePE(const QByteArray &data)
{
    if (data.size() < 0x40 || !data.startsWith("MZ")) return false;
    const unsigned char *base = reinterpret_cast<const unsigned char *>(data.constData());
    quint32 peOff = rd32(base + 0x3C);
    if (peOff + 4 > quint32(data.size()) || ::memcmp(base + peOff, "PE\0\0", 4) != 0) return false;

    quint16 optSize = rd16(base + peOff + 20);
    quint16 nSec = rd16(base + peOff + 6);
    quint16 magic = rd16(base + peOff + 0x18);
    m_pe32plus = (magic == 0x20b);

    m_entryRva = rd32(base + peOff + 0x18 + 16);
    int ddOff = peOff + 0x18 + (m_pe32plus ? 112 : 96);

    m_secs.clear();
    int secTab = peOff + 0x18 + optSize;
    for (int i = 0; i < nSec; ++i) {
        int off = secTab + i * 40;
        if (off + 40 > data.size()) break;
        QByteArray nm(8, 0);
        for (int k = 0; k < 8; ++k) nm[k] = data.at(off + k);
        Sec s;
        s.name = QString::fromUtf8(nm).trimmed();
        s.vsz = rd32(base + off + 8);
        s.va = rd32(base + off + 12);
        s.rawsz = rd32(base + off + 16);
        s.rawoff = rd32(base + off + 20);
        m_secs.append(s);
    }

    // 导出表（目录[0]）
    quint32 expRva = rd32(base + ddOff + 0);
    quint32 expSize = rd32(base + ddOff + 4);
    m_exports.clear();
    m_exportNames.clear();
    if (expRva && expSize) {
        qint64 expOff = rva2off(expRva);
        if (expOff >= 0 && expOff + 40 <= data.size()) {
            quint32 numFuncs = rd32(base + expOff + 20);
            quint32 numNames = rd32(base + expOff + 24);
            quint32 nameRva = rd32(base + expOff + 32);   // AddressOfNames
            quint32 ordRva = rd32(base + expOff + 36);     // AddressOfNameOrdinals
            quint32 baseOrd = rd32(base + expOff + 16);    // Base
            quint32 addrRva = rd32(base + expOff + 28);    // AddressOfFunctions
            qint64 addrOff = rva2off(addrRva);
            if (addrOff >= 0) {
                for (quint32 i = 0; i < numFuncs && i < 200000; ++i) {
                    qint64 o = addrOff + i * 4;
                    if (o + 4 > data.size()) break;
                    quint32 fr = rd32(base + o);
                    if (fr) m_exports.append(fr);
                }
            }
            // 名称 -> 函数 RVA
            qint64 nmArr = rva2off(nameRva);
            qint64 odArr = rva2off(ordRva);
            if (nmArr >= 0 && odArr >= 0) {
                int maxN = qMin<quint32>(numNames, 50000);
                for (int i = 0; i < maxN; ++i) {
                    qint64 pn = nmArr + i * 4;
                    qint64 po = odArr + i * 2;
                    if (pn + 4 > data.size() || po + 2 > data.size()) break;
                    quint32 np = rd32(base + pn);
                    quint16 ord = rd16(base + po);
                    qint64 no = rva2off(np);
                    if (no < 0) continue;
                    int k = int(no);
                    QByteArray fn;
                    while (k < data.size() && data.at(k) != '\0' && fn.size() < 300)
                        fn.append(data.at(k++));
                    if (!fn.isEmpty() && ord < numFuncs && addrOff >= 0) {
                        qint64 fo = addrOff + ord * 4;
                        if (fo + 4 <= data.size()) {
                            quint32 fr = rd32(base + fo);
                            if (fr) m_exportNames[fr] = QString::fromUtf8(fn) + QString("(+%1)").arg(baseOrd + ord);
                        }
                    }
                }
            }
        }
    }

    // 导入表（目录[1]）→ IAT 槽 RVA -> 名称
    parseImports(data, m_pe32plus);
    return true;
}

bool ControlFlowWidget::parseImports(const QByteArray &data, bool pe32plus)
{
    m_iatNames.clear();
    if (data.size() < 0x40) return false;
    const unsigned char *base = reinterpret_cast<const unsigned char *>(data.constData());
    quint32 peOff = rd32(base + 0x3C);
    int ddOff = peOff + 0x18 + (pe32plus ? 112 : 96);
    quint32 impRva = rd32(base + ddOff + 8);
    quint32 impSize = rd32(base + ddOff + 12);
    if (!impRva || !impSize) return true;

    qint64 impOff = rva2off(impRva);
    if (impOff < 0) return true;

    const int step = pe32plus ? 8 : 4;
    for (int idx = 0; idx < 400; ++idx) {
        qint64 e = impOff + idx * 20;
        if (e + 20 > data.size()) break;
        quint32 nameRva = rd32(base + e + 12);
        quint32 iat = rd32(base + e + 16);      // FirstThunk
        if (nameRva == 0 && iat == 0 && rd32(base + e) == 0) break;

        QString dll;
        qint64 nmOff = rva2off(nameRva);
        if (nmOff >= 0) {
            int k = int(nmOff);
            QByteArray n;
            while (k < data.size() && data.at(k) != '\0' && n.size() < 128) n.append(data.at(k++));
            dll = QString::fromUtf8(n);
        }

        qint64 toe = rva2off(iat);
        if (toe < 0) continue;
        quint64 hiBit = pe32plus ? quint64(0x8000000000000000ULL) : quint64(0x80000000ULL);
        for (int i = 0; i < 10000; ++i) {
            qint64 to = toe + qint64(i) * step;
            if (to + step > data.size()) break;
            quint64 val = pe32plus
                ? (quint64(rd32(base + to)) | (quint64(rd32(base + to + 4)) << 32))
                : rd32(base + to);
            if (val == 0) break;
            quint32 slotRva = iat + quint32(i) * quint32(step);
            QString fname;
            if (val & hiBit) {
                fname = QString("Ordinal_%1").arg(val & 0xFFFF);
            } else {
                qint64 bo = rva2off(quint32(val));
                if (bo >= 0 && bo + 2 < data.size()) {
                    int pn = int(bo) + 2;
                    QByteArray fn;
                    while (pn < data.size() && data.at(pn) != '\0' && fn.size() < 300)
                        fn.append(data.at(pn++));
                    fname = QString::fromUtf8(fn);
                }
            }
            if (!fname.isEmpty())
                m_iatNames[slotRva] = dll + "!" + fname;
        }
    }
    return true;
}

QString ControlFlowWidget::importNameForSlot(quint32 slotRva) const
{
    return m_iatNames.value(slotRva);
}

qint64 ControlFlowWidget::rva2off(quint32 rva) const
{
    for (const Sec &s : m_secs)
        if (rva >= s.va && rva < s.va + qMax<quint32>(s.vsz, s.rawsz))
            return qint64(s.rawoff) + (rva - s.va);
    return -1;
}

quint32 ControlFlowWidget::rvaOf(qint64 fileOff) const
{
    for (const Sec &s : m_secs)
        if (fileOff >= qint64(s.rawoff) && fileOff < qint64(s.rawoff) + qint64(s.rawsz))
            return s.va + quint32(fileOff - s.rawoff);
    return 0;
}

// 为给定函数入口(文件偏移)生成一个可读符号名，优先真实名称
QString ControlFlowWidget::symbolName(qint64 fileOff) const
{
    if (m_fnNames.contains(fileOff))
        return m_fnNames.value(fileOff);
    quint32 rva = rvaOf(fileOff);
    // 导出名
    if (m_exportNames.contains(rva))
        return m_exportNames.value(rva);
    // 入口点
    if (rva == m_entryRva)
        return "入口点";
    // 默认反汇编风格
    return QString("sub_%1").arg(rva, 8, 16, QLatin1Char('0')).toUpper();
}

// 生成一条带符号名注解的指令行：
//  - x64 间接跳转/调用（FF 25 / FF 15）替换为 IAT 导入函数名
//  - 直接 call/jmp 目标为已知函数时替换为符号名
QString ControlFlowWidget::annotatedLine(qint64 pc, int ln, const Dec &d) const
{
    QString line = QString("  %1  %2").arg(rvaOf(pc), 8, 16, QLatin1Char('0')).arg(d.mnemo);

    if (m_pe32plus && ln >= 6 && pc + 6 <= m_data.size()) {
        unsigned char b0 = (unsigned char)m_data.at(int(pc));
        unsigned char b1 = (unsigned char)m_data.at(int(pc) + 1);
        if (b0 == 0xFF && (b1 == 0x25 || b1 == 0x15)) {
            qint32 disp = qint32(rd32(reinterpret_cast<const unsigned char *>(m_data.constData()) + int(pc) + 2));
            quint32 rvaNext = rvaOf(pc + 6);
            if (rvaNext) {
                quint32 slot = rvaNext + quint32(disp);
                QString nm = importNameForSlot(slot);
                if (!nm.isEmpty())
                    line = QString("  %1  %2 %3").arg(rvaOf(pc), 8, 16, QLatin1Char('0'))
                               .arg(b1 == 0x25 ? "jmp" : "call").arg(nm);
            }
        }
    } else if (d.hasTarget && (d.kind == INS_CALL || d.kind == INS_JMP)) {
        qint64 t = pc + ln + d.rel;
        if (t >= 0 && t < m_data.size() && m_fnNames.contains(t))
            line = QString("  %1  %2 %3").arg(rvaOf(pc), 8, 16, QLatin1Char('0'))
                       .arg(d.mnemo).arg(symbolName(t));
    }
    return line;
}

void ControlFlowWidget::buildGraph()
{
    m_functionStarts.clear();
    m_fnNames.clear();
    QSet<qint64> seen;

    auto addCandidate = [&](qint64 off) {
        if (off > 0 && off < m_data.size() && !seen.contains(off)) { seen.insert(off); m_functionStarts.append(off); }
    };

    qint64 entryOff = rva2off(m_entryRva);
    for (quint32 r : m_exports) {
        qint64 o = rva2off(r);
        if (o > 0) addCandidate(o);
    }

    // 从代码节线性扫描 call 目标作为候选函数
    qint64 scanTotal = 0, scanDone = 0;
    for (const Sec &s : m_secs) {
        bool exec = s.name.contains("text", Qt::CaseInsensitive)
                    || s.name.contains("code", Qt::CaseInsensitive)
                    || s.name.contains("UPX0") || s.name.contains("UPX1");
        if (exec) scanTotal += qMax<qint64>(0, s.rawsz);
    }
    if (scanTotal < 0) scanTotal = 0;

    for (const Sec &s : m_secs) {
        bool exec = s.name.contains("text", Qt::CaseInsensitive)
                    || s.name.contains("code", Qt::CaseInsensitive)
                    || s.name.contains("UPX0") || s.name.contains("UPX1");
        if (!exec) continue;
        qint64 endp = qMin<qint64>(qint64(s.rawoff) + qint64(s.rawsz), m_data.size());
        for (qint64 p = s.rawoff; p + 5 <= endp; ++p) {
            unsigned char b = (unsigned char)m_data.at(int(p));
            if (b == 0xE8) {
                qint32 rel = qint32(rd32(reinterpret_cast<const unsigned char *>(m_data.constData()) + p + 1));
                qint64 t = p + 5 + rel;
                if (t > 0 && t < m_data.size()) addCandidate(t);
            }
            // 每 512KB 上报一次进度
            if (((p - s.rawoff) & 0x7FFFF) == 0) {
                emit progress(scanTotal > 0 ? int(100 * scanDone / scanTotal) : 0, "扫描代码段");
                QCoreApplication::processEvents();
            }
        }
        scanDone += qMax<qint64>(0, s.rawsz);
    }

    if (entryOff > 0 && !m_functionStarts.contains(entryOff))
        m_functionStarts.prepend(entryOff);

    QSet<qint64> uniq;
    QVector<qint64> dedup;
    for (qint64 o : m_functionStarts) if (!uniq.contains(o)) { uniq.insert(o); dedup.append(o); }
    m_functionStarts = dedup;

    if (m_functionStarts.isEmpty() && entryOff > 0)
        m_functionStarts.append(entryOff);

    // 为每个候选函数命名（含 x64 导入 thunk 识别）
    for (qint64 off : m_functionStarts) {
        if (off > 0 && off + 6 <= m_data.size() && m_pe32plus) {
            unsigned char b0 = (unsigned char)m_data.at(int(off));
            unsigned char b1 = (unsigned char)m_data.at(int(off) + 1);
            // FF 25/15: jmp/call [rip+disp32] → 间接跳转 IAT
            if (b0 == 0xFF && (b1 == 0x25 || b1 == 0x15)) {
                qint32 disp = qint32(rd32(reinterpret_cast<const unsigned char *>(m_data.constData()) + int(off) + 2));
                quint32 rvaNext = rvaOf(off + 6);
                if (rvaNext) {
                    quint32 slot = rvaNext + quint32(disp);
                    QString nm = importNameForSlot(slot);
                    if (!nm.isEmpty()) m_fnNames[off] = "j_" + nm;
                }
            }
        }
    }

    m_fnBox->clear();
    for (int i = 0; i < m_functionStarts.size(); ++i) {
        qint64 off = m_functionStarts[i];
        m_fnBox->addItem(symbolName(off) + QString("  @ 0x%1").arg(rvaOf(off), 0, 16), i);
    }
    m_info->setText(QString("发现 %1 个候选函数，入口 RVA 0x%2")
                        .arg(m_functionStarts.size()).arg(m_entryRva, 0, 16));

    emit progress(100, "完成");
    QCoreApplication::processEvents();

    if (!m_functionStarts.isEmpty()) {
        m_curFn = 0;
        renderFunction(m_functionStarts[0]);
    }
}

void ControlFlowWidget::renderFunction(qint64 fnStart)
{
    m_scene->clear();
    if (m_data.isEmpty() || fnStart < 0 || fnStart >= m_data.size()) return;

    // 收集 leaders（基本块起点）做可达性分析
    QSet<qint64> leaders;
    QQueue<qint64> seeds;
    seeds.enqueue(fnStart);
    leaders.insert(fnStart);

    while (!seeds.isEmpty()) {
        qint64 start = seeds.dequeue();
        qint64 pc = start;
        QSet<qint64> local;
        while (pc >= 0 && pc + 15 <= m_data.size()) {
            if (pc != start && (leaders.contains(pc) || local.contains(pc))) break;
            Dec d;
            int ln = disasm(reinterpret_cast<const unsigned char *>(m_data.constData()) + pc,
                            int(m_data.size() - pc), d);
            if (ln <= 0) break;
            local.insert(pc);

            if (d.kind == INS_RET || d.kind == INS_HLT) break;
            if (d.kind == INS_JMP || d.kind == INS_JCC) {
                if (d.hasTarget) {
                    qint64 t = pc + ln + d.rel;
                    if (t > 0 && t < m_data.size() && !leaders.contains(t)) { leaders.insert(t); seeds.enqueue(t); }
                }
                qint64 ft = pc + ln;
                if (ft > 0 && ft < m_data.size() && !leaders.contains(ft)) { leaders.insert(ft); seeds.enqueue(ft); }
                break;
            }
            pc += ln;
        }
    }

    // 按 leaders 构建基本块
    QHash<qint64, Block> blocks;
    QSet<qint64> doneBlocks;
    QVector<qint64> order;
    std::function<void(qint64)> build = [&](qint64 st) {
        if (doneBlocks.contains(st) || !leaders.contains(st)) return;
        doneBlocks.insert(st);
        Block b;
        b.start = st;
        qint64 pc = st;
        while (true) {
            if (pc != st && leaders.contains(pc)) break;
            Dec d;
            int ln = disasm(reinterpret_cast<const unsigned char *>(m_data.constData()) + pc,
                            int(m_data.size() - pc), d);
            if (ln <= 0) break;
            b.lines.append(annotatedLine(pc, ln, d));
            if (d.kind == INS_RET || d.kind == INS_HLT) break;
            if (d.kind == INS_JMP || d.kind == INS_JCC) {
                if (d.hasTarget) { qint64 t = pc + ln + d.rel; if (t > 0) b.succ.append(t); }
                qint64 ft = pc + ln; if (ft > 0) b.succ.append(ft);
                break;
            }
            pc += ln;
        }
        blocks[b.start] = b;
        order.append(b.start);
        for (qint64 s : b.succ) if (leaders.contains(s)) build(s);
    };
    build(fnStart);

    if (blocks.isEmpty()) {
        m_info->setText("该函数无反汇编结果（可能被加壳或非 x86 代码）。");
        return;
    }

    // 分层布局（BFS）
    QHash<qint64, int> level;
    level[fnStart] = 0;
    QQueue<qint64> q;
    q.enqueue(fnStart);
    while (!q.isEmpty()) {
        qint64 cur = q.dequeue();
        for (qint64 s : blocks[cur].succ) {
            if (blocks.contains(s) && !level.contains(s)) { level[s] = level[cur] + 1; q.enqueue(s); }
        }
    }

    QHash<int, QVector<qint64>> byLevel;
    for (qint64 s : order) byLevel[level[s]].append(s);

    const int boxW = 250, lineH = 17, vGap = 80, hGap = 46;
    const qreal startX = 60, startY = 50;
    QHash<qint64, QPointF> pos;
    // 求每层最大宽度，居中
    qreal maxW = 0;
    for (auto it = byLevel.begin(); it != byLevel.end(); ++it)
        maxW = qMax<qreal>(maxW, qreal(it.value().size()) * boxW + qreal(it.value().size() - 1) * hGap);
    for (auto it = byLevel.begin(); it != byLevel.end(); ++it) {
        int lv = it.key();
        auto &list = it.value();
        qreal totalW = qreal(list.size()) * boxW + qreal(list.size() - 1) * hGap;
        qreal x0 = startX + (maxW - totalW) / 2;
        for (int j = 0; j < list.size(); ++j)
            pos[list[j]] = QPointF(x0 + j * (boxW + hGap), startY + lv * (vGap + 60));
    }

    QHash<qint64, QRectF> rectGeo;
    for (qint64 s : order) {
        Block &b = blocks[s];
        qreal h = qMax<qreal>(30, b.lines.size() * lineH + 16);
        QRectF r(pos[s].x(), pos[s].y(), boxW, h);
        rectGeo[s] = r;
        bool isEntry = (s == fnStart);
        auto *bg = m_scene->addRect(r, QPen(isEntry ? QColor(0x0E, 0x7A, 0x3D) : QColor(0x1D, 0x4E, 0xD8), 2),
                                    QBrush(isEntry ? QColor(0xE7, 0xF6, 0xEC) : QColor(0xF2, 0xF5, 0xFB)));
        bg->setZValue(0);
        auto *text = m_scene->addSimpleText(b.lines.isEmpty() ? QString("(空)")
                                                               : b.lines.join('\n'));
        text->setPos(r.x() + 8, r.y() + 6);
        text->setBrush(isEntry ? QColor(0x0B, 0x5A, 0x2A) : QColor(0x20, 0x20, 0x20));
        QFont f = text->font(); f.setFamily("Consolas"); f.setPointSizeF(8.5); text->setFont(f);
        text->setZValue(1);
    }

    // 边（置于底层之下用 z 负值保证不遮挡）
    for (qint64 s : order) {
        Block &b = blocks[s];
        for (int k = 0; k < b.succ.size(); ++k) {
            qint64 t = b.succ[k];
            if (!rectGeo.contains(t)) continue;
            QPointF from(pos[s].x() + boxW / 2, pos[s].y() + rectGeo[s].height());
            QPointF to(pos[t].x() + boxW / 2, pos[t].y());
            bool isBack = level[t] <= level[s]; // 回头边
            drawEdge(from, to, isBack ? QColor(0xC5,0x39,0x29) : QColor(0x4A,0x7A,0xC0), isBack ? 5.0 : 3.0);
        }
    }

    m_scene->setSceneRect(m_scene->itemsBoundingRect().adjusted(-90, -90, 90, 90));
    m_info->setText(QString("函数 %1：%2 个基本块").arg(m_curFn + 1).arg(blocks.size()));
}

void ControlFlowWidget::drawEdge(const QPointF &fromBottom, const QPointF &toTop, const QColor &color, qreal arrowW)
{
    // 平滑贝塞尔：避免直角折线水平段横穿同层盒子
    qreal dy = toTop.y() - fromBottom.y();
    qreal bend = qMax<qreal>(24.0, qAbs(dy) * 0.28);
    QPainterPath path;
    path.moveTo(fromBottom);
    path.cubicTo(QPointF(fromBottom.x(), fromBottom.y() + bend),
                 QPointF(toTop.x(), toTop.y() - bend),
                 toTop);
    QGraphicsPathItem *pitem = m_scene->addPath(path, QPen(color, 1.8));
    pitem->setZValue(-1);

    // 箭头：指向 toTop 的三角形
    qreal ang = qDegreesToRadians(-1.0 * QLineF(QPointF(toTop.x(), toTop.y() - 20), toTop).angle());
    const qreal spread = qDegreesToRadians(20.0);
    QPointF p1 = toTop + QPointF(arrowW * std::cos(ang + M_PI - spread), arrowW * std::sin(ang + M_PI - spread));
    QPointF p2 = toTop + QPointF(arrowW * std::cos(ang + M_PI + spread), arrowW * std::sin(ang + M_PI + spread));
    QPainterPath tri;
    tri.moveTo(toTop); tri.lineTo(p1); tri.lineTo(p2); tri.closeSubpath();
    QGraphicsPathItem *t = m_scene->addPath(tri, QPen(color, 1), QBrush(color));
    t->setZValue(-1);
}

// ===================== 导出流程描述 =====================

QString ControlFlowWidget::fnDisplayName(qint64 fnStart) const
{
    QString nm;
    if (fnStart >= 0 && fnStart < m_data.size()) {
        nm = symbolName(fnStart);               // 导出/导入符号名
    }
    return nm.isEmpty()
           ? QString("sub_%1").arg(rvaOf(qint64(fnStart)), 6, 16, QLatin1Char('0'))
           : nm;
}

QString ControlFlowWidget::buildFlowText(qint64 fnStart) const
{
    if (m_data.isEmpty() || fnStart < 0 || fnStart >= m_data.size()) return QString();

    // ---- 收集 leaders（与 renderFunction 相同的可达性分析）----
    QSet<qint64> leaders;
    QQueue<qint64> seeds;
    seeds.enqueue(fnStart);
    leaders.insert(fnStart);
    while (!seeds.isEmpty()) {
        qint64 start = seeds.dequeue();
        qint64 pc = start;
        QSet<qint64> local;
        while (pc >= 0 && pc + 15 <= m_data.size()) {
            if (pc != start && (leaders.contains(pc) || local.contains(pc))) break;
            Dec d;
            int ln = disasm(reinterpret_cast<const unsigned char *>(m_data.constData()) + pc,
                            int(m_data.size() - pc), d);
            if (ln <= 0) break;
            local.insert(pc);
            if (d.kind == INS_RET || d.kind == INS_HLT) break;
            if (d.kind == INS_JMP || d.kind == INS_JCC) {
                if (d.hasTarget) {
                    qint64 t = pc + ln + d.rel;
                    if (t > 0 && t < m_data.size() && !leaders.contains(t)) { leaders.insert(t); seeds.enqueue(t); }
                }
                qint64 ft = pc + ln;
                if (ft > 0 && ft < m_data.size() && !leaders.contains(ft)) { leaders.insert(ft); seeds.enqueue(ft); }
                break;
            }
            pc += ln;
        }
    }

    // ---- 构建基本块 ----
    QHash<qint64, Block> blocks;
    QSet<qint64> doneBlocks;
    QVector<qint64> order;
    std::function<void(qint64)> build = [&](qint64 st) {
        if (doneBlocks.contains(st) || !leaders.contains(st)) return;
        doneBlocks.insert(st);
        Block b;
        b.start = st;
        qint64 pc = st;
        while (true) {
            if (pc != st && leaders.contains(pc)) break;
            Dec d;
            int ln = disasm(reinterpret_cast<const unsigned char *>(m_data.constData()) + pc,
                            int(m_data.size() - pc), d);
            if (ln <= 0) break;
            b.lines.append(annotatedLine(pc, ln, d));
            if (d.kind == INS_RET || d.kind == INS_HLT) break;
            if (d.kind == INS_JMP || d.kind == INS_JCC) {
                if (d.hasTarget) { qint64 t = pc + ln + d.rel; if (t > 0) b.succ.append(t); }
                qint64 ft = pc + ln; if (ft > 0) b.succ.append(ft);
                break;
            }
            pc += ln;
        }
        blocks[b.start] = b;
        order.append(b.start);
        for (qint64 s : b.succ) if (leaders.contains(s)) build(s);
    };
    build(fnStart);
    if (blocks.isEmpty()) return QString();

    // ---- 生成文本 ----
    QString out;
    out += "===== 函数 " + fnDisplayName(fnStart) + " =====\n";
    out += QString("入口: 0x%1   %2 个基本块\n")
               .arg(rvaOf(qint64(fnStart)), 8, 16, QLatin1Char('0'))
               .arg(blocks.size());
    out += "----------------------------------------\n";

    QHash<qint64, int> blkIdx;                       // start -> 块编号(按 order)
    for (int i = 0; i < order.size(); ++i) blkIdx[order[i]] = i;
    QHash<qint64, Block> &blks = blocks;

    for (int i = 0; i < order.size(); ++i) {
        qint64 s = order[i];
        Block &b = blks[s];
        QString succ;
        QStringList labels;
        for (qint64 su : b.succ) {
            int bi = blkIdx.value(su, -1);
            labels << (bi >= 0 ? QString("B%1(0x%2)").arg(bi)
                                         .arg(rvaOf(qint64(su)), 8, 16, QLatin1Char('0'))
                               : QString("0x%1").arg(rvaOf(qint64(su)), 8, 16, QLatin1Char('0')));
        }
        succ = labels.isEmpty() ? "END/RET" : labels.join(", ");

        out += QString("B%1  @0x%2  后继 → %3\n")
                   .arg(i).arg(rvaOf(qint64(s)), 8, 16, QLatin1Char('0')).arg(succ);
        for (const QString &ln : b.lines)
            out += "    " + ln + "\n";
        out += "\n";
    }
    return out;
}

bool ControlFlowWidget::exportCurrentFlow(const QString &path) const
{
    if (m_curFn < 0 || m_curFn >= m_functionStarts.size()) return false;
    QString text = buildFlowText(m_functionStarts[m_curFn]);
    if (text.isEmpty()) return false;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(text.toUtf8());
    f.close();
    return true;
}

QString ControlFlowWidget::currentFunctionDesc() const
{
    if (m_curFn < 0 || m_curFn >= m_functionStarts.size()) return QString();
    return fnDisplayName(m_functionStarts[m_curFn]);
}

int ControlFlowWidget::exportAllFlows(const QString &dir, QString *errOut) const
{
    QDir d(dir);
    if (!d.exists()) {
        if (!d.mkpath(".")) { if (errOut) *errOut = "无法创建目录: " + dir; return 0; }
    }
    int n = 0;
    for (int i = 0; i < m_functionStarts.size(); ++i) {
        QString text = buildFlowText(m_functionStarts[i]);
        if (text.isEmpty()) continue;
        QString fname = QString("func_%1_%2.flow")
                            .arg(i, 4, 10, QLatin1Char('0'))
                            .arg(fnDisplayName(m_functionStarts[i]).replace(QRegularExpression("[^\\w]+"), "_"));
        QString path = d.filePath(fname);
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) continue;
        f.write(text.toUtf8());
        f.close();
        ++n;
    }
    return n;
}

bool ControlFlowWidget::eventFilter(QObject *obj, QEvent *ev)
{
    if (obj == m_view->viewport()) {
        if (ev->type() == QEvent::Wheel) {
            auto *we = static_cast<QWheelEvent *>(ev);
            // 按住 Ctrl 滚动缩放，普通滚动仍走平移
            if (we->modifiers().testFlag(Qt::ControlModifier)) {
                qreal factor = (we->angleDelta().y() > 0) ? 1.15 : (1.0 / 1.15);
                m_view->scale(factor, factor);
                return true;
            }
        } else if (ev->type() == QEvent::MouseButtonDblClick) {
            auto *me = static_cast<QMouseEvent *>(ev);
            if (me->button() == Qt::LeftButton) {     // 双击复位到适配
                m_view->resetTransform();
                m_view->fitInView(m_scene->sceneRect(), Qt::KeepAspectRatio);
                return true;
            }
        }
    }
    return QWidget::eventFilter(obj, ev);
}