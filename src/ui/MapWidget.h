#pragma once
#include "android/LocationRoute.h"
#include <QCache>
#include <QNetworkAccessManager>
#include <QPixmap>
#include <QSet>
#include <QWidget>

namespace joe {

// Ultra-lightweight slippy-map tile widget (Qt6Network + QPainter, zero QtWebEngine bloat).
// Works smoothly offline with a clean coordinate graticule grid fallback.
class MapWidget final : public QWidget {
    Q_OBJECT
public:
    explicit MapWidget(QWidget* parent = nullptr);

    void setMarker(double lat, double lon, bool recenter = true);
    void setRoute(const QVector<GeoPoint>& route);
    void setActiveRoutePoint(double lat, double lon);
    void setZoom(int z);
    int zoom() const { return zoom_; }
    GeoPoint marker() const { return marker_; }

signals:
    void pointPicked(double lat, double lon);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;

private:
    QPointF latLonToWorldPx(double lat, double lon, int z) const;
    GeoPoint worldPxToLatLon(const QPointF& worldPx, int z) const;
    QPointF latLonToScreen(double lat, double lon) const;
    GeoPoint screenToLatLon(const QPointF& pos) const;
    void requestTile(int z, int x, int y);
    QString tileCachePath(int z, int x, int y) const;

    QNetworkAccessManager nam_;
    QCache<QString, QPixmap> tileCache_;
    QSet<QString> inflight_;
    GeoPoint center_{31.2304, 121.4737, 0.0};
    GeoPoint marker_{31.2304, 121.4737, 0.0};
    QVector<GeoPoint> route_;
    int zoom_ = 12;
    bool dragging_ = false;
    bool movedDuringDrag_ = false;
    QPoint lastMouse_;
    QPoint pressPos_;
};

}  // namespace joe
