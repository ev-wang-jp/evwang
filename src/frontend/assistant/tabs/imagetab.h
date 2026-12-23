#ifndef IMAGETAB_H
#define IMAGETAB_H

#include <QWidget>
#include <QImage>
#include <QGraphicsView>
#include <QLabel>

class QSlider;
class QGraphicsPixmapItem;
class QGraphicsScene;

class ImageTab : public QWidget
{
    Q_OBJECT

public:
    explicit ImageTab(QWidget *parent = nullptr);

private:
    void refresh();
    void zoomBy(double factor);
    void applyBrightnessContrast();

    QGraphicsView *m_view = nullptr;
    QGraphicsScene *m_scene = nullptr;
    QGraphicsPixmapItem *m_item = nullptr;
    QLabel *m_status = nullptr;
    QSlider *m_bright = nullptr;
    QSlider *m_contrast = nullptr;

    QString m_path;
    QImage m_orig;     // 原始图（始终保留，用于重置/画布操作）
    QImage m_work;     // 当前处理结果
    double m_zoom = 1.0;
};

#endif // IMAGETAB_H