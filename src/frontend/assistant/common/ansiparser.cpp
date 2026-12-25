#include "ansiparser.h"

#include <algorithm>
#include <QDebug>
#include <QRegularExpression>

ANSIParser::ANSIParser(QObject *parent)
    : QObject(parent)
{
    ensureScreen(80, 24);
}

void ANSIParser::ensureScreen(int cols, int rows, bool clear)
{
    if (cols <= 0) cols = 80;
    if (rows <= 0) rows = 24;

    m_cols = cols;
    m_rows = rows;
    m_screen.resize(m_rows);
    for (auto &row : m_screen) {
        row.resize(m_cols);
        if (clear) {
            for (auto &cell : row) {
                cell.ch = ' ';
                cell.fg = 7;
                cell.bg = 0;
                cell.bold = false;
                cell.italic = false;
                cell.underline = false;
            }
        } else {
            for (auto &cell : row) {
                if (cell.ch == 0) {
                    cell.ch = ' ';
                    cell.fg = 7;
                    cell.bg = 0;
                    cell.bold = false;
                    cell.italic = false;
                    cell.underline = false;
                }
            }
        }
    }

    if (clear) {
        m_cx = 0;
        m_cy = 0;
    } else {
        if (m_cx >= m_cols) m_cx = m_cols - 1;
        if (m_cy >= m_rows) m_cy = m_rows - 1;
    }
}

void ANSIParser::reset()
{
    ensureScreen(m_cols, m_rows);
    m_attr = Cell();
    m_savedAttr = Cell();
    m_savedCx = 0;
    m_savedCy = 0;
    m_state = Ground;
    m_paramBuf.clear();
    m_oscEnd = false;
}

void ANSIParser::setSize(int cols, int rows)
{
    ensureScreen(cols, rows, false);
    emit repaint();
}

void ANSIParser::feed(const QByteArray &data)
{
    for (unsigned char b : data)
        processByte(b);
}

void ANSIParser::processByte(unsigned char b)
{
    switch (m_state) {
    case Ground:
        if (b == 0x1b) {
            m_state = Escape;
        } else if (b == 0x07 || b == 0x08 || b == 0x09 || b == 0x0a ||
                   b == 0x0b || b == 0x0c || b == 0x0d) {
            handleControlChar((char)b);
        } else if (b >= 0x20 && b < 0x7f) {
            putChar((char)b);
        }
        break;

    case Escape:
        m_paramBuf.clear();
        if (b == '[') {
            m_state = CsiParam;
        } else if (b == ']') {
            m_state = OSC;
            m_oscEnd = false;
        } else if (b == 'P') {
            m_state = DCS;
        } else if (b == '(' || b == ')' || b == '*' || b == '+') {
            // G0-G3 charset — 忽略下一个字节
            m_state = Ground;
        } else if (b == 's') {
            m_savedCx = m_cx;
            m_savedCy = m_cy;
            m_savedAttr = m_attr;
            m_state = Ground;
        } else if (b == 'u') {
            m_cx = m_savedCx;
            m_cy = m_savedCy;
            m_attr = m_savedAttr;
            m_state = Ground;
        } else if (b == 'c') {
            // RIS — 软终端重置
            m_cx = 0; m_cy = 0;
            m_attr = Cell(); m_attr.fg = 7;
            m_state = Ground;
        } else if (b == '7') {
            m_savedCx = m_cx; m_savedCy = m_cy; m_state = Ground;
        } else if (b == '8') {
            m_cx = m_savedCx; m_cy = m_savedCy; m_state = Ground;
        } else {
            m_state = Ground;
        }
        break;

    case CsiParam:
        if (b == ';') {
            m_paramBuf.append(';');
        } else if (b >= '0' && b <= '9') {
            m_paramBuf.append((char)b);
        } else if (b >= 0x40 && b <= 0x7e) {
            executeCsi((char)b);
            m_state = Ground;
            m_paramBuf.clear();
        } else if (b >= 0x20 && b <= 0x3f) {
            m_paramBuf.append((char)b);
        } else {
            m_state = Ground;
        }
        break;

    case OSC:
        // OSC terminates at ST (\x1b\\) or BEL (\x07)
        if (b == 0x07) {
            // 丢弃
            m_state = Ground;
            m_paramBuf.clear();
        } else if (b == 0x1b) {
            m_state = DCS; // 可能是 ST 或 ESC + 其他 — 简单截断
            m_paramBuf.clear();
        } else {
            m_paramBuf.append((char)b);
        }
        break;

    case DCS:
        // DCS terminates at ST (\x1b\\) or 0x9c
        if (b == 0x1b) {
            m_paramBuf.clear();
            m_state = Escape;
        }
        // 所有 DCS 内容全部丢弃
        break;
    }
}

