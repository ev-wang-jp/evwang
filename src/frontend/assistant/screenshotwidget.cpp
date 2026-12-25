#include "screenshotwidget.h"

#define _USE_MATH_DEFINES
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QCloseEvent>
#include <QWheelEvent>
#include <QApplication>
#include <QClipboard>
#include <QScreen>
#include <QGuiApplication>
#include <QFontMetrics>
#include <QStandardPaths>
#include <QDir>
#include <QDateTime>
#include <QFile>
#include <QImage>
#include <QPolygon>
#include <cmath>

static const QColor kSwatches[8] = {
    QColor(255, 60, 60),
    QColor(255, 165, 0),
    QColor(255, 230, 0),
    QColor(0, 200, 80),
    QColor(0, 180, 255),
    QColor(60, 100, 255),
    QColor(200, 60, 255),
    QColor(255, 255, 255),
};

ScreenshotWidget::ScreenshotWidget(const QPixmap &fullScreen, QWidget *parent)
    : QWidget(parent)
    , m_fullScreen(fullScreen)
{
    auto lg = [](const QString &s) {
        QFile f("C:/evwang_screenshot_log.txt");
        if (f.open(QIODevice::Append | QIODevice::Text))
            QTextStream(&f) << QDateTime::currentDateTime().toString("hh:mm:ss.zzz") << " [ctor] " << s << "\n";
    };
    lg(QString("ENTER fullScreen null=%1 size=%2 dpr=%3")
       .arg(fullScreen.isNull()).arg(fullScreen.size().width()).arg(fullScreen.devicePixelRatio()));

    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_TranslucentBackground, false);
    lg("window flags set");

    QScreen *screen = QGuiApplication::primaryScreen();
    if (screen) {
        setGeometry(screen->geometry());
        lg(QString("geometry set: x=%1 y=%2 w=%3 h=%4")
           .arg(screen->geometry().x()).arg(screen->geometry().y())
           .arg(screen->geometry().width()).arg(screen->geometry().height()));
    }
    setCursor(Qt::CrossCursor);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    lg("EXIT ctor");
}

void ScreenshotWidget::setActive(bool active) { m_active = active; update(); }
bool ScreenshotWidget::isPinned() const { return m_pinned; }

void ScreenshotWidget::pinCurrent()
{
    // Confirming 状态：直接完成并转为浮动钉住
    if (m_state == Confirming && !m_selection.isNull()) {
        m_captured = capturedWithAnnotations();
        m_state = Floating;
        m_pinned = true;
        QRect globalRect(mapToGlobal(m_selection.topLeft()), m_selection.size());
        setGeometry(globalRect);
        setCursor(Qt::SizeAllCursor);
        show();
        raise();
        setFocus();
        update();
    } else if (m_state == Floating) {
        // 浮动状态：切换钉住
        setPinned(!m_pinned);
    }
}

void ScreenshotWidget::setPinned(bool pinned)
{
    m_pinned = pinned;
    setWindowFlag(Qt::WindowStaysOnTopHint, true);
    show();
    raise();
    update();
}

void ScreenshotWidget::pushUndo()
{
    // 标注完成时调用：清空 redo 栈（新操作让旧 redo 失效）
    m_undoStack.clear();
}

void ScreenshotWidget::undo()
{
    // 撤销：把最后一条标注移到 redo 栈
    if (m_annotations.isEmpty()) return;
    m_undoStack.append(m_annotations.last());
    m_annotations.removeLast();
    update();
}

