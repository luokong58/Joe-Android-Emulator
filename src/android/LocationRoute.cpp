#include "LocationRoute.h"
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <algorithm>
#include <cmath>

namespace joe {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kEarthRadiusM = 6371000.0;
constexpr double kDegToRad = kPi / 180.0;
constexpr double kRadToDeg = 180.0 / kPi;

bool outOfChina(double lat, double lon) {
    return lon < 72.004 || lon > 137.8347 || lat < 0.8293 || lat > 55.8271;
}

double transformLat(double x, double y) {
    double ret = -100.0 + 2.0 * x + 3.0 * y + 0.2 * y * y + 0.1 * x * y +
                 0.2 * std::sqrt(std::abs(x));
    ret += (20.0 * std::sin(6.0 * x * kPi) + 20.0 * std::sin(2.0 * x * kPi)) * 2.0 / 3.0;
    ret += (20.0 * std::sin(y * kPi) + 40.0 * std::sin(y / 3.0 * kPi)) * 2.0 / 3.0;
    ret += (160.0 * std::sin(y / 12.0 * kPi) + 320.0 * std::sin(y * kPi / 30.0)) * 2.0 / 3.0;
    return ret;
}

double transformLon(double x, double y) {
    double ret = 300.0 + x + 2.0 * y + 0.1 * x * x + 0.1 * x * y +
                 0.1 * std::sqrt(std::abs(x));
    ret += (20.0 * std::sin(6.0 * x * kPi) + 20.0 * std::sin(2.0 * x * kPi)) * 2.0 / 3.0;
    ret += (20.0 * std::sin(x * kPi) + 40.0 * std::sin(x / 3.0 * kPi)) * 2.0 / 3.0;
    ret += (150.0 * std::sin(x / 12.0 * kPi) + 300.0 * std::sin(x / 30.0 * kPi)) * 2.0 / 3.0;
    return ret;
}
}  // namespace

bool isValidCoord(double lat, double lon) {
    return std::isfinite(lat) && std::isfinite(lon) && lat >= -90.0 && lat <= 90.0 &&
           lon >= -180.0 && lon <= 180.0;
}

double haversineMeters(const GeoPoint& a, const GeoPoint& b) {
    const double dLat = (b.lat - a.lat) * kDegToRad;
    const double dLon = (b.lon - a.lon) * kDegToRad;
    const double lat1 = a.lat * kDegToRad;
    const double lat2 = b.lat * kDegToRad;
    const double s1 = std::sin(dLat * 0.5);
    const double s2 = std::sin(dLon * 0.5);
    const double h = s1 * s1 + std::cos(lat1) * std::cos(lat2) * s2 * s2;
    return 2.0 * kEarthRadiusM * std::asin(std::min(1.0, std::sqrt(std::max(0.0, h))));
}

double initialBearingDeg(const GeoPoint& a, const GeoPoint& b) {
    const double lat1 = a.lat * kDegToRad;
    const double lat2 = b.lat * kDegToRad;
    const double dLon = (b.lon - a.lon) * kDegToRad;
    const double y = std::sin(dLon) * std::cos(lat2);
    const double x = std::cos(lat1) * std::sin(lat2) -
                     std::sin(lat1) * std::cos(lat2) * std::cos(dLon);
    double brng = std::atan2(y, x) * kRadToDeg;
    return std::fmod(brng + 360.0, 360.0);
}

double routeTotalMeters(const QVector<GeoPoint>& route) {
    double total = 0.0;
    for (qsizetype i = 1; i < route.size(); ++i) {
        total += haversineMeters(route[i - 1], route[i]);
    }
    return total;
}

RouteSample sampleRouteAtDistance(const QVector<GeoPoint>& route, double distMeters) {
    RouteSample s;
    if (route.isEmpty()) {
        s.finished = true;
        return s;
    }
    if (route.size() == 1 || distMeters <= 0.0) {
        s.point = route.first();
        s.bearingDeg = route.size() > 1 ? initialBearingDeg(route[0], route[1]) : 0.0;
        s.finished = (route.size() == 1);
        return s;
    }
    double acc = 0.0;
    for (qsizetype i = 1; i < route.size(); ++i) {
        const double seg = haversineMeters(route[i - 1], route[i]);
        if (acc + seg >= distMeters && seg > 1e-6) {
            const double t = (distMeters - acc) / seg;
            s.point.lat = route[i - 1].lat + (route[i].lat - route[i - 1].lat) * t;
            s.point.lon = route[i - 1].lon + (route[i].lon - route[i - 1].lon) * t;
            s.point.alt = route[i - 1].alt + (route[i].alt - route[i - 1].alt) * t;
            s.bearingDeg = initialBearingDeg(route[i - 1], route[i]);
            s.finished = false;
            return s;
        }
        acc += seg;
    }
    s.point = route.last();
    s.bearingDeg = initialBearingDeg(route[route.size() - 2], route.last());
    s.finished = true;
    return s;
}

