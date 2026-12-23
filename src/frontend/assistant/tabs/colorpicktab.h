#ifndef COLORPICKTAB_H
#define COLORPICKTAB_H

#include <QWidget>
#include <QColor>
#include <QPixmap>

class QLabel;
class QPushButton;
class QTimer;
class QScreen;

// 全屏取色覆盖层：抓取屏幕并以放大镜+十字准星显示，左键确认、Esc 取消。
// 解决“点按钮取色时鼠标落在按钮上”导致取不到目标像素的问题。
class ColorPickerOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit ColorPickerOverlay(QWidget *parent = nullptr);

signals:
    void colorPicked(const QColor &color, const QPoint &pos); // 左键确认

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    QPixmap grabCurrentScreen();      // 抓取鼠标所在屏幕
    QColor  pixelAt(const QPoint &p); // 读取截图上某像素颜色
    void    updatePixel(const QPoint &pos);

    QPixmap m_screen;   // 当前屏幕截图
    QPoint  m_screenTopLeft; // 该屏幕全局左上角
    QPoint  m_pos;      // 当前鼠标位置
    QColor  m_color;    // 当前位置像素色
    const int m_zoom = 8; // 放大倍率
};

// 屏幕取色器：全屏准星精确取色 + 跟随实时预览，复制 hex/rgb
class ColorPickTab : public QWidget
{
    Q_OBJECT
public:
    explicit ColorPickTab(QWidget *parent = nullptr);
    ~ColorPickTab() override;
private slots:
    void startPick();   // 进入全屏精确取色
    void start();
    void stop();
    void grab();
private:
    void showPicked(const QColor &c, const QPoint &pos);
    QLabel *m_preview = nullptr;
    QLabel *m_hex = nullptr;
    QLabel *m_rgb = nullptr;
    QLabel *m_pos = nullptr;
    QPushButton *m_pickBtn = nullptr;
    QPushButton *m_liveBtn = nullptr;
    QTimer *m_timer = nullptr;
    QColor m_color;
};

#endif