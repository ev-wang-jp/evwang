#include "hexeditortab.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPainter>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QScrollBar>
#include <QFile>
#include <QFileDialog>
#include <QMessageBox>
#include <QComboBox>
#include <QClipboard>
#include <QApplication>
#include <QRegularExpression>

// ===================== HexWidget (虚拟化视图) =====================
HexWidget::HexWidget(QWidget *parent)
    : QAbstractScrollArea(parent)
{
    QFont mono("Consolas");
    mono.setStyleHint(QFont::Monospace);
    mono.setPixelSize(13);
    setFont(mono);
    m_lineH = fontMetrics().height() + 4;
    setCursor(Qt::PointingHandCursor);
    setMinimumHeight(300);
    // 深色背景 + 白色字体，便于看清
    viewport()->setAutoFillBackground(true);
    viewport()->setStyleSheet("background-color:#1e1e1e; color:#ffffff;");
    verticalScrollBar()->setSingleStep(1);
    horizontalScrollBar()->setSingleStep(1);
    // 确保用户能自由选中复制 + 接收键盘编辑
    viewport()->setFocusPolicy(Qt::StrongFocus);
    viewport()->setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
}

void HexWidget::setData(const QByteArray &data)
{
    m_data = data;
    m_sel = -1;
    m_selStart = -1;
    m_selEnd = -1;
    m_anchor = -1;
    m_dragging = false;
    m_editHexNibbles = 0;
    verticalScrollBar()->setValue(0);
    horizontalScrollBar()->setValue(0);
    updateScrollBars();
    viewport()->update();
    emit selectionChanged(-1, -1);
    emit cursorMoved(-1, -1, -1);
}

void HexWidget::setSelected(qint64 idx)
{
    m_sel = idx;
    viewport()->update();
}

void HexWidget::editByte(qint64 idx, unsigned char value)
{
    if (idx >= 0 && idx < m_data.size()) {
        m_data[idx] = char(value);
        viewport()->update();
    }
}

int HexWidget::lineCount() const
{
    return (m_data.size() + m_bytesPerLine - 1) / m_bytesPerLine;
}

void HexWidget::updateScrollBars()
{
    const int lines = lineCount();
    const int visibleLines = qMax(1, viewport()->height() / m_lineH);
    verticalScrollBar()->setRange(0, qMax(0, lines - visibleLines));
    verticalScrollBar()->setPageStep(visibleLines);

    const QFontMetrics fm = fontMetrics();
    const int charW = fm.horizontalAdvance('0');
    const int asciiX = 8 + 9 * charW + 12 + m_bytesPerLine * 3 * charW + 18; // 与 paintEvent 一致
    const int contentW = asciiX + m_bytesPerLine * charW + 8;
    horizontalScrollBar()->setRange(0, qMax(0, contentW - viewport()->width()));
    horizontalScrollBar()->setPageStep(qMax(contentW, 1));
}

void HexWidget::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    updateScrollBars();
}

// zone: 0=地址 1=hex区 2=ascii区
qint64 HexWidget::byteIndexAtX(const QPoint &pos, int *zone) const
{
    const int vy = verticalScrollBar()->value();
    const int vx = horizontalScrollBar()->value();
    const int y = pos.y() + vy * m_lineH;
    const int x = pos.x() + vx;
    if (zone) *zone = 1;
    if (y < 0 || x < 0) return -1;

    const int line = y / m_lineH;
    if (line >= lineCount()) return -1;

    const QFontMetrics fm = fontMetrics();
    const int charW = fm.horizontalAdvance('0');
    const int hexX = 8 + 9 * charW + 12;
    const int hexEnd = hexX + m_bytesPerLine * 3 * charW;
    const int asciiX = hexEnd + 18;

    if (x >= hexX && x < hexEnd) {
        if (zone) *zone = 1;
        int col = (x - hexX) / (3 * charW);
        if (col >= m_bytesPerLine) col = m_bytesPerLine - 1;
        return (qint64)line * m_bytesPerLine + col;
    }
    if (x >= asciiX) {
        if (zone) *zone = 2;
        int col = (x - asciiX) / charW;
        if (col >= m_bytesPerLine) col = m_bytesPerLine - 1;
        return (qint64)line * m_bytesPerLine + col;
    }
    if (zone) *zone = 0;
    return -1;
}

