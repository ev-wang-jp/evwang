#include "mappingtab.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPushButton>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QInputDialog>
#include <QMessageBox>
#include <QProcess>
#include <QFileDialog>
#include <QFile>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QStyleOptionGraphicsItem>
#include <QRandomGenerator>
#include <QSet>
#include <QtMath>
#include <QNetworkAccessManager>
#include "../common/appnetwork.h"
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QTabWidget>
#include <QLabel>
#include <QComboBox>
#include <QScrollBar>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QApplication>
#include <QDebug>
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace {
// 瓦片尺寸（像素）：Web 墨卡托瓦片为 256x256
constexpr double kTileSize = 256.0;
}

// ===================== MapCanvas =====================
MapCanvas::MapCanvas(QWidget *parent)
    : QAbstractScrollArea(parent)
{
    m_nam = AppNetwork::instance();
    horizontalScrollBar()->setRange(0, 0);
    verticalScrollBar()->setRange(0, 0);
    setMouseTracking(true);
}

// 墨卡托世界像素
double MapCanvas::worldPxX(double lon) const
{
    const double n = std::pow(2.0, m_zoom);
    return (lon + 180.0) / 360.0 * n * kTileSize;
}
double MapCanvas::worldPxY(double lat) const
{
    const double n = std::pow(2.0, m_zoom);
    const double r = qDegreesToRadians(lat);
    const double y = 0.5 - std::log(std::tan(r) + 1.0 / std::cos(r)) / (2.0 * M_PI);
    return qBound(0.0, y, 1.0) * n * kTileSize;
}
double MapCanvas::lonAtPx(double px) const
{
    const double n = std::pow(2.0, m_zoom);
    return px / (n * kTileSize) * 360.0 - 180.0;
}
double MapCanvas::latAtPx(double py) const
{
    const double n = std::pow(2.0, m_zoom);
    const double yn = qBound(0.0, py / (n * kTileSize), 1.0);
    const double lat = qRadiansToDegrees(std::atan(std::sinh(M_PI * (1.0 - 2.0 * yn))));
    return lat;
}

quint64 MapCanvas::tileKey(int x, int y) const
{
    return ((quint64)(int)m_zoom << 56) | ((quint64)(quint32)x << 28) | (quint64)(quint32)y;
}

QString MapCanvas::tileUrl(int x, int y) const
{
    const int z = qBound(0, (int)m_zoom, 19);
    if (m_satellite) {
        // 高德卫星瓦片
        return QStringLiteral("https://webst0%1.is.autonavi.com/appmaptile?style=6&x=%2&y=%3&z=%4")
            .arg(x % 4 + 1).arg(x).arg(y).arg(z);
    }
    // 高德矢量瓦片（道路矢量样式，接近高德地图配色）
    return QStringLiteral("https://webrd0%1.is.autonavi.com/appmaptile?lang=zh_cn&size=1&scale=1&style=8&x=%2&y=%3&z=%4")
        .arg(x % 4 + 1).arg(x).arg(y).arg(z);
}

void MapCanvas::fetchTile(int x, int y)
{
    const quint64 key = tileKey(x, y);
    if (m_cache.contains(key) || m_pending.contains(key)) return;
    m_pending.insert(key);
    QNetworkRequest req{QUrl(tileUrl(x, y))};
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("Mozilla/5.0 (Windows NT 10.0; Win64; x64)"));
    QNetworkReply *rep = m_nam->get(req);
    rep->setProperty("tk", key);
    rep->setProperty("tx", x);
    rep->setProperty("ty", y);
    connect(rep, &QNetworkReply::finished, this, [this, rep]() {
        const quint64 key = rep->property("tk").toULongLong();
        m_pending.remove(key);
        if (rep->error() == QNetworkReply::NoError) {
            QImage img;
            if (img.loadFromData(rep->readAll())) {
                m_cache[key] = img;
                viewport()->update();
            }
        }
        rep->deleteLater();
    });
}

