#include "MapWidget.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPainterPath>
#include <QStandardPaths>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace joe {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr int kTileSize = 256;
}

MapWidget::MapWidget(QWidget* parent) : QWidget(parent), nam_(this), tileCache_(180) {
    setMinimumHeight(250);
    setCursor(Qt::CrossCursor);
    setMouseTracking(false);
}

QPointF MapWidget::latLonToWorldPx(double lat, double lon, int z) const {
    const double clampedLat = std::clamp(lat, -85.05112878, 85.05112878);
    const double n = std::pow(2.0, z) * kTileSize;
    const double x = (lon + 180.0) / 360.0 * n;
    const double rad = clampedLat * kPi / 180.0;
    const double y = (1.0 - std::log(std::tan(rad) + 1.0 / std::cos(rad)) / kPi) * 0.5 * n;
    return {x, y};
}

GeoPoint MapWidget::worldPxToLatLon(const QPointF& worldPx, int z) const {
    const double n = std::pow(2.0, z) * kTileSize;
    const double lon = worldPx.x() / n * 360.0 - 180.0;
    const double yNorm = kPi * (1.0 - 2.0 * worldPx.y() / n);
    const double lat = std::atan(std::sinh(yNorm)) * 180.0 / kPi;
    return {std::clamp(lat, -85.05112878, 85.05112878), std::clamp(lon, -180.0, 180.0), 0.0};
}

QPointF MapWidget::latLonToScreen(double lat, double lon) const {
    const QPointF c = latLonToWorldPx(center_.lat, center_.lon, zoom_);
    const QPointF p = latLonToWorldPx(lat, lon, zoom_);
    return QPointF(width() * 0.5 + (p.x() - c.x()), height() * 0.5 + (p.y() - c.y()));
}

GeoPoint MapWidget::screenToLatLon(const QPointF& pos) const {
    const QPointF c = latLonToWorldPx(center_.lat, center_.lon, zoom_);
    const QPointF w(c.x() + (pos.x() - width() * 0.5), c.y() + (pos.y() - height() * 0.5));
    return worldPxToLatLon(w, zoom_);
}

void MapWidget::setMarker(double lat, double lon, bool recenter) {
    if (!isValidCoord(lat, lon)) return;
    marker_ = {lat, lon, 0.0};
    if (recenter) center_ = marker_;
    update();
}

void MapWidget::setRoute(const QVector<GeoPoint>& route) {
    route_ = route;
    if (!route_.isEmpty()) {
        center_ = route_.first();
        marker_ = route_.first();
    }
    update();
}

void MapWidget::setActiveRoutePoint(double lat, double lon) {
    if (!isValidCoord(lat, lon)) return;
    marker_ = {lat, lon, 0.0};
    update();
}

void MapWidget::setZoom(int z) {
    zoom_ = std::clamp(z, 2, 18);
    update();
}

QString MapWidget::tileCachePath(int z, int x, int y) const {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
                        QStringLiteral("/tilecache/%1/%2").arg(z).arg(x);
    return dir + QStringLiteral("/%1.png").arg(y);
}

void MapWidget::requestTile(int z, int x, int y) {
    if (QGuiApplication::platformName() == QStringLiteral("offscreen")) return;
    const QString key = QStringLiteral("%1/%2/%3").arg(z).arg(x).arg(y);
    if (tileCache_.contains(key) || inflight_.contains(key)) return;

    const QString diskPath = tileCachePath(z, x, y);
    if (QFile::exists(diskPath)) {
        auto* pm = new QPixmap(diskPath);
        if (!pm->isNull()) {
            tileCache_.insert(key, pm);
            return;
        }
        delete pm;
    }

    inflight_.insert(key);
    const QUrl url(QStringLiteral("https://tile.openstreetmap.org/%1/%2/%3.png").arg(z).arg(x).arg(y));
    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", "JoeAndroidEmulator/1.4 (Windows x64 Desktop)");
    req.setTransferTimeout(5000);
    auto* reply = nam_.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, key, diskPath] {
        inflight_.remove(key);
        if (reply->error() == QNetworkReply::NoError) {
            const QByteArray bytes = reply->readAll();
            auto* pm = new QPixmap();
            if (pm->loadFromData(bytes, "PNG") && !pm->isNull()) {
                QDir().mkpath(QFileInfo(diskPath).absolutePath());
                QFile f(diskPath);
                if (f.open(QIODevice::WriteOnly)) f.write(bytes);
                tileCache_.insert(key, pm);
                update();
            } else {
                delete pm;
            }
        }
        reply->deleteLater();
    });
}

void MapWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Offline-friendly clean canvas background
    p.fillRect(rect(), QColor("#E7EEF3"));

    const int maxTiles = 1 << zoom_;
    const QPointF cWorld = latLonToWorldPx(center_.lat, center_.lon, zoom_);
    const double leftX = cWorld.x() - width() * 0.5;
    const double topY = cWorld.y() - height() * 0.5;

    const int minTx = static_cast<int>(std::floor(leftX / kTileSize));
    const int maxTx = static_cast<int>(std::floor((leftX + width()) / kTileSize));
    const int minTy = std::max(0, static_cast<int>(std::floor(topY / kTileSize)));
    const int maxTy = std::min(maxTiles - 1, static_cast<int>(std::floor((topY + height()) / kTileSize)));

    // Draw grid + tiles
    p.setPen(QPen(QColor("#D1DEE8"), 1));
    for (int ty = minTy; ty <= maxTy; ++ty) {
        for (int tx = minTx; tx <= maxTx; ++tx) {
            int wrappedTx = ((tx % maxTiles) + maxTiles) % maxTiles;
            const int sx = static_cast<int>(std::round(tx * kTileSize - leftX));
            const int sy = static_cast<int>(std::round(ty * kTileSize - topY));
            const QString key = QStringLiteral("%1/%2/%3").arg(zoom_).arg(wrappedTx).arg(ty);
            if (auto* pm = tileCache_.object(key)) {
                p.drawPixmap(sx, sy, *pm);
            } else {
                p.drawRect(sx, sy, kTileSize, kTileSize);
                requestTile(zoom_, wrappedTx, ty);
            }
        }
    }

    // Draw GPX/KML route polyline
    if (route_.size() >= 2) {
        QPainterPath path;
        path.moveTo(latLonToScreen(route_.first().lat, route_.first().lon));
        for (qsizetype i = 1; i < route_.size(); ++i) {
            path.lineTo(latLonToScreen(route_[i].lat, route_[i].lon));
        }
        p.setPen(QPen(QColor("#087963"), 3.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }

    // Draw active pin marker
    const QPointF mp = latLonToScreen(marker_.lat, marker_.lon);
    p.setPen(QPen(Qt::white, 2.5));
    p.setBrush(QColor("#D9383A"));
    p.drawEllipse(mp, 9, 9);
    p.setBrush(Qt::white);
    p.drawEllipse(mp, 3, 3);

    // Coordinate & zoom HUD badge
    const QString hud = QStringLiteral("WGS-84  %1, %2  ·  缩放 Z%3（左键选点 / 拖拽平移 / 滚轮缩放）")
                            .arg(marker_.lat, 0, 'f', 5)
                            .arg(marker_.lon, 0, 'f', 5)
                            .arg(zoom_);
    QRect hudRect(10, height() - 32, std::min(width() - 20, 460), 24);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(16, 40, 60, 210));
    p.drawRoundedRect(hudRect, 6, 6);
    p.setPen(Qt::white);
    p.setFont(QFont(QStringLiteral("Microsoft YaHei UI"), 9));
    p.drawText(hudRect.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, hud);

    // Border frame
    p.setPen(QPen(QColor("#C9D7E1"), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(rect().adjusted(0, 0, -1, -1));
}

void MapWidget::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton) {
        dragging_ = true;
        movedDuringDrag_ = false;
        pressPos_ = e->pos();
        lastMouse_ = e->pos();
    }
}

void MapWidget::mouseMoveEvent(QMouseEvent* e) {
    if (!dragging_) return;
    const QPoint delta = e->pos() - lastMouse_;
    if ((e->pos() - pressPos_).manhattanLength() > 5) movedDuringDrag_ = true;
    lastMouse_ = e->pos();
    if (movedDuringDrag_) {
        const QPointF c = latLonToWorldPx(center_.lat, center_.lon, zoom_);
        center_ = worldPxToLatLon({c.x() - delta.x(), c.y() - delta.y()}, zoom_);
        update();
    }
}

void MapWidget::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && dragging_) {
        dragging_ = false;
        if (!movedDuringDrag_) {
            marker_ = screenToLatLon(e->position());
            update();
            emit pointPicked(marker_.lat, marker_.lon);
        }
    }
}

void MapWidget::wheelEvent(QWheelEvent* e) {
    const int delta = e->angleDelta().y();
    if (delta > 0 && zoom_ < 18) setZoom(zoom_ + 1);
    else if (delta < 0 && zoom_ > 2) setZoom(zoom_ - 1);
}

}  // namespace joe