void ScreenshotWidget::drawAnnotation(QPainter &p, const Annotation &a)
{
    QPen pen(a.color);
    pen.setWidth(a.thickness);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    switch (a.tool) {
    case Pen: {
        if (a.penPath.size() < 2) break;
        for (int i = 1; i < a.penPath.size(); ++i) {
            p.drawLine(a.penPath[i - 1], a.penPath[i]);
        }
        break;
    }
    case Rect:
        p.drawRect(QRect(a.start, a.end).normalized());
        break;
    case Ellipse:
        p.drawEllipse(QRect(a.start, a.end).normalized());
        break;
    case Arrow: {
        QLineF line(a.start, a.end);
        p.drawLine(line);
        double angle = std::atan2(-line.dy(), line.dx());
        double headLen = qMax(10.0, a.thickness * 3.0);
        QPointF arrowP1 = a.end - QPointF(
            std::cos(angle + M_PI / 6) * headLen,
            std::sin(angle + M_PI / 6) * headLen);
        QPointF arrowP2 = a.end - QPointF(
            std::cos(angle - M_PI / 6) * headLen,
            std::sin(angle - M_PI / 6) * headLen);
        QPolygon head;
        head << a.end << arrowP1.toPoint() << arrowP2.toPoint();
        p.setBrush(a.color);
        p.drawPolygon(head);
        break;
    }
    case Text: {
        QFont f = p.font();
        f.setPixelSize(a.thickness * 6 + 10);
        p.setFont(f);
        p.drawText(QPointF(a.start), a.text);
        break;
    }
    case Mosaic: {
        QRect r = QRect(a.start, a.end).normalized();
        if (r.width() <= 2 || r.height() <= 2) break;
        // 用选区区域做马赛克：缩小再放大
        QPixmap region = m_fullScreen.copy(
            QRect(r.topLeft() * m_fullScreen.devicePixelRatio(),
                  r.size() * m_fullScreen.devicePixelRatio()));
        if (region.isNull()) break;
        int block = qMax(4, a.thickness * 2);
        QSize small(r.width() / block, r.height() / block);
        QPixmap smallPix = region.scaled(small, Qt::IgnoreAspectRatio, Qt::FastTransformation);
        QPixmap blurred = smallPix.scaled(region.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation);
        p.drawPixmap(r, blurred);
        break;
    }
    default:
        break;
    }
}

void ScreenshotWidget::renderAnnotations(QPainter &p, const QRect &targetRect)
{
    Q_UNUSED(targetRect);
    for (const auto &a : m_annotations) drawAnnotation(p, a);
    if (m_currentTool != None && (m_currentAnno.tool != None))
        drawAnnotation(p, m_currentAnno);
    if (m_textEditing) {
        QFont f = p.font();
        f.setPixelSize(m_thickness * 6 + 10);
        p.setFont(f);
        p.setPen(m_color);
        QString shown = m_textBuffer + "|";
        p.drawText(QPointF(m_textPos), shown);
    }
}

QPixmap ScreenshotWidget::capturedWithAnnotations() const
{
    qreal dpr = m_fullScreen.devicePixelRatio();
    QRect srcRect(m_selection.topLeft() * dpr, m_selection.size() * dpr);
    QPixmap base = m_fullScreen.copy(srcRect);
    base.setDevicePixelRatio(dpr);

    QPixmap withAnno = base;
    QPainter p(&withAnno);
    p.scale(dpr, dpr);
    for (const auto &a : m_annotations) {
        const_cast<ScreenshotWidget*>(this)->drawAnnotation(p, a);
    }
    p.end();
    return withAnno;
}

void ScreenshotWidget::startFloating()
{
    m_captured = capturedWithAnnotations();
    m_state = Floating;
    m_pinned = false;
    QRect globalRect(mapToGlobal(m_selection.topLeft()), m_selection.size());
    setGeometry(globalRect);
    setCursor(Qt::SizeAllCursor);
    setMouseTracking(true);
    show();
    update();
}

QRect ScreenshotWidget::toolbarRect() const
{
    if (m_selection.isNull()) return QRect();
    const int h = 64;
    const int w = 760;
    int y = (m_selection.bottom() + h + 20 < height())
        ? m_selection.bottom() + 8
        : m_selection.top() - h - 8;
    int x = m_selection.left() + (m_selection.width() - w) / 2;
    if (x < 4) x = 4;
    if (x + w > width() - 4) x = width() - w - 4;
    return QRect(x, y, w, h);
}

bool ScreenshotWidget::hitToolbar(const QPoint &pos) const
{
    return toolbarRect().contains(pos);
}