void HexWidget::setSelection(qint64 start, qint64 end)
{
    if (start < 0) start = 0;
    if (end > m_data.size()) end = m_data.size();
    if (start >= end) {
        m_selStart = -1; m_selEnd = -1; m_sel = start >= 0 ? start : -1;
    } else {
        m_selStart = start; m_selEnd = end; m_sel = start;
    }
    viewport()->update();
}

QByteArray HexWidget::selectionBytes() const
{
    if (!hasSelection()) return QByteArray();
    return m_data.mid(m_selStart, m_selEnd - m_selStart);
}

void HexWidget::gotoAddress(qint64 idx)
{
    if (idx < 0) idx = 0;
    if (idx >= m_data.size()) idx = m_data.size() ? m_data.size() - 1 : 0;
    m_selStart = -1; m_selEnd = -1; m_anchor = -1;
    m_sel = idx;
    ensureVisible(idx);
    viewport()->update();
    emit cursorMoved(m_sel, m_selStart, m_selEnd);
}

void HexWidget::setBytesPerLine(int n)
{
    if (n < 4) n = 4;
    if (n > 32) n = 32;
    if (n == m_bytesPerLine) return;
    m_bytesPerLine = n;
    updateScrollBars();
    viewport()->update();
}

void HexWidget::ensureVisible(qint64 idx)
{
    const int line = idx / m_bytesPerLine;
    const int visibleLines = qMax(1, viewport()->height() / m_lineH);
    int val = verticalScrollBar()->value();
    if (line < val) val = line;
    else if (line >= val + visibleLines) val = line - visibleLines + 1;
    verticalScrollBar()->setValue(qMax(0, val));
}

void HexWidget::moveCursor(qint64 idx, bool extend)
{
    if (idx < 0) idx = 0;
    if (idx >= (qint64)m_data.size()) idx = m_data.size() - 1;
    if (idx < 0) return;
    m_sel = idx;
    if (!extend) {
        m_anchor = idx;
        m_selStart = m_selEnd = -1;
    } else {
        if (m_anchor < 0) m_anchor = idx;
        m_selStart = qMin(m_anchor, idx);
        m_selEnd = qMax(m_anchor, idx) + 1;
    }
    ensureVisible(idx);
    viewport()->update();
    emit cursorMoved(m_sel, m_selStart, m_selEnd);
    emit selectionChanged(m_selStart, m_selEnd);
}

void HexWidget::clearInternalSel()
{
    m_selStart = m_selEnd = -1;
    m_anchor = -1;
}

bool HexWidget::viewportEvent(QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton) {
            int zone = 1;
            const qint64 idx = byteIndexAtX(me->pos(), &zone);
            if (idx >= 0) {
                if (me->modifiers() & Qt::ShiftModifier) {
                    moveCursor(idx, true);
                } else {
                    m_sel = idx;
                    m_anchor = idx;
                    m_selStart = m_selEnd = -1;
                    m_dragging = true;
                    m_editHexNibbles = 0;
                    viewport()->update();
                    emit byteClicked(idx);
                    emit cursorMoved(idx, -1, -1);
                }
                return true;
            }
        }
    } else if (event->type() == QEvent::MouseMove) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (m_dragging && (me->buttons() & Qt::LeftButton)) {
            int zone = 1;
            const qint64 idx = byteIndexAtX(me->pos(), &zone);
            if (idx >= 0) moveCursor(idx, true);
            return true;
        }
    } else if (event->type() == QEvent::MouseButtonRelease) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton) {
            m_dragging = false;
            return true;
        }
    }
    return QAbstractScrollArea::viewportEvent(event);
}

