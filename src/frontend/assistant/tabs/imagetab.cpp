#include "imagetab.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QToolBar>
#include <QFileDialog>
#include <QMessageBox>
#include <QSlider>
#include <QScrollBar>
#include <QGraphicsScene>
#include <QGraphicsPixmapItem>
#include <QTransform>
#include <cmath>

ImageTab::ImageTab(QWidget *parent)
    : QWidget(parent)
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(8, 8, 8, 8);

    // 工具条
    auto *toolbar = new QToolBar();
    toolbar->setMovable(false);

    auto openAct = toolbar->addAction("打开");
    auto saveAct = toolbar->addAction("保存");
    toolbar->addSeparator();
    auto zoomInAct   = toolbar->addAction("放大");
    auto zoomOutAct  = toolbar->addAction("缩小");
    auto fitAct      = toolbar->addAction("适应窗口");
    auto resetAct    = toolbar->addAction("重置");
    toolbar->addSeparator();
    auto grayAct     = toolbar->addAction("灰度");
    auto invertAct   = toolbar->addAction("反色");
    auto rotateLAct  = toolbar->addAction("左旋90°");
    auto rotateRAct  = toolbar->addAction("右旋90°");
    auto mirrorHAct  = toolbar->addAction("左右镜像");
    auto mirrorVAct  = toolbar->addAction("上下镜像");

    toolbar->addSeparator();
    toolbar->addWidget(new QLabel("亮度"));
    m_bright = new QSlider(Qt::Horizontal);
    m_bright->setRange(-100, 100);
    m_bright->setValue(0);
    m_bright->setFixedWidth(130);
    toolbar->addWidget(m_bright);
    toolbar->addWidget(new QLabel("对比度"));
    m_contrast = new QSlider(Qt::Horizontal);
    m_contrast->setRange(-100, 100);
    m_contrast->setValue(0);
    m_contrast->setFixedWidth(130);
    toolbar->addWidget(m_contrast);

    mainLayout->addWidget(toolbar);

    // 视图
    m_scene = new QGraphicsScene(this);
    m_view = new QGraphicsView(m_scene);
    m_view->setDragMode(QGraphicsView::ScrollHandDrag);
    m_view->setRenderHints(QPainter::SmoothPixmapTransform);
    m_item = nullptr;
    mainLayout->addWidget(m_view, 1);

    // 状态栏
    m_status = new QLabel("未加载图片");
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    mainLayout->addWidget(m_status);

    auto open = [this]() {
        QString path = QFileDialog::getOpenFileName(this, "打开图片",
                                                     QString(),
                                                     "图片 (*.png *.jpg *.jpeg *.bmp *.gif);;所有文件 (*)");
        if (path.isEmpty()) return;
        QImage img(path);
        if (img.isNull()) {
            QMessageBox::warning(this, "错误", "无法加载该图片。");
            return;
        }
        m_path = path;
        m_orig = img;
        m_work = img;
        m_bright->setValue(0);
        m_contrast->setValue(0);
        refresh();
    };

    auto save = [this]() {
        if (m_work.isNull()) return;
        QString path = QFileDialog::getSaveFileName(this, "保存图片", "edited.png", "PNG (*.png);;JPEG (*.jpg)");
        if (path.isEmpty()) return;
        if (!m_work.save(path))
            QMessageBox::warning(this, "错误", "保存失败。");
    };

    connect(openAct, &QAction::triggered, this, open);
    connect(saveAct, &QAction::triggered, this, save);
    connect(zoomInAct, &QAction::triggered, this, [this]() { zoomBy(1.25); });
    connect(zoomOutAct, &QAction::triggered, this, [this]() { zoomBy(0.8); });
    connect(fitAct, &QAction::triggered, this, [this]() {
        if (m_work.isNull()) return;
        m_view->resetTransform();
        m_view->fitInView(m_item, Qt::KeepAspectRatio);
    });
    connect(resetAct, &QAction::triggered, this, [this]() {
        if (m_orig.isNull()) return;
        m_work = m_orig;
        m_bright->setValue(0);
        m_contrast->setValue(0);
        m_view->resetTransform();
        refresh();
    });

    connect(grayAct, &QAction::triggered, this, [this]() {
        if (m_work.isNull()) return;
        m_work = m_work.convertToFormat(QImage::Format_Grayscale8).convertToFormat(QImage::Format_RGB32);
        refresh();
    });
    connect(invertAct, &QAction::triggered, this, [this]() {
        if (m_work.isNull()) return;
        m_work.invertPixels();
        refresh();
    });
    connect(rotateLAct, &QAction::triggered, this, [this]() {
        if (m_work.isNull()) return;
        QTransform m;
        m.rotate(-90);
        m_work = m_work.transformed(m);
        refresh();
    });
    connect(rotateRAct, &QAction::triggered, this, [this]() {
        if (m_work.isNull()) return;
        QTransform m;
        m.rotate(90);
        m_work = m_work.transformed(m);
        refresh();
    });
    connect(mirrorHAct, &QAction::triggered, this, [this]() {
        if (m_work.isNull()) return;
        m_work = m_work.mirrored(true, false);
        refresh();
    });
    connect(mirrorVAct, &QAction::triggered, this, [this]() {
        if (m_work.isNull()) return;
        m_work = m_work.mirrored(false, true);
        refresh();
    });

    connect(m_bright, &QSlider::valueChanged, this, [this](int) { applyBrightnessContrast(); });
    connect(m_contrast, &QSlider::valueChanged, this, [this](int) { applyBrightnessContrast(); });
}

void ImageTab::refresh()
{
    if (m_work.isNull()) return;

    if (!m_item) {
        m_item = m_scene->addPixmap(QPixmap::fromImage(m_work));
        m_scene->setSceneRect(m_item->boundingRect());
        m_view->fitInView(m_item, Qt::KeepAspectRatio);
    } else {
        m_item->setPixmap(QPixmap::fromImage(m_work));
        m_scene->setSceneRect(m_item->boundingRect());
    }
    double zoomPct = m_view->transform().m11() * 100.0;
    m_status->setText(QString("%1   |   尺寸 %2 × %3   |   缩放 %4%")
                          .arg(m_path, QString::number(m_work.width()),
                               QString::number(m_work.height()),
                               QString::number(zoomPct, 'f', 1)));
}

void ImageTab::zoomBy(double factor)
{
    if (m_work.isNull()) return;
    m_view->scale(factor, factor);
    refresh();
}

void ImageTab::applyBrightnessContrast()
{
    if (m_orig.isNull()) return;
    int bright = m_bright->value();
    int contrast = m_contrast->value();

    // 基于原始图实时调整
    m_work = m_orig;

    if (bright != 0 || contrast != 0) {
        QImage out = m_work.convertToFormat(QImage::Format_ARGB32);
        const int shift = bright;                 // -100..100
        const double factor = 1.0 + contrast / 100.0; // 0..2
        for (int y = 0; y < out.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = 0; x < out.width(); ++x) {
                QColor c(line[x]);
                int r = int(c.red() * factor) + shift;
                int g = int(c.green() * factor) + shift;
                int b = int(c.blue() * factor) + shift;
                r = qBound(0, r, 255);
                g = qBound(0, g, 255);
                b = qBound(0, b, 255);
                line[x] = qRgba(r, g, b, c.alpha());
            }
        }
        m_work = out;
    }
    refresh();
}