GeoPoint wgs84ToGcj02(double lat, double lon) {
    if (outOfChina(lat, lon)) return {lat, lon, 0.0};
    constexpr double a = 6378245.0;
    constexpr double ee = 0.00669342162296594323;
    double dLat = transformLat(lon - 105.0, lat - 35.0);
    double dLon = transformLon(lon - 105.0, lat - 35.0);
    const double radLat = lat / 180.0 * kPi;
    double magic = std::sin(radLat);
    magic = 1.0 - ee * magic * magic;
    const double sqrtMagic = std::sqrt(magic);
    dLat = (dLat * 180.0) / ((a * (1.0 - ee)) / (magic * sqrtMagic) * kPi);
    dLon = (dLon * 180.0) / (a / sqrtMagic * std::cos(radLat) * kPi);
    return {lat + dLat, lon + dLon, 0.0};
}

GeoPoint gcj02ToWgs84(double lat, double lon) {
    if (outOfChina(lat, lon)) return {lat, lon, 0.0};
    auto g = wgs84ToGcj02(lat, lon);
    return {lat * 2.0 - g.lat, lon * 2.0 - g.lon, 0.0};
}

QVector<GeoPoint> parseGpxXml(const QString& xmlText) {
    QVector<GeoPoint> points;
    QXmlStreamReader xml(xmlText);
    bool inPoint = false;
    GeoPoint cur;
    while (!xml.atEnd()) {
        auto tok = xml.readNext();
        if (tok == QXmlStreamReader::StartElement) {
            auto tag = xml.name().toString().toLower();
            if (tag == QStringLiteral("trkpt") || tag == QStringLiteral("rtept") ||
                tag == QStringLiteral("wpt")) {
                bool okLat = false, okLon = false;
                double lat = xml.attributes().value(QStringLiteral("lat")).toDouble(&okLat);
                double lon = xml.attributes().value(QStringLiteral("lon")).toDouble(&okLon);
                if (okLat && okLon && isValidCoord(lat, lon)) {
                    cur = {lat, lon, 0.0};
                    inPoint = true;
                }
            } else if (inPoint && tag == QStringLiteral("ele")) {
                bool okAlt = false;
                double alt = xml.readElementText().trimmed().toDouble(&okAlt);
                if (okAlt && std::isfinite(alt)) cur.alt = alt;
            }
        } else if (tok == QXmlStreamReader::EndElement) {
            auto tag = xml.name().toString().toLower();
            if (inPoint && (tag == QStringLiteral("trkpt") || tag == QStringLiteral("rtept") ||
                            tag == QStringLiteral("wpt"))) {
                points.append(cur);
                inPoint = false;
            }
        }
    }
    return points;
}

QVector<GeoPoint> parseKmlXml(const QString& xmlText) {
    QVector<GeoPoint> points;
    QXmlStreamReader xml(xmlText);
    static const QRegularExpression wsRe(QStringLiteral("\\s+"));
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement &&
            xml.name().toString().compare(QStringLiteral("coordinates"), Qt::CaseInsensitive) == 0) {
            auto body = xml.readElementText().trimmed();
            auto tuples = body.split(wsRe, Qt::SkipEmptyParts);
            for (const auto& t : tuples) {
                auto parts = t.split(QLatin1Char(','));
                if (parts.size() < 2) continue;
                bool okLon = false, okLat = false;
                double lon = parts[0].toDouble(&okLon);
                double lat = parts[1].toDouble(&okLat);
                double alt = parts.size() >= 3 ? parts[2].toDouble() : 0.0;
                if (okLat && okLon && isValidCoord(lat, lon)) {
                    points.append({lat, lon, std::isfinite(alt) ? alt : 0.0});
                }
            }
        }
    }
    return points;
}

QVector<GeoPoint> loadTrackFile(const QString& filePath, QString* errorOut) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorOut) *errorOut = QStringLiteral("无法打开轨迹文件。");
        return {};
    }
    if (f.size() > 16LL * 1024 * 1024) {
        if (errorOut) *errorOut = QStringLiteral("轨迹文件过大（上限 16 MB）。");
        return {};
    }
    const QString text = QString::fromUtf8(f.readAll());
    QVector<GeoPoint> pts;
    const QString ext = QFileInfo(filePath).suffix().toLower();
    if (ext == QStringLiteral("gpx")) {
        pts = parseGpxXml(text);
    } else if (ext == QStringLiteral("kml")) {
        pts = parseKmlXml(text);
    } else {
        pts = parseGpxXml(text);
        if (pts.isEmpty()) pts = parseKmlXml(text);
    }
    if (pts.isEmpty() && errorOut) {
        *errorOut = QStringLiteral("未在文件中解析到有效经纬度点（支持标准 GPX / KML）。");
    }
    return pts;
}

}  // namespace joe