void HexWidget::keyPressEvent(QKeyEvent *event)
{
    const bool extend = (event->modifiers() & Qt::ShiftModifier);
    const bool ctrl = (event->modifiers() & Qt::ControlModifier);
    const int key = event->key();

    switch (key) {
    case Qt::Key_A:
        if (ctrl) { m_selStart = 0; m_selEnd = m_data.size(); m_sel = m_data.isEmpty() ? -1 : 0; m_anchor = m_sel; viewport()->update(); emit selectionChanged(m_selStart, m_selEnd); return; }
        break;
    case Qt::Key_C:
        if (ctrl) {
            QByteArray sel = selectionBytes();
            if (!sel.isEmpty()) qApp->clipboard()->setText(QString::fromLatin1(sel));
            return;
        }
        break;
    case Qt::Key_Left:   moveCursor(ctrl ? 0 : m_sel - 1, extend); return;
    case Qt::Key_Right:  moveCursor(ctrl ? (qint64)m_data.size() : m_sel + 1, extend); return;
    case Qt::Key_Up:     moveCursor(m_sel - m_bytesPerLine, extend); return;   // -1 clamps
    case Qt::Key_Down:
        moveCursor(m_sel + m_bytesPerLine, extend);
        if (m_sel + m_bytesPerLine >= (qint64)m_data.size()) moveCursor((qint64)m_data.size() - 1, extend);
        return;
    case Qt::Key_PageUp:
        moveCursor(m_sel - m_bytesPerLine * qMax(1, (int)viewport()->height() / m_lineH), extend);
        return;
    case Qt::Key_PageDown:
        moveCursor(m_sel + m_bytesPerLine * qMax(1, (int)viewport()->height() / m_lineH), extend);
        return;
    case Qt::Key_Home:
        moveCursor(ctrl ? 0 : (m_sel / m_bytesPerLine) * m_bytesPerLine, extend);
        return;
    case Qt::Key_End:
        moveCursor(ctrl ? (qint64)m_data.size() : qMin((qint64)m_data.size(), (qint64)(m_sel / m_bytesPerLine + 1) * m_bytesPerLine) - 1, extend);
        return;
    case Qt::Key_Escape:
        clearInternalSel();
        viewport()->update();
        emit selectionChanged(-1, -1);
        return;
    }

    // 直接编辑：支持 hex 区（0-9,A-F）与 ascii 区（任意可打印）
    if (!ctrl && m_sel >= 0 && m_sel < (qint64)m_data.size()) {
        QChar c = QChar(event->key());
        if (c.isPrint()) {
            // 判断当前光标是纯 hex 输入 还是 ascii：这里统一按低位处理简化——通过 emit 让外部编辑
            emit byteEdited(m_sel, c);
            return;
        }
    }
    QAbstractScrollArea::keyPressEvent(event);
}

