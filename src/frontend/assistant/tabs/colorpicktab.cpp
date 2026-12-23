#include "colorpicktab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QScreen>
#include <QGuiApplication>
#include <QCursor>
#include <QApplication>
#include <QClipboard>
#include <QImage>
#include <QPainter>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QPaintEvent>
#include <QFontMetrics>

// ---------------- 全屏精确取色覆盖层 ----------------
ColorPickerOverlay::ColorPickerOverlay(QWidget *parent)
    : QWidget(parent)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_DeleteOnClose);

    // 定位到鼠标所在的屏幕，并抓取该屏幕
    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    m_screenTopLeft = screen->geometry().topLeft();
    setGeometry(screen->geometry());

    m_screen = grabCurrentScreen();
    m_pos = QCursor::pos();
    updatePixel(m_pos);

    setMouseTracking(true);
    grabKeyboard(); // 接收 Esc
    setCursor(Qt::BlankCursor); // 隐藏系统光标，自绘准星
    show();
    raise();
    activateWindow();
    setFocus();
}

QPixmap ColorPickerOverlay::grabCurrentScreen()
{
    QScreen *screen = QGuiApplication::screenAt(m_screenTopLeft + QPoint(5, 5));
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    return screen->grabWindow(0);
}

QColor ColorPickerOverlay::pixelAt(const QPoint &p)
{
    if (m_screen.isNull())
        return QColor();
    const QPoint local = p - m_screenTopLeft;
    if (local.x() < 0 || local.y() < 0 || local.x() >= m_screen.width() || local.y() >= m_screen.height())
        return QColor();
    QImage img = m_screen.toImage().convertToFormat(QImage::Format_RGB888);
    return img.pixelColor(local);
}

void ColorPickerOverlay::updatePixel(const QPoint &pos)
{
    m_pos = pos;
    m_color = pixelAt(pos);
    update();
}

void ColorPickerOverlay::mouseMoveEvent(QMouseEvent *event)
{
    updatePixel(event->globalPosition().toPoint());
}

void ColorPickerOverlay::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        emit colorPicked(m_color, m_pos);
        close();
    }
}

void ColorPickerOverlay::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    QWidget::keyPressEvent(event);
}

void ColorPickerOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    // 底层原屏幕 + 半透明暗化（除准星周围外）
    if (!m_screen.isNull())
        p.drawPixmap(rect().topLeft(), m_screen);
    p.fillRect(rect(), QColor(0, 0, 0, 70));

    // 放大镜区域（以鼠标为中心的正方形）
    const int lens = 140; // 放大镜边长(px)
    const QRect lensRect(m_pos.x() - lens / 2, m_pos.y() - lens / 2, lens, lens);

    // 从截图取一小块并按 m_zoom 放大绘制
    const int src = qMax(2, lens / m_zoom);
    const QPoint topLeft = m_screenTopLeft;
    QRect srcRect(m_pos.x() - topLeft.x() - src / 2,
                  m_pos.y() - topLeft.y() - src / 2, src, src);
    srcRect = srcRect.intersected(m_screen.rect());
    if (!m_screen.isNull() && !srcRect.isEmpty()) {
        QPixmap zoomed = m_screen.copy(srcRect).scaled(lens, lens, Qt::KeepAspectRatio, Qt::FastTransformation);
        p.drawPixmap(lensRect.center().x() - zoomed.width() / 2,
                     lensRect.center().y() - zoomed.height() / 2, zoomed);
    }
    // 放大镜边框 + 中心像素十字定位线（原大小圈）
    p.setPen(QPen(QColor(0xff, 0xff, 0xff), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(lensRect);
    p.setPen(QColor(0x00, 0x00, 0x00));
    p.drawLine(m_pos.x(), m_pos.y() - 8, m_pos.x(), m_pos.y() + 8);
    p.drawLine(m_pos.x() - 8, m_pos.y(), m_pos.x() + 8, m_pos.y());

    // 十字对准线（贯穿画面且不暗化）
    p.setPen(QPen(QColor(0xff, 0xff, 0xff), 1, Qt::DashLine));
    p.setCompositionMode(QPainter::RasterOp_NotSource);
    p.drawLine(rect().left(), m_pos.y(), rect().right(), m_pos.y());
    p.drawLine(m_pos.x(), rect().top(), m_pos.x(), rect().bottom());
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);

    // 信息面板
    const QString hex = QString("#%1%2%3")
        .arg(m_color.red(), 2, 16, QChar('0'))
        .arg(m_color.green(), 2, 16, QChar('0'))
        .arg(m_color.blue(), 2, 16, QChar('0')).toUpper();
    const QString info = QString("Hex: %1   RGB: (%2, %3, %4)").arg(hex)
        .arg(m_color.red()).arg(m_color.green()).arg(m_color.blue());
    QFont f = p.font();
    f.setPointSizeF(12);
    f.setBold(true);
    p.setFont(f);
    QFontMetrics fm(f);
    const int tw = fm.horizontalAdvance(info) + 24;
    QRect bar(rect().left(), rect().top(), qMin(tw, rect().width()), 30);
    p.fillRect(bar, QColor(0x11, 0x17, 0x1e));
    p.setPen(QColor(0xe8, 0xee, 0xf5));
    p.drawText(bar, Qt::AlignCenter, info);
    p.setPen(QColor(0x8b, 0x95, 0xa1));
    p.setFont(QFont());
    p.drawText(rect().left() + 8, rect().bottom() - 8,
               "左键确认取色 · Esc 取消");
}