void ScreenshotWidget::applyToolbarClick(const QPoint &pos)
{
    auto in = [&](const QRect &r) { return r.contains(pos); };

    if (in(m_confirmBtn)) {
        QPixmap img = capturedWithAnnotations();
        if (!img.isNull()) QApplication::clipboard()->setPixmap(img);
        close();
        return;
    }
    if (in(m_saveBtn)) {
        m_captured = capturedWithAnnotations();
        saveToDesktop();
        startFloating();
        return;
    }
    if (in(m_cancelBtn)) { close(); return; }
    if (in(m_btnCopy)) {
        QPixmap img = capturedWithAnnotations();
        if (!img.isNull()) QApplication::clipboard()->setPixmap(img);
        return;
    }
    if (in(m_btnUndo)) { undo(); return; }

    if (in(m_toolPen))   { m_currentTool = Pen; return; }
    if (in(m_toolRect))  { m_currentTool = Rect; return; }
    if (in(m_toolEllipse)) { m_currentTool = Ellipse; return; }
    if (in(m_toolArrow)) { m_currentTool = Arrow; return; }
    if (in(m_toolText))  { m_currentTool = Text; return; }
    if (in(m_toolMosaic)) { m_currentTool = Mosaic; return; }

    for (int i = 0; i < 8; ++i) {
        if (in(m_colorSwatches[i])) { m_color = kSwatches[i]; return; }
    }
    if (in(m_thinBtn))  { m_thickness = 2; return; }
    if (in(m_midBtn))   { m_thickness = 3; return; }
    if (in(m_thickBtn)) { m_thickness = 6; return; }
}

void ScreenshotWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);

    if (m_state == Selecting) {
        p.drawPixmap(rect(), m_fullScreen);
        p.fillRect(rect(), QColor(0, 0, 0, 120));

        if (m_dragging) {
            QRect sel = QRect(m_startPos, m_endPos).normalized();
            p.setClipRect(sel);
            p.drawPixmap(rect(), m_fullScreen);
            p.setClipRect(QRect(), Qt::NoClip);
            p.setPen(QPen(QColor(0, 120, 255), 2));
            p.setBrush(Qt::NoBrush);
            p.drawRect(sel);

            QString sizeText = QString("%1 x %2").arg(sel.width()).arg(sel.height());
            QFont f = font(); f.setPixelSize(12); p.setFont(f);
            QRect textRect = p.boundingRect(QRect(), Qt::AlignCenter, sizeText);
            int tx = sel.left() + 4;
            int ty = sel.bottom() - textRect.height() - 4;
            if (ty < sel.top()) ty = sel.top() + 4;
            p.fillRect(tx - 2, ty - 2, textRect.width() + 4, textRect.height() + 4, QColor(0, 120, 255));
            p.setPen(Qt::white);
            p.drawText(tx, ty + textRect.height() - p.fontMetrics().descent(), sizeText);
        }

        // 放大镜
        if (!m_magnifierPixmap.isNull()) {
            QRect magRect(m_magnifierPos.x() - 80, m_magnifierPos.y() - 100, 160, 100);
            if (magRect.left() < 0) magRect.moveLeft(0);
            if (magRect.top() < 0) magRect.moveTop(0);
            p.fillRect(magRect, QColor(30, 30, 30, 230));
            p.drawPixmap(magRect.adjusted(4, 4, -4, -4), m_magnifierPixmap);
            p.setPen(QPen(Qt::red, 1));
            p.drawLine(magRect.center().x(), magRect.top(), magRect.center().x(), magRect.bottom());
            p.drawLine(magRect.left(), magRect.center().y(), magRect.right(), magRect.center().y());
        }

        p.setPen(Qt::white);
        QFont f = font(); f.setPixelSize(13); p.setFont(f);
        p.drawText(rect().adjusted(0, 0, 0, -30), Qt::AlignHCenter | Qt::AlignBottom,
                   "拖动选择截图区域 | 按 Esc 取消");
    }
    else if (m_state == Confirming) {
        p.drawPixmap(rect(), m_fullScreen);
        p.fillRect(rect(), QColor(0, 0, 0, 120));

        p.setClipRect(m_selection);
        p.drawPixmap(rect(), m_fullScreen);
        p.setClipRect(QRect(), Qt::NoClip);

        p.setPen(QPen(QColor(0, 120, 255), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(m_selection);

        // 在选区内绘制已有标注
        p.setClipRect(m_selection);
        renderAnnotations(p, m_selection);
        p.setClipRect(QRect(), Qt::NoClip);

        // 工具栏背景
        QRect tb = toolbarRect();
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(40, 40, 42, 245));
        p.drawRoundedRect(tb, 8, 8);

        QFont f = font(); f.setPixelSize(12); p.setFont(f);
        QFontMetrics fm(f);

        int pad = 10;
        int row1Y = tb.top() + 8;     // 第一行 y
        int row2Y = tb.top() + 38;    // 第二行 y
        int cellW = 62;               // 每个工具按钮宽
        int btnH = 24;

        // ===== 第一行：6 个工具按钮 =====
        int tx = tb.left() + pad;
        auto drawToolBtn = [&](QRect &out, const QString &text, bool active) {
            QRect r(tx, row1Y, cellW - 4, btnH);
            out = r;
            p.setBrush(active ? QColor(0, 120, 255) : QColor(60, 60, 62));
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(r, 4, 4);
            p.setPen(active ? Qt::white : QColor(220, 220, 220));
            p.drawText(r, Qt::AlignCenter, text);
            tx += cellW;
        };
        drawToolBtn(m_toolPen,     "✏ 画笔", m_currentTool == Pen);
        drawToolBtn(m_toolRect,    "▭ 矩形", m_currentTool == Rect);
        drawToolBtn(m_toolEllipse, "◯ 椭圆", m_currentTool == Ellipse);
        drawToolBtn(m_toolArrow,   "→ 箭头", m_currentTool == Arrow);
        drawToolBtn(m_toolText,    "T 文字", m_currentTool == Text);
        drawToolBtn(m_toolMosaic,  "▦ 模糊", m_currentTool == Mosaic);

        // ===== 第一行右侧：8 色色块 =====
        int swSize = 16;
        int swStartX = tb.right() - pad - 8 * (swSize + 4);
        for (int i = 0; i < 8; ++i) {
            QRect sr(swStartX + i * (swSize + 4), row1Y + 4, swSize, swSize);
            m_colorSwatches[i] = sr;
            p.setBrush(kSwatches[i]);
            p.setPen(m_color == kSwatches[i] ? QPen(Qt::white, 2) : QPen(QColor(90,90,90), 1));
            p.drawRect(sr);
        }

        // ===== 第二行左侧：撤销 / 复制 =====
        int smallW = 50;
        m_btnUndo = QRect(tb.left() + pad, row2Y, smallW, btnH);
        m_btnCopy = QRect(m_btnUndo.right() + 6, row2Y, smallW, btnH);
        auto drawSmallBtn = [&](const QRect &r, const QString &text) {
            p.setBrush(QColor(60, 60, 62));
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(r, 4, 4);
            p.setPen(QColor(220, 220, 220));
            p.drawText(r, Qt::AlignCenter, text);
        };
        drawSmallBtn(m_btnUndo, "↶ 撤销");
        drawSmallBtn(m_btnCopy,  "复制");

        // ===== 第二行中间：粗细 =====
        int thickStartX = m_btnCopy.right() + 16;
        m_thinBtn  = QRect(thickStartX, row2Y, 36, btnH);
        m_midBtn   = QRect(thickStartX + 42, row2Y, 36, btnH);
        m_thickBtn = QRect(thickStartX + 84, row2Y, 36, btnH);
        drawSmallBtn(m_thinBtn,  "细");
        drawSmallBtn(m_midBtn,   "中");
        drawSmallBtn(m_thickBtn, "粗");

        // ===== 第二行右侧：确认 / 保存 / 取消 =====
        int opW = 62;
        int opH = btnH;
        m_cancelBtn  = QRect(tb.right() - pad - opW, row2Y, opW, opH);
        m_saveBtn    = QRect(m_cancelBtn.left() - opW - 6, row2Y, opW, opH);
        m_confirmBtn = QRect(m_saveBtn.left() - opW - 6, row2Y, opW, opH);
        auto drawActionBtn = [&](const QRect &r, const QString &text, const QColor &bg) {
            p.setBrush(bg); p.setPen(Qt::NoPen);
            p.drawRoundedRect(r, 4, 4);
            p.setPen(Qt::white);
            p.drawText(r, Qt::AlignCenter, text);
        };
        drawActionBtn(m_confirmBtn, "✓ 确认", QColor(46, 139, 46));
        drawActionBtn(m_saveBtn,    "保存",    QColor(60, 100, 200));
        drawActionBtn(m_cancelBtn,  "✗ 取消",  QColor(178, 60, 60));

        // 尺寸提示（选区左上角内）
        QString sizeText = QString("%1 x %2").arg(m_selection.width()).arg(m_selection.height());
        int sw = fm.horizontalAdvance(sizeText);
        p.fillRect(m_selection.left() + 2, m_selection.top() + 2, sw + 8, fm.ascent() + 6, QColor(0, 0, 0, 160));
        p.setPen(Qt::white);
        p.drawText(QPointF(m_selection.left() + 6, m_selection.top() + 4 + fm.ascent()), sizeText);
    }
    else if (m_state == Floating) {
        if (qFuzzyCompare(m_scale, 1.0)) {
            p.drawPixmap(rect(), m_captured);
        } else {
            QSize scaledSize = m_captured.size() * m_scale;
            p.drawPixmap(rect(), m_captured.scaled(scaledSize, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        }
        p.setPen(QPen(QColor(0, 120, 255), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(rect().adjusted(0, 0, -1, -1));

        if (m_pinned) {
            QFont f = font(); f.setPixelSize(12); p.setFont(f);
            p.fillRect(width() - 26, 2, 24, 20, QColor(0, 120, 255));
            p.setPen(Qt::white);
            p.drawText(QRect(width() - 26, 2, 24, 20), Qt::AlignCenter, "P");
        }
        if (!qFuzzyCompare(m_scale, 1.0)) {
            QFont f = font(); f.setPixelSize(12); p.setFont(f);
            QString tip = QString("%1%").arg(qRound(m_scale * 100));
            p.fillRect(QRect(2, 2, 50, 18), QColor(0, 0, 0, 160));
            p.setPen(Qt::white);
            p.drawText(QRect(2, 2, 50, 18), Qt::AlignCenter, tip);
        }
    }
}

void ScreenshotWidget::updateMagnifier(const QPoint &globalPos)
{
    QPoint center = mapFromGlobal(globalPos);
    if (!rect().contains(center)) return;

    const int size = 12;
    const int half = size / 2;
    QRect grabRect(center.x() - half, center.y() - half, size, size);
    grabRect = grabRect.intersected(rect());
    if (grabRect.width() <= 0 || grabRect.height() <= 0) return;

    qreal dpr = m_fullScreen.devicePixelRatio();
    QRectF srcRectF(QPointF(grabRect.topLeft()) * dpr,
                   QSizeF(grabRect.size()) * dpr);
    QRect srcRect = srcRectF.toRect();
    if (srcRect.width() <= 0 || srcRect.height() <= 0) return;

    QPixmap region = m_fullScreen.copy(srcRect);
    if (region.isNull()) return;
    m_magnifierPixmap = region.scaled(160, 100, Qt::KeepAspectRatio, Qt::FastTransformation);
    m_magnifierPos = center;
}

void ScreenshotWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) return;

    if (m_state == Selecting) {
        m_startPos = event->pos();
        m_endPos = event->pos();
        m_dragging = true;
    }
    else if (m_state == Confirming) {
        QPoint pt = event->pos();
        if (hitToolbar(pt)) {
            applyToolbarClick(pt);
            update();
            return;
        }
        if (m_currentTool == None) {
            close();
            return;
        }
        // 在选区内开始绘制标注
        if (m_selection.contains(pt)) {
            m_currentAnno = Annotation();
            m_currentAnno.tool = m_currentTool;
            m_currentAnno.start = pt;
            m_currentAnno.end = pt;
            m_currentAnno.color = m_color;
            m_currentAnno.thickness = m_thickness;
            if (m_currentTool == Pen) {
                m_currentAnno.penPath.append(pt);
            }
            if (m_currentTool == Text) {
                m_textEditing = true;
                m_textPos = pt;
                m_textBuffer.clear();
            }
            m_dragging = true;
        }
    }
    else if (m_state == Floating) {
        m_dragOffset = event->pos();
        m_moving = true;
        raise();
        activateWindow();
        setFocus();
    }
}

void ScreenshotWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_state == Selecting) {
        updateMagnifier(event->globalPosition().toPoint());
        if (m_dragging) {
            m_endPos = event->pos();
            update();
        }
    }
    else if (m_state == Confirming && m_dragging) {
        m_currentAnno.end = event->pos();
        if (m_currentTool == Pen) m_currentAnno.penPath.append(event->pos());
        update();
    }
    else if (m_state == Floating && m_moving) {
        move(event->globalPosition().toPoint() - m_dragOffset);
    }
}

void ScreenshotWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) return;

    if (m_state == Selecting && m_dragging) {
        m_dragging = false;
        m_selection = QRect(m_startPos, m_endPos).normalized();
        if (m_selection.width() < 5 || m_selection.height() < 5) {
            close();
            return;
        }
        m_state = Confirming;
        setCursor(Qt::ArrowCursor);
        m_magnifierPixmap = QPixmap();
        update();
    }
    else if (m_state == Confirming && m_dragging) {
        m_dragging = false;
        if (m_currentTool != Text) {
            m_annotations.append(m_currentAnno);
            m_currentAnno = Annotation();
            pushUndo();  // 新标注让旧 redo 失效
        }
        update();
    }
    else if (m_state == Floating) {
        m_moving = false;
    }
}

void ScreenshotWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
    Q_UNUSED(event);
    if (m_state == Floating) close();
    if (m_state == Confirming && m_textEditing) {
        m_currentAnno.text = m_textBuffer;
        m_currentAnno.start = m_textPos;
        m_annotations.append(m_currentAnno);
        m_textEditing = false;
        m_textBuffer.clear();
        update();
    }
}

void ScreenshotWidget::wheelEvent(QWheelEvent *event)
{
    if (m_state != Floating) return;
    int delta = event->angleDelta().y();
    if (delta > 0) m_scale = qMin(2.0, m_scale + 0.1);
    else if (delta < 0) m_scale = qMax(0.2, m_scale - 0.1);
    resize(m_captured.size() * m_scale);
    update();
    event->accept();
}