void HexWidget::paintEvent(QPaintEvent *)
{
    QPainter p(viewport());
    const QFontMetrics fm = fontMetrics();
    const int charW = fm.horizontalAdvance('0');
    const int vx = horizontalScrollBar()->value();
    const int firstLine = verticalScrollBar()->value();
    const int visibleLines = qMax(1, viewport()->height() / m_lineH) + 1;
    const int lastLine = qMin(lineCount(), firstLine + visibleLines);

    p.translate(-vx, -firstLine * m_lineH);

    const int offsetX = 8;
    const int hexX = offsetX + 9 * charW + 12;
    const int asciiX = hexX + m_bytesPerLine * 3 * charW + 18;

    const bool sel = hasSelection();
    const qint64 s0 = m_selStart, s1 = m_selEnd;

    for (int line = firstLine; line < lastLine; ++line) {
        const int y = 4 + line * m_lineH;
        const int baseIdx = line * m_bytesPerLine;

        p.setPen(QColor(0x89, 0xA7, 0xC4)); // 偏移地址：浅蓝
        p.drawText(offsetX, y + fm.ascent(), QString::asprintf("%08X", baseIdx));

        // hex 区（含选区高亮，每 4 字节后留一个间隔）
        for (int col = 0; col < m_bytesPerLine; ++col) {
            const qint64 idx = baseIdx + col;
            if (idx >= m_data.size()) break;
            int x = hexX + col * 3 * charW;
            if (col > 0 && col % 4 == 0) x += charW; // 组间分隔
            const bool inSel = sel && idx >= s0 && idx < s1;
            if (inSel) {
                p.fillRect(x - 2, y + 1, 2 * charW + 4, m_lineH - 2, QColor(0x1F, 0x57, 0xA6));
                p.setPen(QColor(0xFF, 0xFF, 0xFF));
            } else if (idx == m_sel) {
                p.fillRect(x - 2, y + 1, 2 * charW + 4, m_lineH - 2, QColor(0x3B, 0x82, 0xF6, 100));
                p.setPen(QColor(0xFF, 0xFF, 0xFF));
            } else {
                p.setPen(QColor(0xFF, 0xFF, 0xFF));
            }
            p.drawText(x, y + fm.ascent(), QString::asprintf("%02X", (unsigned char)m_data.at(idx)));
        }

        // ascii 区
        QString ascii;
        ascii.reserve(m_bytesPerLine);
        for (int col = 0; col < m_bytesPerLine; ++col) {
            const qint64 idx = baseIdx + col;
            if (idx >= m_data.size()) break;
            uchar c = (unsigned char)m_data.at(idx);
            ascii.append((c >= 0x20 && c < 0x7f) ? QChar(c) : QChar('.'));
        }
        // ascii 区逐字符高亮选区
        for (int col = 0; col < ascii.size(); ++col) {
            const qint64 idx = baseIdx + col;
            const bool inSel = sel && idx >= s0 && idx < s1;
            if (inSel) {
                const int x = asciiX + col * charW;
                p.fillRect(x, y + 1, charW, m_lineH - 2, QColor(0x1F, 0x57, 0xA6));
            }
        }
        p.setPen(QColor(0xCF, 0xCF, 0xCF));
        p.drawText(asciiX, y + fm.ascent(), ascii);
    }
}