void MapCanvas::updateVisibleTiles()
{
    const int z = qMin((int)m_zoom, 19);
    const int maxTiles = 1 << z;

    // 视口覆盖范围（世界像素，世界像素与屏幕 1:1）
    const double left = m_off.x();
    const double top = m_off.y();
    const int vw = viewport()->width();
    const int vh = viewport()->height();

    const int tx0 = (int)std::floor(left / kTileSize);
    const int ty0 = (int)std::floor(top / kTileSize);
    const int tx1 = (int)std::floor((left + vw) / kTileSize);
    const int ty1 = (int)std::floor((top + vh) / kTileSize);
    for (int ty = ty0; ty <= ty1; ++ty) {
        if (ty < 0 || ty >= maxTiles) continue;
        for (int tx = tx0; tx <= tx1; ++tx) {
            if (tx < 0 || tx >= maxTiles) continue;
            fetchTile(tx, ty);
        }
    }
}

void MapCanvas::setCenter(double lon, double lat, double zoom)
{
    m_zoom = qBound(3.0, zoom, 19.0);
    const double cx = worldPxX(lon);
    const double cy = worldPxY(lat);
    m_off = QPointF(cx - viewport()->width() / 2.0, cy - viewport()->height() / 2.0);
    viewport()->update();
    updateVisibleTiles();
}

void MapCanvas::recenter()
{
    if (!m_hasMarker) return;
    const double cx = worldPxX(m_markerLon);
    const double cy = worldPxY(m_markerLat);
    m_off = QPointF(cx - viewport()->width() / 2.0, cy - viewport()->height() / 2.0);
    viewport()->update();
    updateVisibleTiles();
}

void MapCanvas::zoomBy(double factor)
{
    double nz = qBound(3.0, m_zoom + factor, 19.0);
    if (nz == m_zoom) return;
    // 以视口中心为锚点缩放
    const double cLon = lonAtPx(m_off.x() + viewport()->width() / 2.0);
    const double cLat = latAtPx(m_off.y() + viewport()->height() / 2.0);
    m_zoom = nz;
    setCenter(cLon, cLat, nz);
    viewport()->update();
    updateVisibleTiles();
}

void MapCanvas::setSatellite(bool sat)
{
    if (m_satellite == sat) return;
    m_satellite = sat;
    m_cache.clear();
    viewport()->update();
    updateVisibleTiles();
}

void MapCanvas::requestLocation()
{
    QNetworkRequest req{QUrl(QStringLiteral("https://ip-api.com/json/?lang=zh-CN&fields=status,message,country,city,lat,lon,query"))};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Mozilla/5.0"));
    QNetworkReply *rep = m_nam->get(req);
    connect(rep, &QNetworkReply::finished, this, [this, rep]() {
        rep->deleteLater();
        if (rep->error() != QNetworkReply::NoError) return;
        const QJsonObject o = QJsonDocument::fromJson(rep->readAll()).object();
        if (o.value("status").toString() != "success") return;
        const double lon = o.value("lon").toDouble();
        const double lat = o.value("lat").toDouble();
        const QString city = o.value("city").toString();
        const QString country = o.value("country").toString();
        m_hasMarker = true;
        m_markerLon = lon;
        m_markerLat = lat;
        m_markerText = city;
        setCenter(lon, lat, 13.0);
        emit locationReady(QString("%1 · %2").arg(country).arg(city), lon, lat);
    });
}