void ScreenshotWidget::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        if (m_textEditing) { m_textEditing = false; m_textBuffer.clear(); update(); return; }
        close();
        return;
    }

    // 文本编辑模式：直接收字符
    if (m_state == Confirming && m_textEditing) {
        if (event->key() == Qt::Key_Backspace) {
            if (!m_textBuffer.isEmpty()) m_textBuffer.chop(1);
        } else if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            m_currentAnno.text = m_textBuffer;
            m_currentAnno.start = m_textPos;
            m_annotations.append(m_currentAnno);
            m_textEditing = false;
            m_textBuffer.clear();
        } else if (!event->text().isEmpty()) {
            m_textBuffer += event->text();
        }
        update();
        return;
    }

    if (event->modifiers() & Qt::ControlModifier) {
        if (event->key() == Qt::Key_Z) { undo(); return; }
        if (event->key() == Qt::Key_C && m_state == Floating) {
            QApplication::clipboard()->setPixmap(m_captured);
            return;
        }
    }

    if (m_state == Confirming) {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            QPixmap img = capturedWithAnnotations();
            if (!img.isNull()) QApplication::clipboard()->setPixmap(img);
            close();
        }
    }
    else if (m_state == Floating) {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            QApplication::clipboard()->setPixmap(m_captured);
            close();
        }
        if (event->key() == Qt::Key_Plus || event->key() == Qt::Key_Equal) {
            m_scale = qMin(2.0, m_scale + 0.1);
            resize(m_captured.size() * m_scale); update();
        }
        if (event->key() == Qt::Key_Minus) {
            m_scale = qMax(0.2, m_scale - 0.1);
            resize(m_captured.size() * m_scale); update();
        }
    }
}

void ScreenshotWidget::closeEvent(QCloseEvent *event)
{
    emit dismissed();
    QWidget::closeEvent(event);
}

void ScreenshotWidget::saveToDesktop()
{
    if (m_captured.isNull()) return;
    QString dirPath = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (dirPath.isEmpty()) dirPath = QDir::homePath();
    if (!QDir(dirPath).exists()) QDir().mkpath(dirPath);

    QString fileName = QString("screenshot_%1.png")
            .arg(QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss_zzz"));
    m_captured.save(dirPath + "/" + fileName, "PNG");
}