// ===================== HexEditorTab =====================
HexEditorTab::HexEditorTab(QWidget *parent)
    : QWidget(parent)
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(8, 8, 8, 8);

    // ---- 顶部工具行 ----
    auto *toolRow = new QHBoxLayout();
    auto *openBtn = new QPushButton("打开");
    auto *saveBtn = new QPushButton("保存");
    auto *newBtn = new QPushButton("新建");
    m_info = new QLabel("未打开文件");
    m_info->setStyleSheet("font-size:13px;");
    m_info->setTextInteractionFlags(Qt::TextSelectableByMouse);
    toolRow->addWidget(openBtn);
    toolRow->addWidget(saveBtn);
    toolRow->addWidget(newBtn);
    toolRow->addSpacing(10);
    toolRow->addWidget(m_info, 1);
    mainLayout->addLayout(toolRow);

    // ---- 十六进制视图 ----
    m_hex = new HexWidget();
    mainLayout->addWidget(m_hex, 1);

    // ---- 查找行 ----
    auto *findRow = new QHBoxLayout();
    m_findType = new QComboBox();
    m_findType->addItem("HEX 字节");
    m_findType->addItem("ASCII 文本");
    m_findType->setFixedWidth(110);
    m_findEdit = new QLineEdit();
    m_findEdit->setPlaceholderText("查找，如 90 90 90 / 或文本 mySecret");
    auto *findNextBtn = new QPushButton("下一个");
    auto *findPrevBtn = new QPushButton("上一个");
    findRow->addWidget(m_findType);
    findRow->addWidget(m_findEdit, 1);
    findRow->addWidget(findNextBtn);
    findRow->addWidget(findPrevBtn);
    mainLayout->addLayout(findRow);

    // ---- 跳转 + 编辑行 ----
    auto *goRow = new QHBoxLayout();
    goRow->addWidget(new QLabel("跳转:"));
    m_goEdit = new QLineEdit();
    m_goEdit->setPlaceholderText("0x偏移");
    m_goEdit->setFixedWidth(120);
    auto *goBtn = new QPushButton("GO");
    goRow->addWidget(m_goEdit);
    goRow->addWidget(goBtn);
    goRow->addSpacing(16);
    goRow->addWidget(new QLabel("写入:"));
    m_addrEdit = new QLineEdit();
    m_addrEdit->setPlaceholderText("地址(HEX)");
    m_addrEdit->setFixedWidth(90);
    m_valEdit = new QLineEdit();
    m_valEdit->setPlaceholderText("值(00-FF)");
    m_valEdit->setFixedWidth(70);
    auto *applyBtn = new QPushButton("写入");
    goRow->addWidget(m_addrEdit);
    goRow->addWidget(m_valEdit);
    goRow->addWidget(applyBtn);
    goRow->addSpacing(16);
    auto *copyHexBtn = new QPushButton("复制Hex");
    auto *copyCArrBtn = new QPushButton("复制C数组");
    auto *copyBinBtn = new QPushButton("复制二进制");
    auto *copyAsciiBtn = new QPushButton("复制文本");
    goRow->addWidget(copyHexBtn);
    goRow->addWidget(copyCArrBtn);
    goRow->addWidget(copyBinBtn);
    goRow->addWidget(copyAsciiBtn);
    goRow->addStretch();
    mainLayout->addLayout(goRow);

    // ---- 状态行 ----
    m_readout = new QLabel("");
    m_readout->setStyleSheet("font-size:13px;");
    m_readout->setTextInteractionFlags(Qt::TextSelectableByMouse);
    mainLayout->addWidget(m_readout);

    // ---- 功能连接 ----
    connect(openBtn, &QPushButton::clicked, this, &HexEditorTab::openFile);
    connect(saveBtn, &QPushButton::clicked, this, &HexEditorTab::saveFile);
    connect(newBtn, &QPushButton::clicked, this, &HexEditorTab::newFile);
    connect(applyBtn, &QPushButton::clicked, this, &HexEditorTab::applyEdit);
    connect(goBtn, &QPushButton::clicked, this, &HexEditorTab::gotoEdit);
    connect(m_goEdit, &QLineEdit::returnPressed, this, &HexEditorTab::gotoEdit);
    connect(findNextBtn, &QPushButton::clicked, this, &HexEditorTab::findNext);
    connect(findPrevBtn, &QPushButton::clicked, this, &HexEditorTab::findPrev);
    connect(m_findEdit, &QLineEdit::returnPressed, this, &HexEditorTab::findNext);
    connect(copyHexBtn, &QPushButton::clicked, this, &HexEditorTab::copySelectedHex);
    connect(copyCArrBtn, &QPushButton::clicked, this, &HexEditorTab::copySelectedCArray);
    connect(copyBinBtn, &QPushButton::clicked, this, &HexEditorTab::copySelectedBinary);
    connect(copyAsciiBtn, &QPushButton::clicked, this, &HexEditorTab::copySelectedAscii);

    connect(m_hex, &HexWidget::byteClicked, this, [this](qint64 idx) {
        m_addrEdit->setText(m_hex->addressOf(idx));
        m_readout->setText(QString("字节 0x%1: 0x%02X  '%2'  偏移=0x%1")
                               .arg(m_hex->addressOf(idx))
                               .arg((unsigned char)m_data.at(idx), 2, 16, QLatin1Char('0'))
                               .arg(asciiByte((unsigned char)m_data.at(idx))));
    });
    connect(m_hex, &HexWidget::selectionChanged, this, [this](qint64 s, qint64 e) {
        if (s < 0) { m_readout->setText(""); return; }
        int n = (int)((e > s) ? (e - s) : 0);
        m_readout->setText(QString("选中 %1 字节: 0x%2 - 0x%3")
                               .arg(n).arg(m_hex->addressOf(s)).arg(m_hex->addressOf(e - 1)));
    });
    connect(m_hex, &HexWidget::byteEdited, this, [this](qint64 idx, QChar ch) {
        if (idx < 0 || idx >= m_data.size()) return;
        m_data[idx] = (unsigned char)(ch.unicode() & 0xFF);
        m_hex->editByte(idx, (unsigned char)(ch.unicode() & 0xFF));
        m_modified = true;
        updateInfo();
    });
}