void MapCanvas::paintEvent(QPaintEvent *)
{
    QPainter p(viewport());
    p.fillRect(rect(), QColor(0xEE, 0xEF, 0xF1));

    const double left = m_off.x();
    const double top = m_off.y();
    const int vw = viewport()->width();
    const int vh = viewport()->height();
    const int maxTiles = 1 << qMin((int)m_zoom, 19);

    const int tx0 = (int)std::floor(left / kTileSize);
    const int ty0 = (int)std::floor(top / kTileSize);
    const int tx1 = (int)std::floor((left + vw) / kTileSize);
    const int ty1 = (int)std::floor((top + vh) / kTileSize);

    // 占位底色
    p.fillRect(0, 0, vw, vh, QColor(0xE8, 0xEA, 0xEC));

    for (int ty = ty0; ty <= ty1; ++ty) {
        for (int tx = tx0; tx <= tx1; ++tx) {
            if (tx < 0 || ty < 0 || tx >= maxTiles || ty >= maxTiles) continue;
            const int dx = qRound(tx * kTileSize - left);
            const int dy = qRound(ty * kTileSize - top);
            const QImage img = m_cache.value(tileKey(tx, ty));
            if (!img.isNull()) {
                p.drawImage(dx, dy, img);
            } else {
                p.fillRect(dx, dy, (int)kTileSize, (int)kTileSize, QColor(0xD5, 0xD8, 0xDB));
                p.setPen(QColor(0x99, 0x9C, 0x9F));
                p.drawRect(dx, dy, (int)kTileSize, (int)kTileSize);
            }
        }
    }

    // 绘制定位标记（大头针）
    if (m_hasMarker) {
        const double mx = worldPxX(m_markerLon) - left;
        const double my = worldPxY(m_markerLat) - top;
        if (mx >= -40 && mx <= vw + 40 && my >= -40 && my <= vh + 40) {
            p.setRenderHint(QPainter::Antialiasing);
            // 外圈
            p.setBrush(QColor(0xFF, 0x57, 0x22, 60));
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(mx, my), 18, 18);
            // 大头针
            const QPointF pin(mx, my - 6);
            QPainterPath path;
            path.addEllipse(pin, 9, 9);
            QPainterPath stem;
            stem.moveTo(mx, my + 12);
            stem.lineTo(mx - 7, my);
            stem.quadTo(mx - 9, my - 2, mx - 9, my - 6);
            p.setBrush(QColor(0xDD, 0x27, 0x1B));
            p.setPen(Qt::NoPen);
            p.drawEllipse(pin, 9, 9);
            p.drawPath(path);
            p.setBrush(Qt::white);
            p.drawEllipse(pin, 4, 4);
            // 白色圆形定位样式
            p.setPen(QColor(0xFF, 0xFF, 0xFF));
            p.setBrush(QColor(0x41, 0x8C, 0xFF));
            p.drawEllipse(pin, 8, 8);
            p.setPen(Qt::white);
            p.setBrush(Qt::white);
            p.drawEllipse(pin, 2.5, 2.5);
            // 文本
            p.setPen(QColor(0x33, 0x33, 0x33));
            QFont f = p.font(); f.setPointSize(10); f.setBold(true); p.setFont(f);
            p.drawText(QPointF(mx + 14, my + 4), m_markerText);
        }
    }
    p.end();
    updateVisibleTiles();
}

bool MapCanvas::viewportEvent(QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton) {
            m_dragging = true;
            m_lastMouse = me->pos();
            return true;
        }
    } else if (event->type() == QEvent::MouseMove) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (m_dragging && (me->buttons() & Qt::LeftButton)) {
            const QPoint d = me->pos() - m_lastMouse;
            m_lastMouse = me->pos();
            m_off -= QPointF(d.x(), d.y());
            viewport()->update();
            updateVisibleTiles();
            return true;
        }
    } else if (event->type() == QEvent::MouseButtonRelease) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton) {
            m_dragging = false;
            return true;
        }
    } else if (event->type() == QEvent::Wheel) {
        auto *we = static_cast<QWheelEvent *>(event);
        const double step = (we->angleDelta().y() > 0) ? 1.0 : -1.0;
        // 以鼠标位置为锚点
        const double cx = lonAtPx(m_off.x() + we->position().x());
        const double cy = latAtPx(m_off.y() + we->position().y());
        double nz = qBound(3.0, m_zoom + step, 19.0);
        if (nz != m_zoom) {
            // 保持鼠标下地理点不动
            const double oldPxX = m_off.x() + we->position().x();
            const double oldPxY = m_off.y() + we->position().y();
            m_zoom = nz;
            const double nx = worldPxX(cx);
            const double ny = worldPxY(cy);
            m_off = QPointF(nx - we->position().x(), ny - we->position().y());
            Q_UNUSED(oldPxX); Q_UNUSED(oldPxY);
            viewport()->update();
            updateVisibleTiles();
        }
        return true;
    }
    return QAbstractScrollArea::viewportEvent(event);
}

void MapCanvas::resizeEvent(QResizeEvent *e)
{
    QAbstractScrollArea::resizeEvent(e);
    viewport()->update();
    updateVisibleTiles();
}

