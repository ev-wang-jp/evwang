#include "loloverlay.h"

#include <QApplication>
#include <QLabel>
#include <QMouseEvent>
#include <QScreen>
#include <QVBoxLayout>

namespace lol {

Overlay::Overlay(QWidget *parent)
    : QWidget(parent)
{
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);

    auto *card = new QWidget(this);
    card->setObjectName(QStringLiteral("lolOverlayCard"));
    card->setStyleSheet(QStringLiteral(
        "#lolOverlayCard{background:rgba(10,12,18,200);border:1px solid rgba(255,200,60,160);"
        "border-radius:10px;padding:10px;}"));
    auto *lay = new QVBoxLayout(card);
    lay->setContentsMargins(6, 6, 6, 6);
    m_label = new QLabel(card);
    m_label->setWordWrap(true);
    m_label->setStyleSheet(QStringLiteral("color:#e8e8e8;font-size:13px;"));
    lay->addWidget(m_label);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(card);

    hide();
}

void Overlay::place()
{
    // 放到主屏右下角，稍微上移避开任务栏/聊天框。
    const QScreen *screen = QGuiApplication::primaryScreen();
    if (!screen)
        return;
    const QRect geo = screen->availableGeometry();
    const int w = qMin(420, geo.width() - 40);
    setFixedWidth(w);
    adjustSize();
    resize(width(), height());
    move(geo.right() - width() - 24, geo.bottom() - height() - 40);
}

void Overlay::showAdvice(const QString &text)
{
    m_label->setText(text);
    place();
    m_visible = true;
    show();
    raise();
}

void Overlay::toggle()
{
    if (m_visible)
        hideOverlay();
    else
        showAdvice(m_label->text());
}

void Overlay::hideOverlay()
{
    m_visible = false;
    hide();
}

void Overlay::mouseDoubleClickEvent(QMouseEvent *e)
{
    hideOverlay();
    QWidget::mouseDoubleClickEvent(e);
}

} // namespace lol