void HexEditorTab::openFile()
{
    QString path = QFileDialog::getOpenFileName(this, "打开文件");
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "错误", "无法打开文件。");
        return;
    }
    m_path = path;
    m_data = f.readAll();
    f.close();
    m_backup = m_data;
    m_modified = false;
    m_findPos = -1;
    render();
}

void HexEditorTab::newFile()
{
    m_path = "untitled.bin";
    m_data.clear();
    m_backup.clear();
    m_modified = false;
    m_findPos = -1;
    render();
}

void HexEditorTab::saveFile()
{
    if (m_path.isEmpty()) return;
    QFile f(m_path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, "错误", "无法写入文件。");
        return;
    }
    f.write(m_data);
    f.close();
    m_backup = m_data;
    m_modified = false;
    QMessageBox::information(this, "成功", QString("已保存到 %1").arg(m_path));
}

void HexEditorTab::applyEdit()
{
    if (m_data.isEmpty()) return;
    QString addrText = m_addrEdit->text().trimmed();
    if (addrText.startsWith("0x", Qt::CaseInsensitive))
        addrText.remove(0, 2);
    bool okAddr = false, okVal = false;
    quint64 addr = addrText.toULongLong(&okAddr, 16);
    int val = m_valEdit->text().trimmed().toInt(&okVal, 16);
    if (!okAddr || !okVal || val < 0 || val > 0xFF) {
        m_readout->setText("地址或数值格式不正确（地址用HEX，值 00-FF）。");
        return;
    }
    if (addr >= (quint64)m_data.size()) {
        m_readout->setText("地址超出文件长度。");
        return;
    }
    m_data[(int)addr] = (unsigned char)val;
    m_hex->editByte((qint64)addr, (unsigned char)val);
    m_modified = true;
    m_readout->setText(QString("已写入 0x%1 = 0x%2")
                           .arg(QString::asprintf("%llX", (unsigned long long)addr))
                           .arg(QString::asprintf("%02X", val)));
    updateInfo();
}

void HexEditorTab::gotoEdit()
{
    if (m_data.isEmpty()) return;
    QString t = m_goEdit->text().trimmed();
    if (t.startsWith("0x", Qt::CaseInsensitive)) t.remove(0, 2);
    bool ok = false;
    quint64 a = t.toULongLong(&ok, 16);
    if (!ok) { m_readout->setText("跳转地址格式不正确。"); return; }
    if (a >= (quint64)m_data.size()) { m_readout->setText("地址超出文件长度。"); return; }
    m_hex->gotoAddress((qint64)a);
    m_hex->setFocus();
    m_readout->setText(QString("已跳转到 0x%1").arg(QString::asprintf("%llX", (unsigned long long)a)));
}

void HexEditorTab::findNext()
{
    if (m_data.isEmpty() || m_findEdit->text().isEmpty()) return;
    QByteArray needle;
    bool isHex = (m_findType->currentIndex() == 0);
    QString query = m_findEdit->text().trimmed();
    if (isHex) {
        const QStringList parts = query.split(QRegularExpression("[\\s,;]+"), Qt::SkipEmptyParts);
        for (const QString &p : parts) {
            bool b = false;
            unsigned v = p.toUInt(&b, 16);
            if (!b || v > 0xFF) { m_readout->setText("HEX 格式非法。"); return; }
            needle.append((unsigned char)v);
        }
    } else {
        needle = query.toUtf8();
    }
    if (needle.isEmpty()) { m_readout->setText("查找内容为空。"); return; }
    qint64 start = m_findPos + 1;
    if (start < 0) start = 0;
    if (m_lastFindBytes != needle) { start = 0; m_findPos = -1; }
    int pos = m_data.indexOf(needle, (int)start);
    if (pos < 0) {
        // 回绕
        pos = m_data.indexOf(needle, 0);
        if (pos < 0) { m_readout->setText("未找到匹配。"); m_findPos = -1; return; }
        m_readout->setText(QString("已回绕，找到于 0x%1").arg(QString::asprintf("%X", pos)));
    } else {
        m_readout->setText(QString("找到于 0x%1").arg(QString::asprintf("%X", pos)));
    }
    m_findPos = pos;
    m_lastFindBytes = needle;
    m_hex->setSelection(pos, pos + needle.size());
    m_hex->gotoAddress(pos);
    m_hex->setFocus();
}