void ANSIParser::handleControlChar(char c)
{
    switch (c) {
    case '\x07': break;                         // BEL
    case '\x08':                                // BS
        if (m_cx > 0) m_cx--;
        break;
    case '\x09':                                // HT — Tab（8 格对齐）
        m_cx += 8 - (m_cx % 8);
        if (m_cx >= m_cols) m_cx = m_cols - 1;
        break;
    case '\x0a':                                // LF
        m_cy++;
        if (m_cy >= m_rows) {
            scrollUp(1);
            m_cy = m_rows - 1;
        }
        break;
    case '\x0b':                                // VT
    case '\x0c':                                // FF
        m_cy++;
        if (m_cy >= m_rows) {
            scrollUp(1);
            m_cy = m_rows - 1;
        }
        break;
    case '\x0d':                                // CR
        m_cx = 0;
        break;
    }
}

void ANSIParser::putChar(char c)
{
    if (m_cx >= m_cols) {
        m_cx = 0;
        m_cy++;
        if (m_cy >= m_rows) {
            scrollUp(1);
            m_cy = m_rows - 1;
        }
    }
    Cell &cell = m_screen[m_cy][m_cx];
    cell.ch = c;
    cell.fg = m_attr.fg;
    cell.bg = m_attr.bg;
    cell.bold = m_attr.bold;
    cell.italic = m_attr.italic;
    cell.underline = m_attr.underline;
    m_cx++;
}

void ANSIParser::scrollUp(int lines)
{
    if (lines <= 0 || lines >= m_rows) {
        for (auto &row : m_screen)
            row.fill(Cell());
        return;
    }
    for (int i = 0; i < m_rows - lines; ++i)
        m_screen[i] = m_screen[i + lines];
    for (int i = m_rows - lines; i < m_rows; ++i)
        m_screen[i].fill(Cell());
}

void ANSIParser::scrollDown(int lines)
{
    if (lines <= 0 || lines >= m_rows) {
        for (auto &row : m_screen)
            row.fill(Cell());
        return;
    }
    for (int i = m_rows - 1; i >= lines; --i)
        m_screen[i] = m_screen[i - lines];
    for (int i = 0; i < lines; ++i)
        m_screen[i].fill(Cell());
}

void ANSIParser::eraseInDisplay(int mode)
{
    switch (mode) {
    case 0: {   // ED — 从光标到屏幕末尾
        auto &row = m_screen[m_cy];
        for (int x = m_cx; x < m_cols; ++x) row[x] = Cell();
        for (int y = m_cy + 1; y < m_rows; ++y)
            m_screen[y].fill(Cell());
        break;
    }
    case 1: {   // 从屏幕开头到光标
        for (int y = 0; y < m_cy; ++y)
            m_screen[y].fill(Cell());
        auto &row = m_screen[m_cy];
        for (int x = 0; x <= m_cx; ++x) row[x] = Cell();
        break;
    }
    case 2:     // 整个屏幕
        for (auto &row : m_screen) row.fill(Cell());
        break;
    case 3:     // 整个屏幕 + 回滚缓冲
        for (auto &row : m_screen) row.fill(Cell());
        break;
    }
}

void ANSIParser::eraseInLine(int mode)
{
    auto &row = m_screen[m_cy];
    switch (mode) {
    case 0: for (int x = m_cx; x < m_cols; ++x) row[x] = Cell(); break;
    case 1: for (int x = 0; x <= m_cx; ++x) row[x] = Cell(); break;
    case 2: row.fill(Cell()); break;
    }
}

void ANSIParser::cursorUp(int n)
{
    if (n <= 0) n = 1;
    m_cy = qMax(0, m_cy - n);
}