// ===================== GeoMapWidget =====================
GeoMapWidget::GeoMapWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);

    auto *tool = new QHBoxLayout();
    auto *locBtn = new QPushButton("定位到我");
    auto *zinBtn = new QPushButton("＋");
    auto *zoutBtn = new QPushButton("－");
    auto *typeCb = new QComboBox();
    typeCb->addItem("矢量地图");
    typeCb->addItem("卫星地图");
    typeCb->setFixedWidth(100);
    m_status = new QLabel();
    m_status->setStyleSheet("color:#8a929d;");
    tool->addWidget(locBtn);
    tool->addWidget(zinBtn);
    tool->addWidget(zoutBtn);
    tool->addWidget(typeCb);
    tool->addSpacing(10);
    tool->addWidget(m_status, 1);
    layout->addLayout(tool);

    m_canvas = new MapCanvas();
    layout->addWidget(m_canvas, 1);

    connect(locBtn, &QPushButton::clicked, m_canvas, &MapCanvas::requestLocation);
    connect(zinBtn, &QPushButton::clicked, this, [this]() { m_canvas->zoomBy(1.0); });
    connect(zoutBtn, &QPushButton::clicked, this, [this]() { m_canvas->zoomBy(-1.0); });
    connect(typeCb, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int i) {
        m_canvas->setSatellite(i == 1);
    });
    connect(m_canvas, &MapCanvas::locationReady, this, [this](const QString &addr, double, double) {
        m_status->setText("当前定位: " + addr);
    });
    // 默认以中国为中心（北京）
    m_canvas->setCenter(116.4074, 39.9042, 5.0);
}

// ===================== NodeItem =====================
NodeItem::NodeItem(const QString &ip, const QString &name, qreal x, qreal y)
    : m_ip(ip), m_name(name), m_rect(-70, -20, 140, 40)
{
    setPos(x, y);
    setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);
    setAcceptedMouseButtons(Qt::LeftButton);
}

QRectF NodeItem::boundingRect() const
{
    return m_rect.adjusted(-3, -3, 3, 3);
}

void NodeItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget)
{
    Q_UNUSED(widget);
    painter->setRenderHint(QPainter::Antialiasing);

    QColor bg(0xF2, 0xF3, 0xF6);
    QColor border(0x2C, 0x5F, 0x9E);
    QColor text(0x20, 0x20, 0x20);

    if (isSelected()) {
        bg = QColor(0xD6, 0xE4, 0xF7);
        border = QColor(0x1D, 0x4E, 0xD8);
    }

    painter->setPen(QPen(border, 2));
    painter->setBrush(bg);
    painter->drawRoundedRect(m_rect, 8, 8);

    painter->setPen(text);
    painter->drawText(m_rect.adjusted(4, 2, -4, -2),
                      Qt::AlignCenter,
                      m_name + "\n" + m_ip);
}

QPointF NodeItem::center() const
{
    return scenePos() + m_rect.center();
}

void NodeItem::setInfo(const QString &ip, const QString &name)
{
    m_ip = ip;
    m_name = name;
    update();
}

void NodeItem::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event)
{
    emit aboutToEdit(this);
    QGraphicsObject::mouseDoubleClickEvent(event);
}

QVariant NodeItem::itemChange(GraphicsItemChange change, const QVariant &value)
{
    if (change == ItemPositionHasChanged)
        emit moved();
    return QGraphicsObject::itemChange(change, value);
}

// ===================== EdgeItem =====================
EdgeItem::EdgeItem(NodeItem *a, NodeItem *b)
    : m_a(a), m_b(b)
{
    setAcceptedMouseButtons(Qt::NoButton);
    connect(m_a, &NodeItem::moved, this, [this]() { prepareGeometryChange(); update(); });
    connect(m_b, &NodeItem::moved, this, [this]() { prepareGeometryChange(); update(); });
}

QRectF EdgeItem::boundingRect() const
{
    QPointF a = m_a->center();
    QPointF b = m_b->center();
    return QRectF(a, b).normalized().adjusted(-4, -4, 4, 4);
}

void EdgeItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget)
{
    Q_UNUSED(option);
    Q_UNUSED(widget);
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(QColor(0x5A, 0x84, 0xB8), 2, Qt::SolidLine, Qt::RoundCap));
    painter->drawLine(m_a->center(), m_b->center());
    QLineF line(m_a->center(), m_b->center());
    qreal angRad = qDegreesToRadians(-1.0 * line.angle());
    const qreal spread = qDegreesToRadians(20.0);
    QPointF mid = line.pointAt(0.5);
    QPointF p1 = mid + QPointF(12.0 * std::cos(angRad + M_PI - spread), 12.0 * std::sin(angRad + M_PI - spread));
    QPointF p2 = mid + QPointF(12.0 * std::cos(angRad + M_PI + spread), 12.0 * std::sin(angRad + M_PI + spread));
    QColor c(0x5A, 0x84, 0xB8);
    painter->setBrush(c);
    QPolygonF tri;
    tri << mid << p1 << p2;
    painter->drawPolygon(tri);
}

