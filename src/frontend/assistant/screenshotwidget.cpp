#include "screenshotwidget.h"

#include <QPainter>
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

ScreenshotWidget::ScreenshotWidget(const QPixmap &fullScreen, QWidget *parent)
    : QWidget(parent)
    , m_fullScreen(fullScreen)
{
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_TranslucentBackground, false);

    QScreen *screen = QGuiApplication::primaryScreen();
    if (screen) {
        setGeometry(screen->geometry());
    }
    setCursor(Qt::CrossCursor);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
}

void ScreenshotWidget::setActive(bool active)
{
    m_active = active;
    update();
}

bool ScreenshotWidget::isPinned() const
{
    return m_pinned;
}

void ScreenshotWidget::setPinned(bool pinned)
{
    m_pinned = pinned;
    // 无论是否钉住，浮动截图都保持置顶显示在桌面上
    setWindowFlag(Qt::WindowStaysOnTopHint, true);
    show();
    raise();
    update();
}

void ScreenshotWidget::startFloating()
{
    qreal dpr = m_fullScreen.devicePixelRatio();
    QRect srcRect(m_selection.topLeft() * dpr, m_selection.size() * dpr);
    m_captured = m_fullScreen.copy(srcRect);
    m_captured.setDevicePixelRatio(dpr);

    m_state = Floating;
    m_pinned = false;
    QRect globalRect(mapToGlobal(m_selection.topLeft()), m_selection.size());
    setGeometry(globalRect);
    setCursor(Qt::SizeAllCursor);
    setMouseTracking(true);
    show();
    update();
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
            QFont f = font();
            f.setPixelSize(12);
            p.setFont(f);
            QRect textRect = p.boundingRect(QRect(), Qt::AlignCenter, sizeText);
            int tx = sel.left() + 4;
            int ty = sel.bottom() - textRect.height() - 4;
            if (ty < sel.top()) ty = sel.top() + 4;
            p.fillRect(tx - 2, ty - 2, textRect.width() + 4, textRect.height() + 4,
                       QColor(0, 120, 255));
            p.setPen(Qt::white);
            p.drawText(tx, ty + textRect.height() - p.fontMetrics().descent(), sizeText);
        }

        p.setPen(Qt::white);
        QFont f = font();
        f.setPixelSize(13);
        p.setFont(f);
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

        QFont f = font();
        f.setPixelSize(13);
        QFontMetrics fm(f);

        // 功能条：确认 + 保存 + 取消
        QString confirmText = "✓ 确认";
        QString saveText = "保存";
        QString cancelText = "✗ 取消";
        int btnW = qMax(qMax(fm.horizontalAdvance(saveText),
                             fm.horizontalAdvance(cancelText)),
                        fm.horizontalAdvance(confirmText)) + 24;
        int btnH = fm.height() + 12;
        int gap = 4;
        int totalW = btnW * 3 + gap * 2;
        int toolBarY;

        // 功能条固定在选区正下方居中，放不下就放选区上方
        if (m_selection.bottom() + btnH + 20 < height()) {
            toolBarY = m_selection.bottom() + 8;
        } else {
            toolBarY = m_selection.top() - btnH - 8;
        }

        int toolBarX = m_selection.left() + (m_selection.width() - totalW) / 2;

        m_confirmBtn = QRect(toolBarX, toolBarY, btnW, btnH);
        m_saveBtn    = QRect(toolBarX + btnW + gap, toolBarY, btnW, btnH);
        m_cancelBtn  = QRect(toolBarX + (btnW + gap) * 2, toolBarY, btnW, btnH);

        p.setPen(Qt::NoPen);
        p.setBrush(QColor(45, 45, 45, 230));
        p.drawRoundedRect(m_confirmBtn, 4, 4);
        p.drawRoundedRect(m_saveBtn, 4, 4);
        p.drawRoundedRect(m_cancelBtn, 4, 4);

        p.setFont(f);
        p.setPen(Qt::white);
        p.drawText(m_confirmBtn, Qt::AlignCenter, confirmText);
        p.drawText(m_saveBtn, Qt::AlignCenter, saveText);
        p.drawText(m_cancelBtn, Qt::AlignCenter, cancelText);

        QString sizeText = QString("%1 x %2").arg(m_selection.width()).arg(m_selection.height());
        p.drawText(m_selection.left() + 4, m_selection.top() + 4 + fm.ascent(), sizeText);
    }
    else if (m_state == Floating) {
        // 按当前缩放绘制
        if (qFuzzyCompare(m_scale, 1.0)) {
            p.drawPixmap(rect(), m_captured);
        } else {
            QSize scaledSize = m_captured.size() * m_scale;
            p.drawPixmap(rect(), m_captured.scaled(scaledSize,
                                                   Qt::KeepAspectRatio,
                                                   Qt::SmoothTransformation));
        }
        p.setPen(QPen(QColor(0, 120, 255), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(rect().adjusted(0, 0, -1, -1));

        if (m_active) {
            // 当前活动窗口给个更醒目的亮蓝边框
            p.setPen(QPen(QColor(255, 200, 0), 1));
            p.drawRect(rect().adjusted(0, 0, -1, -1));
        }

        if (m_pinned) {
            QFont f = font();
            f.setPixelSize(12);
            p.setFont(f);
            p.fillRect(width() - 26, 2, 24, 20, QColor(0, 120, 255));
            p.setPen(Qt::white);
            p.drawText(QRect(width() - 26, 2, 24, 20), Qt::AlignCenter, "P");
        }

        // 缩放提示
        if (!qFuzzyCompare(m_scale, 1.0)) {
            QFont f = font();
            f.setPixelSize(12);
            p.setFont(f);
            QString tip = QString("%1%").arg(qRound(m_scale * 100));
            QFontMetrics fm(f);
            QRect tipRect(2, 2, fm.horizontalAdvance(tip) + 8, fm.height() + 4);
            p.fillRect(tipRect, QColor(0, 0, 0, 160));
            p.setPen(Qt::white);
            p.drawText(tipRect, Qt::AlignCenter, tip);
        }
    }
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
        if (m_confirmBtn.contains(pt)) {
            // 确认：复制选区到剪贴板并关闭
            qreal dpr = m_fullScreen.devicePixelRatio();
            QRect srcRect(m_selection.topLeft() * dpr, m_selection.size() * dpr);
            QPixmap clipped = m_fullScreen.copy(srcRect);
            clipped.setDevicePixelRatio(dpr);
            if (!clipped.isNull())
                QApplication::clipboard()->setPixmap(clipped);
            close();
        } else if (m_saveBtn.contains(pt)) {
            // 保存：存成文件并进入浮动显示
            qreal dpr = m_fullScreen.devicePixelRatio();
            QRect srcRect(m_selection.topLeft() * dpr, m_selection.size() * dpr);
            m_captured = m_fullScreen.copy(srcRect);
            m_captured.setDevicePixelRatio(dpr);
            saveToDesktop();
            startFloating();
        } else if (m_cancelBtn.contains(pt)) {
            close();
        } else {
            close();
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

void ScreenshotWidget::wheelEvent(QWheelEvent *event)
{
    if (m_state != Floating) return;

    int delta = event->angleDelta().y();
    if (delta > 0) {
        m_scale = qMin(2.0, m_scale + 0.1);
    } else if (delta < 0) {
        m_scale = qMax(0.2, m_scale - 0.1);
    }

    // 按缩放调整窗口尺寸，保持左上角不动
    QSize newSize = m_captured.size() * m_scale;
    resize(newSize);
    update();
    event->accept();
}

void ScreenshotWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_state == Selecting && m_dragging) {
        m_endPos = event->pos();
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
        update();
    }
    else if (m_state == Floating) {
        m_moving = false;
    }
}

void ScreenshotWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
    Q_UNUSED(event);
    if (m_state == Floating) {
        close();
    }
}