void ANSIParser::cursorDown(int n)
{
    if (n <= 0) n = 1;
    m_cy = qMin(m_rows - 1, m_cy + n);
}

void ANSIParser::cursorForward(int n)
{
    if (n <= 0) n = 1;
    m_cx = qMin(m_cols - 1, m_cx + n);
}

void ANSIParser::cursorBackward(int n)
{
    if (n <= 0) n = 1;
    m_cx = qMax(0, m_cx - n);
}

void ANSIParser::cursorPosition(int row, int col)
{
    if (row <= 0) row = 1;
    if (col <= 0) col = 1;
    m_cy = qMin(m_rows - 1, row - 1);
    m_cx = qMin(m_cols - 1, col - 1);
}

QVector<int> ANSIParser::parseParams() const
{
    QVector<int> result;
    QByteArray buf;
    for (char c : m_paramBuf) {
        if (c == ';') {
            result.append(buf.isEmpty() ? 0 : buf.toInt());
            buf.clear();
        } else {
            buf.append(c);
        }
    }
    result.append(buf.isEmpty() ? 0 : buf.toInt());
    return result;
}

void ANSIParser::executeCsi(char finalByte)
{
    QVector<int> params = parseParams();
    if (params.isEmpty()) params.append(0);

    // 可选的 CSI 前缀 — 检查有没有 '?' 表示 DEC 私有模式
    bool isDecPrivate = m_paramBuf.startsWith('?');
    bool setOrReset = true;

    switch (finalByte) {
    case 'A': cursorUp(params[0]); break;
    case 'B': cursorDown(params[0]); break;
    case 'C': cursorForward(params[0]); break;
    case 'D': cursorBackward(params[0]); break;
    case 'G': m_cx = qMax(0, params[0] - 1); break;
    case 'H':
    case 'f': cursorPosition(params[0], params.size() > 1 ? params[1] : 1); break;

    case 'J': eraseInDisplay(params[0]); break;
    case 'K': eraseInLine(params[0]); break;

    case 'M': scrollUp(params[0] > 0 ? params[0] : 1); break;
    case 'L': scrollDown(params[0] > 0 ? params[0] : 1); break;

    case 'P': {   // DCH — delete characters
        int n = params[0] > 0 ? params[0] : 1;
        auto &row = m_screen[m_cy];
        for (int i = 0; i < n; ++i) {
            for (int x = m_cx; x < m_cols - 1; ++x)
                row[x] = row[x + 1];
            row[m_cols - 1] = Cell();
        }
        break;
    }
    case '@': {   // ICH — insert blanks
        int n = params[0] > 0 ? params[0] : 1;
        auto &row = m_screen[m_cy];
        for (int i = 0; i < n; ++i) {
            for (int x = m_cols - 1; x > m_cx; --x)
                row[x] = row[x - 1];
            row[m_cx] = Cell();
        }
        break;
    }
    case 'X': {   // ECH — erase characters
        int n = params[0] > 0 ? params[0] : 1;
        auto &row = m_screen[m_cy];
        for (int x = m_cx; x < m_cx + n && x < m_cols; ++x)
            row[x] = Cell();
        break;
    }

    case 'S': {   // SU
        int n = params[0] > 0 ? params[0] : 1;
        scrollUp(n);
        break;
    }
    case 'T': {   // SD
        int n = params[0] > 0 ? params[0] : 1;
        scrollDown(n);
        break;
    }

    case 'm': setAttributes(params); break;

    case 'h': // DECSET
    case 'l': // DECRST
        break;

    case 's': // 保存光标
        m_savedCx = m_cx; m_savedCy = m_cy; m_savedAttr = m_attr; break;
    case 'u': // 恢复光标
        m_cx = m_savedCx; m_cy = m_savedCy; m_attr = m_savedAttr; break;
    case 'r': // 滚动区域 — 暂忽略
        break;
    case 'c': // 查询设备 — 忽略
        break;
    default:
        break;
    }

    Q_UNUSED(isDecPrivate);
    Q_UNUSED(setOrReset);
}

