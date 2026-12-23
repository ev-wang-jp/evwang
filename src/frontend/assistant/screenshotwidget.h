#ifndef SCREENSHOTWIDGET_H
#define SCREENSHOTWIDGET_H

#include <QWidget>
#include <QPixmap>
#include <QPoint>
#include <QRect>

class ScreenshotWidget : public QWidget
{
    Q_OBJECT

public:
    explicit ScreenshotWidget(const QPixmap &fullScreen, QWidget *parent = nullptr);

    void setPinned(bool pinned);
    bool isPinned() const;
    void saveToDesktop();
    void setActive(bool active);

signals:
    void dismissed();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    enum State { Selecting, Confirming, Floating };

    void startFloating();

    QPixmap m_fullScreen;
    QPixmap m_captured;
    State m_state = Selecting;
    QRect m_selection;
    QPoint m_startPos;
    QPoint m_endPos;
    bool m_dragging = false;
    bool m_pinned = false;
    QPoint m_dragOffset;
    bool m_moving = false;
    QRect m_confirmBtn;
    QRect m_cancelBtn;
    QRect m_saveBtn;
    qreal m_scale = 1.0;
    bool m_active = false;
};

#endif // SCREENSHOTWIDGET_H