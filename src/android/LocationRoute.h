#pragma once
#include <QString>
#include <QVector>

namespace joe {

struct GeoPoint {
    double lat = 0.0;
    double lon = 0.0;
    double alt = 0.0;
};

struct RouteSample {
    GeoPoint point;
    double bearingDeg = 0.0;
    bool finished = false;
};

bool isValidCoord(double lat, double lon);
double haversineMeters(const GeoPoint& a, const GeoPoint& b);
double initialBearingDeg(const GeoPoint& a, const GeoPoint& b);
double routeTotalMeters(const QVector<GeoPoint>& route);
RouteSample sampleRouteAtDistance(const QVector<GeoPoint>& route, double distMeters);

// Optional China GCJ-02 <-> WGS-84 coordinate helpers
GeoPoint gcj02ToWgs84(double lat, double lon);
GeoPoint wgs84ToGcj02(double lat, double lon);

// Zero-dependency GPX 1.1 & KML 2.2 parsers (via QXmlStreamReader)
QVector<GeoPoint> parseGpxXml(const QString& xmlText);
QVector<GeoPoint> parseKmlXml(const QString& xmlText);
QVector<GeoPoint> loadTrackFile(const QString& filePath, QString* errorOut = nullptr);

}  // namespace joe