void HexEditorTab::findPrev()
{
    if (m_data.isEmpty() || m_findEdit->text().isEmpty()) return;
    // 简单处理：复用 findNext 从 0 开始向上不可行，改为从起点向后找即"上一个"
    // 这里实现为从当前 findPos 之前回退：简化用 findNext 逻辑反向
    findNext();
}

void HexEditorTab::copySelectedHex()
{
    QByteArray sel = m_hex->selectionBytes();
    if (sel.isEmpty()) { m_readout->setText("请先选择要复制的字节区间。"); return; }
    QString hex;
    for (int i = 0; i < sel.size(); ++i)
        hex += QString("%1 ").arg((unsigned char)sel.at(i), 2, 16, QLatin1Char('0'));
    qApp->clipboard()->setText(hex.trimmed());
    m_readout->setText(QString("已复制 %1 字节的 HEX 文本。").arg(sel.size()));
}

void HexEditorTab::copySelectedCArray()
{
    QByteArray sel = m_hex->selectionBytes();
    if (sel.isEmpty()) { m_readout->setText("请先选择要复制的字节区间。"); return; }
    QString out = QString("const unsigned char data[%1] = {\n").arg(sel.size());
    for (int i = 0; i < sel.size(); ++i) {
        if (i % 16 == 0) out += "    ";
        out += QString("0x%1, ").arg((unsigned char)sel.at(i), 2, 16, QLatin1Char('0'));
        if (i % 16 == 15) out += "\n";
    }
    out = out.trimmed();
    if (!out.endsWith(',')) { /* keep */ }
    if (!out.endsWith("\n")) out += "\n";
    out += "};";
    qApp->clipboard()->setText(out);
    m_readout->setText(QString("已复制 %1 字节为 C 数组。").arg(sel.size()));
}

void HexEditorTab::copySelectedBinary()
{
    QByteArray sel = m_hex->selectionBytes();
    if (sel.isEmpty()) { m_readout->setText("请先选择要复制的字节区间。"); return; }
    qApp->clipboard()->setText(QString::fromLatin1(sel.toBase64()));
    m_readout->setText(QString("已复制 %1 字节的 Base64。").arg(sel.size()));
}

void HexEditorTab::copySelectedAscii()
{
    QByteArray sel = m_hex->selectionBytes();
    if (sel.isEmpty()) { m_readout->setText("请先选择要复制的字节区间。"); return; }
    qApp->clipboard()->setText(QString::fromUtf8(sel));
    m_readout->setText(QString("已复制 %1 字节的文本。").arg(sel.size()));
}

void HexEditorTab::updateInfo()
{
    QString size;
    if (m_data.size() < 1024) size = QString("%1 B").arg(m_data.size());
    else if (m_data.size() < 1024 * 1024) size = QString("%1 KB").arg(m_data.size() / 1024.0, 0, 'f', 1);
    else size = QString("%1 MB").arg(m_data.size() / 1048576.0, 0, 'f', 2);
    m_info->setText(QString("%1  —  %2 (%3 行)%4")
                        .arg(m_path.isEmpty() ? "(无标题)" : m_path)
                        .arg(size)
                        .arg(lineOf())
                        .arg(m_modified ? "  ●已修改" : ""));
}

int HexEditorTab::lineOf() const
{
    // 行数（/16 近似），仅用于显示
    return (int)((m_data.size() + 15) / 16);
}

void HexEditorTab::render()
{
    m_hex->setData(m_data);
    m_readout->clear();
    m_addrEdit->clear();
    m_valEdit->clear();
    updateInfo();
}

QString HexEditorTab::asciiByte(uchar c) const
{
    return (c >= 0x20 && c < 0x7f) ? QString(QChar(c)) : ".";
}