// ---------------- 取色 Tab ----------------
ColorPickTab::ColorPickTab(QWidget *parent)
    : QWidget(parent)
{
    setStyleSheet(
        "QWidget#colorPickRoot{background:#14181d;}"
        "QFrame#cpCard{background:#1a2027;border:1px solid #2a333d;border-radius:10px;}"
        "QPushButton{background:#262e37;color:#dfe6ee;border:1px solid #2a333d;"
        "border-radius:6px;padding:6px 16px;font-size:13px;}"
        "QPushButton:hover{background:#2f3946;}"
        "QPushButton:pressed{background:#333d48;}");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(14);
    setObjectName("colorPickRoot");

    // 顶部操作区
    auto *bar = new QHBoxLayout();
    bar->setSpacing(10);
    m_pickBtn = new QPushButton("精确取色（准星）");
    m_pickBtn->setStyleSheet(
        "QPushButton{background:#1d6af4;color:#ffffff;border:none;border-radius:6px;"
        "padding:6px 18px;font-size:13px;font-weight:bold;}"
        "QPushButton:hover{background:#2a78ff;}");
    m_liveBtn = new QPushButton("跟随取色");
    m_liveBtn->setCheckable(true);
    m_liveBtn->setStyleSheet(
        "QPushButton{background:#262e37;color:#dfe6ee;border:1px solid #2a333d;"
        "border-radius:6px;padding:6px 18px;font-size:13px;}"
        "QPushButton:hover{background:#2f3946;}"
        "QPushButton:checked{background:#1d6af4;color:#ffffff;border-color:#1d6af4;}");
    bar->addWidget(m_pickBtn);
    bar->addWidget(m_liveBtn);
    bar->addStretch();
    root->addLayout(bar);

    // 取色结果卡片
    auto *card = new QFrame();
    card->setObjectName("cpCard");
    auto *cardLay = new QHBoxLayout(card);
    cardLay->setContentsMargins(20, 18, 20, 18);
    cardLay->setSpacing(20);

    m_preview = new QLabel();
    m_preview->setFixedSize(96, 96);
    m_preview->setStyleSheet(
        "background:#ffffff;border:1px solid #2a333d;border-radius:8px;");
    cardLay->addWidget(m_preview);

    auto *infoLay = new QVBoxLayout();
    infoLay->setSpacing(8);

    auto *hexRow = new QHBoxLayout();
    hexRow->setSpacing(12);
    m_hex = new QLabel("Hex  #000000");
    m_hex->setStyleSheet("font-size:20px;font-weight:bold;font-family:Consolas;color:#dfe6ee;");
    auto *copyHex = new QPushButton("复制 Hex");
    hexRow->addWidget(m_hex);
    hexRow->addWidget(copyHex);
    hexRow->addStretch();
    infoLay->addLayout(hexRow);

    m_rgb = new QLabel("RGB  (0, 0, 0)");
    m_rgb->setStyleSheet("font-family:Consolas;font-size:15px;color:#aeb8c2;");
    infoLay->addWidget(m_rgb);

    m_pos = new QLabel("位置  (-, -)");
    m_pos->setStyleSheet("color:#8a929d;font-size:13px;");
    infoLay->addWidget(m_pos);

    infoLay->addStretch();
    cardLay->addLayout(infoLay, 1);
    root->addWidget(card);

    m_timer = new QTimer(this);
    m_timer->setInterval(100);

    // 复制 RGB
    auto *copyRgb = new QPushButton("复制 RGB");
    connect(copyRgb, &QPushButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(
            QString("rgb(%1, %2, %3)").arg(m_color.red()).arg(m_color.green()).arg(m_color.blue()));
    });
    hexRow->addWidget(copyRgb);

    connect(m_pickBtn, &QPushButton::clicked, this, &ColorPickTab::startPick);
    connect(m_liveBtn, &QPushButton::toggled, this, [this](bool on) {
        if (on) start(); else stop();
    });
    connect(m_timer, &QTimer::timeout, this, &ColorPickTab::grab);
    connect(copyHex, &QPushButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(m_hex->text().mid(5));
    });
    connect(copyRgb, &QPushButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(
            QString("rgb(%1, %2, %3)").arg(m_color.red()).arg(m_color.green()).arg(m_color.blue()));
    });
}

ColorPickTab::~ColorPickTab() { stop(); }

void ColorPickTab::startPick()
{
    auto *overlay = new ColorPickerOverlay();
    connect(overlay, &ColorPickerOverlay::colorPicked,
            this, &ColorPickTab::showPicked);
    // overlay 为 WA_DeleteOnClose
}

void ColorPickTab::showPicked(const QColor &c, const QPoint &pos)
{
    m_color = c;
    QPixmap px(96, 96);
    px.fill(c);
    m_preview->setPixmap(px);
    m_hex->setText(QString("Hex  #%1%2%3")
        .arg(c.red(), 2, 16, QChar('0')).arg(c.green(), 2, 16, QChar('0')).arg(c.blue(), 2, 16, QChar('0')).toUpper());
    m_rgb->setText(QString("RGB  (%1, %2, %3)").arg(c.red()).arg(c.green()).arg(c.blue()));
    m_pos->setText(QString("位置  (%1, %2)").arg(pos.x()).arg(pos.y()));
}

void ColorPickTab::start() { m_timer->start(); }
void ColorPickTab::stop() { m_timer->stop(); if (m_liveBtn->isChecked()) m_liveBtn->setChecked(false); }

void ColorPickTab::grab()
{
    QPoint pos = QCursor::pos();
    QScreen *screen = QGuiApplication::screenAt(pos);
    if (!screen) return;
    QImage img = screen->grabWindow(0, pos.x() - screen->geometry().x(),
                                    pos.y() - screen->geometry().y(), 1, 1).toImage();
    if (img.isNull()) return;
    showPicked(img.pixelColor(0, 0), pos);
}