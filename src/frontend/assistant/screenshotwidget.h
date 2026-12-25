#ifndef SCREENSHOTWIDGET_H
#define SCREENSHOTWIDGET_H

#include <QWidget>
#include <QPixmap>
#include <QPoint>
#include <QRect>
#include <QVector>
#include <QColor>

class ScreenshotWidget : public QWidget
{
    Q_OBJECT
public:
    explicit ScreenshotWidget(const QPixmap &fullScreen, QWidget *parent = nullptr);

    void setPinned(bool pinned);
    bool isPinned() const;
    void saveToDesktop();
    void setActive(bool active);
    void pinCurrent();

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
    enum Tool { Pen, Rect, Ellipse, Arrow, Text, Mosaic, None };

    struct Annotation {
        Tool tool = None;
        QPoint start;
        QPoint end;
        QColor color = QColor(255, 60, 60);
        int thickness = 3;
        QString text;
        QVector<QPoint> penPath;
    };

    void startFloating();
    void drawAnnotation(QPainter &p, const Annotation &a);
    void renderAnnotations(QPainter &p, const QRect &targetRect);
    QRect toolbarRect() const;
    bool hitToolbar(const QPoint &pos) const;
    void applyToolbarClick(const QPoint &pos);
    void pushUndo();
    void undo();
    void updateMagnifier(const QPoint &globalPos);
    QPixmap capturedWithAnnotations() const;

    QPixmap m_fullScreen;
    QPixmap m_captured;
    QPixmap m_magnifierPixmap;
    QPoint m_magnifierPos;

    State m_state = Selecting;
    QRect m_selection;
    QPoint m_startPos;
    QPoint m_endPos;
    bool m_dragging = false;
    bool m_pinned = false;
    QPoint m_dragOffset;
    bool m_moving = false;

    // 工具栏按钮（绘制坐标）
    QRect m_confirmBtn, m_saveBtn, m_cancelBtn;
    QRect m_toolPen, m_toolRect, m_toolEllipse, m_toolArrow, m_toolText, m_toolMosaic;
    QRect m_btnUndo, m_btnCopy;
    QRect m_colorSwatches[8];
    QRect m_thinBtn, m_midBtn, m_thickBtn;

    Tool m_currentTool = None;
    Annotation m_currentAnno;
    QVector<Annotation> m_annotations;
    QVector<Annotation> m_undoStack;

    QColor m_color = QColor(255, 60, 60);
    int m_thickness = 3;

    qreal m_scale = 1.0;
    bool m_active = false;

    bool m_textEditing = false;
    QString m_textBuffer;
    QPoint m_textPos;
};

#endif // SCREENSHOTWIDGET_H