void ANSIParser::setAttributes(const QVector<int> &codes)
{
    if (codes.isEmpty() || codes.first() == 0) {
        m_attr = Cell();
        m_attr.fg = 7;
        return;
    }

    for (int code : codes) {
        if (code >= 30 && code <= 37) {
            m_attr.fg = (quint8)(code - 30);
        } else if (code >= 40 && code <= 47) {
            m_attr.bg = (quint8)(code - 40);
        } else if (code >= 90 && code <= 97) {
            m_attr.fg = (quint8)(code - 90);
        } else if (code >= 100 && code <= 107) {
            m_attr.bg = (quint8)(code - 100);
        } else if (code == 39) {
            m_attr.fg = 7;
        } else if (code == 49) {
            m_attr.bg = 0;
        } else if (code == 1) {
            m_attr.bold = true;
        } else if (code == 3) {
            m_attr.italic = true;
        } else if (code == 4) {
            m_attr.underline = true;
        } else if (code == 22) {
            m_attr.bold = false;
        } else if (code == 23) {
            m_attr.italic = false;
        } else if (code == 24) {
            m_attr.underline = false;
        } else if (code == 0) {
            m_attr = Cell(); m_attr.fg = 7;
        }
    }
}

quint8 ANSIParser::sgrColorToWebHex(quint8 n)
{
    // 0-7 标准色：黑红绿黄蓝品青白 默认白(7)
    // 8-15 亮色系
    static const char *palette[16] = {
        "#000000", "#cd0000", "#00cd00", "#cdcd00",
        "#0000cd", "#cd00cd", "#00cdcd", "#e5e5e5",
        "#7f7f7f", "#ff0000", "#00ff00", "#ffff00",
        "#0000ff", "#ff00ff", "#00ffff", "#ffffff"
    };
    quint8 idx = qMin<quint8>(n, 15);
    // 返回对应索引 — 用 QColor 对象
    Q_UNUSED(palette);
    return idx;
}

QString ANSIParser::renderHtml() const
{
    QStringList lines;

    for (int y = 0; y < m_rows; ++y) {
        QString rowHtml;
        int x = 0;
        while (x < m_cols) {
            const Cell &start = m_screen[y][x];
            int runEnd = x + 1;

            // 找连续相同属性的 Cell
            while (runEnd < m_cols) {
                const Cell &c = m_screen[y][runEnd];
                if (c.fg != start.fg || c.bg != start.bg ||
                    c.bold != start.bold || c.italic != start.italic || c.underline != start.underline)
                    break;
                runEnd++;
            }

            if (runEnd > x) {
                QString spanContent;
                spanContent.reserve(runEnd - x);
                for (int i = x; i < runEnd; ++i) {
                    char ch = m_screen[y][i].ch;
                    if (ch == ' ') {
                        // 空格特殊处理
                        spanContent += "&nbsp;";
                    } else {
                        QString s;
                        s.append(QChar(ch));
                        if (s == "<") s = "&lt;";
                        else if (s == ">") s = "&gt;";
                        spanContent += s;
                    }
                }

                static const char *palette[16] = {
                    "#000000", "#cd0000", "#00cd00", "#cdcd00",
                    "#0000cd", "#cd00cd", "#00cdcd", "#e5e5e5",
                    "#7f7f7f", "#ff0000", "#00ff00", "#ffff00",
                    "#0000ff", "#ff00ff", "#00ffff", "#ffffff"
                };
                const char *fg = palette[qMin<quint8>(start.fg, 15)];
                const char *bg = palette[qMin<quint8>(start.bg, 15)];

                QString style = QString("color:%1;background:%2;").arg(fg, bg);
                if (start.bold) style += "font-weight:bold;";
                if (start.italic) style += "font-style:italic;";
                if (start.underline) style += "text-decoration:underline;";

                rowHtml += QString("<span style='%1'>%2</span>").arg(style, spanContent);
            }
            x = runEnd;
        }
        lines.append(rowHtml);
    }

    // 光标显示：在光标位置覆盖一个反色矩形
    if (m_cy >= 0 && m_cy < m_rows && m_cx >= 0 && m_cx < m_cols) {
        // 简化：在光标所在位置后面加一个光标 span
        // 实际上我们用一个整体的 overlay 更好
    }

    QString result = "<div style='white-space:pre;width:100%;'>" + lines.join("<br>") + "</div>";
    return result;
}

#include "ansiparser.moc"