// ===================== MappingTab =====================
MappingTab::MappingTab(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    auto *tab = new QTabWidget(this);
    tab->addTab(new GeoMapWidget(), "在线地图");
    auto *topo = new QWidget();
    buildTopologyLayout(topo);
    tab->addTab(topo, "网络拓扑");
    layout->addWidget(tab);
}

void MappingTab::buildTopologyLayout(QWidget *w)
{
    auto *layout = new QVBoxLayout(w);
    layout->setContentsMargins(8, 8, 8, 8);

    auto *btnRow = new QHBoxLayout();
    auto *addBtn    = new QPushButton("添加节点");
    auto *scanBtn   = new QPushButton("扫描局域网");
    auto *connBtn   = new QPushButton("连接所选");
    auto *delBtn    = new QPushButton("删除所选");
    auto *saveBtn   = new QPushButton("保存");
    auto *loadBtn   = new QPushButton("加载");
    auto *clearBtn  = new QPushButton("清空");
    for (auto *b : {addBtn, scanBtn, connBtn, delBtn, saveBtn, loadBtn, clearBtn})
        btnRow->addWidget(b);
    btnRow->addStretch(1);
    layout->addLayout(btnRow);

    m_scene = new QGraphicsScene(this);
    m_scene->setSceneRect(-2000, -1200, 4000, 2400);
    m_view = new QGraphicsView(m_scene);
    m_view->setRenderHints(QPainter::Antialiasing);
    m_view->setDragMode(QGraphicsView::RubberBandDrag);
    layout->addWidget(m_view, 1);

    connect(m_scene, &QGraphicsScene::selectionChanged, this, [this]() {
        m_selected.clear();
        const auto items = m_scene->selectedItems();
        for (auto *it : items)
            if (it->type() == NodeItem::Type)
                m_selected.append(static_cast<NodeItem *>(it));
    });

    connect(addBtn, &QPushButton::clicked, this, [this]() {
        addNode(QStringLiteral("192.168.1.%1").arg(m_seq), QStringLiteral("设备 %1").arg(m_seq));
        m_seq++;
    });
    connect(scanBtn, &QPushButton::clicked, this, &MappingTab::scanLan);
    connect(connBtn, &QPushButton::clicked, this, &MappingTab::connectSelected);
    connect(delBtn, &QPushButton::clicked, this, &MappingTab::deleteSelected);
    connect(saveBtn, &QPushButton::clicked, this, &MappingTab::saveMap);
    connect(loadBtn, &QPushButton::clicked, this, &MappingTab::loadMap);
    connect(clearBtn, &QPushButton::clicked, this, &MappingTab::clearAll);
}

void MappingTab::addNode(const QString &ip, const QString &name)
{
    for (auto *n : m_nodes)
        if (n->ip() == ip) { m_view->centerOn(n); return; }
    qreal x = (QRandomGenerator::global()->bounded(2400)) - 1200;
    qreal y = (QRandomGenerator::global()->bounded(1400)) - 700;
    auto *node = new NodeItem(ip, name, x, y);
    connect(node, &NodeItem::aboutToEdit, this, [this](NodeItem *n) {
        bool ok = false;
        QString ip = QInputDialog::getText(this, "编辑节点", "IP 地址:", QLineEdit::Normal, n->ip(), &ok);
        if (!ok) return;
        QString name = QInputDialog::getText(this, "编辑节点", "设备名称:", QLineEdit::Normal, n->name());
        n->setInfo(ip.trimmed(), name.trimmed().isEmpty() ? n->name() : name.trimmed());
        m_view->update();
    });
    m_scene->addItem(node);
    m_nodes.append(node);
    m_view->update();
}

void MappingTab::connectSelected()
{
    if (m_selected.size() != 2) {
        QMessageBox::information(this, "提示", "请先选中两个节点（按住 Ctrl 多选）再连接。");
        return;
    }
    NodeItem *a = m_selected[0];
    NodeItem *b = m_selected[1];
    for (auto *e : m_edges)
        if ((e->nodeA() == a && e->nodeB() == b) || (e->nodeA() == b && e->nodeB() == a))
            return;
    auto *edge = new EdgeItem(a, b);
    m_scene->addItem(edge);
    m_edges.append(edge);
}