void ScreenshotWidget::closeEvent(QCloseEvent *event)
{
    emit dismissed();
    QWidget::closeEvent(event);
}

void ScreenshotWidget::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }

    if (m_state == Selecting) {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            if (m_selection.width() >= 5 && m_selection.height() >= 5) {
                startFloating();
            }
        }
    }
    else if (m_state == Confirming) {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            startFloating();
        }
    }
    else if (m_state == Floating) {
        if (event->key() == Qt::Key_C && event->modifiers() == Qt::ControlModifier) {
            QApplication::clipboard()->setPixmap(m_captured);
        }
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            QApplication::clipboard()->setPixmap(m_captured);
            close();
        }
        if (event->key() == Qt::Key_Plus || event->key() == Qt::Key_Equal) {
            m_scale = qMin(2.0, m_scale + 0.1);
            resize(m_captured.size() * m_scale);
            update();
        }
        if (event->key() == Qt::Key_Minus) {
            m_scale = qMax(0.2, m_scale - 0.1);
            resize(m_captured.size() * m_scale);
            update();
        }
    }
}

// 保存截图到电脑文件（桌面文件夹）
void ScreenshotWidget::saveToDesktop()
{
    if (m_captured.isNull()) return;

    QString dirPath = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (dirPath.isEmpty())
        dirPath = QDir::homePath();

    if (!QDir(dirPath).exists())
        QDir().mkpath(dirPath);

    QString fileName = QString("screenshot_%1.png")
            .arg(QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss_zzz"));
    QString fullPath = dirPath + "/" + fileName;

    m_captured.save(fullPath, "PNG");
}