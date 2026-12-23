#ifndef MAPPINGTAB_H
#define MAPPINGTAB_H

#include <QWidget>
#include <QGraphicsItem>
#include <QGraphicsObject>
#include <QList>
#include <QAbstractScrollArea>
#include <QPointF>
#include <QImage>

class QGraphicsScene;
class QGraphicsView;
class QPushButton;
class QNetworkAccessManager;
class QTabWidget;
class QLabel;
class QComboBox;

// ===================== 在线地图画布（瓦片渲染 + 定位标示） =====================
class MapCanvas : public QAbstractScrollArea
{
    Q_OBJECT

public:
    explicit MapCanvas(QWidget *parent = nullptr);

    void setCenter(double lon, double lat, double zoom);
    void recenter();
    void zoomBy(double factor);
    void setSatellite(bool sat);
    void requestLocation();

signals:
    void locationReady(const QString &address, double lon, double lat);

protected:
    void paintEvent(QPaintEvent *event) override;
    bool viewportEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *) override;

private:
    double worldPxX(double lon) const;
    double worldPxY(double lat) const;
    double lonAtPx(double px) const;
    double latAtPx(double py) const;
    quint64 tileKey(int x, int y) const;
    QString tileUrl(int x, int y) const;
    void fetchTile(int x, int y);
    void updateVisibleTiles();

    QNetworkAccessManager *m_nam = nullptr;
    double m_zoom = 12.0;          // 当前缩放级别(连续)
    QPointF m_off;                 // 视口左上角对应的世界像素坐标
    QPoint m_lastMouse;
    bool m_dragging = false;

    // 定位标记
    bool m_hasMarker = false;
    double m_markerLon = 0.0, m_markerLat = 0.0;
    QString m_markerText;

    // 瓦片缓存
    QHash<quint64, QImage> m_cache;
    QSet<quint64> m_pending;
    bool m_satellite = false;
};

// ===================== 在线地图 Widget（带工具条） =====================
class GeoMapWidget : public QWidget
{
    Q_OBJECT

public:
    explicit GeoMapWidget(QWidget *parent = nullptr);

private:
    MapCanvas *m_canvas;
    QLabel *m_status;
};

// ===================== 设备节点（拓扑图） =====================
class NodeItem : public QGraphicsObject
{
    Q_OBJECT

public:
    NodeItem(const QString &ip, const QString &name, qreal x, qreal y);

    enum { Type = UserType + 1 };
    int type() const override { return Type; }
    QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;
    QString ip() const { return m_ip; }
    QString name() const { return m_name; }
    void setInfo(const QString &ip, const QString &name);
    QPointF center() const;

signals:
    void moved();
    void aboutToEdit(NodeItem *node);

protected:
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override;
    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;

private:
    QString m_ip;
    QString m_name;
    QRectF m_rect;
};

// ===================== 连接线 =====================
class EdgeItem : public QObject, public QGraphicsItem
{
    Q_OBJECT

public:
    EdgeItem(NodeItem *a, NodeItem *b);
    QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;
    NodeItem *nodeA() const { return m_a; }
    NodeItem *nodeB() const { return m_b; }

private:
    NodeItem *m_a;
    NodeItem *m_b;
};

// ===================== 导航地图 Tab（在线地图 + 拓扑图） =====================
class MappingTab : public QWidget
{
    Q_OBJECT

public:
    explicit MappingTab(QWidget *parent = nullptr);

private:
    void buildTopologyLayout(QWidget *w);
    void addNode(const QString &ip, const QString &name);
    void scanLan();
    void connectSelected();
    void deleteSelected();
    void clearAll();
    void saveMap();
    void loadMap();

    QGraphicsScene *m_scene = nullptr;
    QGraphicsView *m_view = nullptr;
    QList<NodeItem *> m_nodes;
    QList<EdgeItem *> m_edges;
    QList<NodeItem *> m_selected;
    int m_seq = 1;
};

#endif // MAPPINGTAB_H