void MappingTab::deleteSelected()
{
    for (auto *n : m_selected) {
        for (int i = m_edges.size() - 1; i >= 0; --i) {
            EdgeItem *e = m_edges[i];
            if (e->nodeA() == n || e->nodeB() == n) {
                m_scene->removeItem(e);
                delete e;
                m_edges.removeAt(i);
            }
        }
        m_scene->removeItem(n);
        m_nodes.removeOne(n);
        delete n;
    }
    m_selected.clear();
}

void MappingTab::clearAll()
{
    for (auto *e : m_edges) { m_scene->removeItem(e); delete e; }
    m_edges.clear();
    for (auto *n : m_nodes) { m_scene->removeItem(n); delete n; }
    m_nodes.clear();
    m_selected.clear();
}

void MappingTab::scanLan()
{
    QProcess proc;
    proc.start("arp", {"-a"});
    if (!proc.waitForFinished(8000)) return;
    const QString out = QString::fromLocal8Bit(proc.readAllStandardOutput());

    QRegularExpression re(R"((\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3})\s+([0-9a-fA-F\-]{2}[-:][0-9a-fA-F\-]{2}[-:][0-9a-fA-F\-]{2}[-:][0-9a-fA-F\-]{2}[-:][0-9a-fA-F\-]{2}[-:][0-9a-fA-F\-]{2}))");
    auto it = re.globalMatch(out);
    int added = 0;
    QSet<QString> existing;
    for (auto *n : m_nodes) existing.insert(n->ip());
    while (it.hasNext()) {
        auto m = it.next();
        QString ip = m.captured(1);
        if (ip.startsWith("224.") || ip.startsWith("239.")) continue;
        if (existing.contains(ip)) continue;
        addNode(ip, "主机 " + ip.section('.', 3));
        existing.insert(ip);
        added++;
    }
    QMessageBox::information(this, "扫描完成", QString("新增 %1 个局域网设备。").arg(added));
}

void MappingTab::saveMap()
{
    if (m_nodes.isEmpty()) return;
    QString path = QFileDialog::getSaveFileName(this, "保存地图", "topology.json", "JSON (*.json)");
    if (path.isEmpty()) return;

    QJsonObject root;
    QJsonArray nodes;
    for (auto *n : m_nodes) {
        QJsonObject o;
        o["ip"] = n->ip();
        o["name"] = n->name();
        o["x"] = n->scenePos().x();
        o["y"] = n->scenePos().y();
        nodes.append(o);
    }
    QJsonArray edges;
    for (auto *e : m_edges) {
        QJsonObject o;
        o["a"] = m_nodes.indexOf(e->nodeA());
        o["b"] = m_nodes.indexOf(e->nodeB());
        edges.append(o);
    }
    root["nodes"] = nodes;
    root["edges"] = edges;

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(root).toJson());
}

void MappingTab::loadMap()
{
    QString path = QFileDialog::getOpenFileName(this, "加载地图", QString(), "JSON (*.json)");
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return;
    QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return;
    clearAll();

    QJsonObject root = doc.object();
    QJsonArray nodes = root["nodes"].toArray();
    QJsonArray edges = root["edges"].toArray();
    for (const auto &v : nodes) {
        auto o = v.toObject();
        auto *n = new NodeItem(o["ip"].toString(), o["name"].toString(),
                               o["x"].toDouble(), o["y"].toDouble());
        connect(n, &NodeItem::aboutToEdit, this, [this](NodeItem *nn) {
            bool ok = false;
            QString ip = QInputDialog::getText(this, "编辑节点", "IP 地址:", QLineEdit::Normal, nn->ip(), &ok);
            if (!ok) return;
            QString name = QInputDialog::getText(this, "编辑节点", "设备名称:", QLineEdit::Normal, nn->name());
            nn->setInfo(ip.trimmed(), name.trimmed());
        });
        m_scene->addItem(n);
        m_nodes.append(n);
    }
    for (const auto &v : edges) {
        auto o = v.toObject();
        int a = o["a"].toInt(), b = o["b"].toInt();
        if (a >= 0 && a < m_nodes.size() && b >= 0 && b < m_nodes.size() && a != b) {
            auto *e = new EdgeItem(m_nodes[a], m_nodes[b]);
            m_scene->addItem(e);
            m_edges.append(e);
        }
    }
}