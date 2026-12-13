#include "ScreenCanvas.h"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace joe {

ScreenCanvas::ScreenCanvas(QWidget* parent)
    : QOpenGLWidget(parent), rippleTimer_(this), gestureTimer_(this) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(false);
    setMinimumSize(280, 420);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    fpsClock_.start();
    dragThrottle_.start();

    rippleTimer_.setSingleShot(true);
    rippleTimer_.setInterval(180);
    connect(&rippleTimer_, &QTimer::timeout, this, [this] {
        showRipple_ = false;
        update();
    });

    gestureTimer_.setInterval(16);
    connect(&gestureTimer_, &QTimer::timeout, this, [this] {
        if (gestureQueue_.isEmpty()) {
            gestureTimer_.stop();
            return;
        }
        auto step = gestureQueue_.takeFirst();
        emit touchRequested(std::move(step));
        if (gestureQueue_.isEmpty()) gestureTimer_.stop();
    });
}

void ScreenCanvas::setDeviceNaturalSize(int width, int height) {
    if (width > 100 && height > 100) {
        naturalW_ = width;
        naturalH_ = height;
    }
}

void ScreenCanvas::setPlaceholderText(const QString& text) {
    placeholder_ = text;
    if (frameImage_.isNull()) update();
}

void ScreenCanvas::clearFrame() {
    gestureTimer_.stop();
    gestureQueue_.clear();
    dragging_ = false;
    frameImage_ = QImage();
    frameCount_ = 0;
    lastSeq_ = 0;
    framesInWindow_ = 0;
    currentFps_ = 0;
    rotation_ = 0;
    fpsClock_.restart();
    update();
    emit statsUpdated();
}

void ScreenCanvas::setFrame(const FrameImage& frame) {
    if (frame.width == 0 || frame.height == 0 || frame.pixels.isEmpty()) return;

    QImage img;
    if (frame.format == 0) {  // PNG
        img.loadFromData(frame.pixels, "PNG");
    } else if (frame.format == 1) {  // RGBA8888
        const qsizetype expected = static_cast<qsizetype>(frame.width) *
                                   static_cast<qsizetype>(frame.height) * 4;
        if (frame.pixels.size() < expected) return;
        img = QImage(static_cast<int>(frame.width), static_cast<int>(frame.height),
                     QImage::Format_RGBA8888);
        const qsizetype stride = static_cast<qsizetype>(frame.width) * 4;
        const char* src = frame.pixels.constData();
        for (int y = 0; y < static_cast<int>(frame.height); ++y) {
            std::memcpy(img.scanLine(y), src + static_cast<qsizetype>(y) * stride,
                        static_cast<size_t>(stride));
        }
    } else if (frame.format == 2) {  // RGB888
        const qsizetype expected = static_cast<qsizetype>(frame.width) *
                                   static_cast<qsizetype>(frame.height) * 3;
        if (frame.pixels.size() < expected) return;
        img = QImage(static_cast<int>(frame.width), static_cast<int>(frame.height),
                     QImage::Format_RGB888);
        const qsizetype stride = static_cast<qsizetype>(frame.width) * 3;
        const char* src = frame.pixels.constData();
        for (int y = 0; y < static_cast<int>(frame.height); ++y) {
            std::memcpy(img.scanLine(y), src + static_cast<qsizetype>(y) * stride,
                        static_cast<size_t>(stride));
        }
    }
    if (img.isNull()) return;

    frameImage_ = std::move(img);
    rotation_ = frame.rotation;
    lastSeq_ = frame.seq;
    ++frameCount_;
    ++framesInWindow_;

    if (fpsClock_.elapsed() >= 1000) {
        currentFps_ = static_cast<int>(
            std::round(framesInWindow_ * 1000.0 / std::max<qint64>(1, fpsClock_.elapsed())));
        framesInWindow_ = 0;
        fpsClock_.restart();
        emit statsUpdated();
    } else if (frameCount_ == 1) {
        emit statsUpdated();
    }
    update();
}

QRectF ScreenCanvas::computeDrawRect() const {
    if (frameImage_.isNull() || width() <= 0 || height() <= 0) return rect();
    const double fw = static_cast<double>(frameImage_.width());
    const double fh = static_cast<double>(frameImage_.height());
    const double pad = 10.0;
    const double availW = std::max(1.0, width() - pad * 2.0);
    const double availH = std::max(1.0, height() - pad * 2.0);
    const double scale = std::min(availW / fw, availH / fh);
    const double dw = fw * scale;
    const double dh = fh * scale;
    return QRectF((width() - dw) * 0.5, (height() - dh) * 0.5, dw, dh);
}

bool ScreenCanvas::mapToNaturalPanel(const QPointF& widgetPos, std::int32_t& outX,
                                     std::int32_t& outY) const {
    if (frameImage_.isNull()) return false;
    const QRectF r = computeDrawRect();
    if (r.width() < 2.0 || r.height() < 2.0) return false;
    const double u = std::clamp((widgetPos.x() - r.left()) / r.width(), 0.0, 1.0);
    const double v = std::clamp((widgetPos.y() - r.top()) / r.height(), 0.0, 1.0);

    double nx = u;
    double ny = v;
    switch (rotation_ & 3) {
    case 1:  // LANDSCAPE (90 deg CCW)
        nx = 1.0 - v;
        ny = u;
        break;
    case 2:  // REVERSE_PORTRAIT (180 deg)
        nx = 1.0 - u;
        ny = 1.0 - v;
        break;
    case 3:  // REVERSE_LANDSCAPE (270 deg CCW / 90 CW)
        nx = v;
        ny = 1.0 - u;
        break;
    default:  // PORTRAIT (0 deg)
        break;
    }

    outX = std::clamp(static_cast<std::int32_t>(std::round(nx * naturalW_)), 0, naturalW_);
    outY = std::clamp(static_cast<std::int32_t>(std::round(ny * naturalH_)), 0, naturalH_);
    return true;
}

void ScreenCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), QColor("#0E2233"));

    if (frameImage_.isNull()) {
        p.setPen(QColor("#A9C3D6"));
        p.setFont(QFont(QStringLiteral("Microsoft YaHei UI"), 11));
        p.drawText(rect(), Qt::AlignCenter, placeholder_);
        return;
    }

    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const QRectF target = computeDrawRect();

    // Subtle device bezel shadow
    p.setPen(QPen(QColor("#264B66"), 1.5));
    p.setBrush(Qt::black);
    p.drawRoundedRect(target.adjusted(-2, -2, 2, 2), 6, 6);
    p.drawImage(target, frameImage_);

    if (showRipple_) {
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(QColor(95, 225, 196, 210), 2.0));
        p.setBrush(QColor(95, 225, 196, 55));
        p.drawEllipse(lastRipplePos_, 12, 12);
    }
}

void ScreenCanvas::mousePressEvent(QMouseEvent* event) {
    setFocus(Qt::MouseFocusReason);
    if (event->button() == Qt::RightButton) {
        emit systemKeyRequested(QStringLiteral("GoBack"));
        return;
    }
    if (event->button() != Qt::LeftButton) return;
    std::int32_t x = 0, y = 0;
    if (!mapToNaturalPanel(event->position(), x, y)) return;
    dragging_ = true;
    dragThrottle_.restart();
    lastRipplePos_ = event->position();
    showRipple_ = true;
    rippleTimer_.start();
    update();
    emit touchRequested({{x, y, 0, 1024}});
}

void ScreenCanvas::mouseMoveEvent(QMouseEvent* event) {
    if (!dragging_) return;
    if (dragThrottle_.elapsed() < 16) return;
    std::int32_t x = 0, y = 0;
    if (!mapToNaturalPanel(event->position(), x, y)) return;
    dragThrottle_.restart();
    emit touchRequested({{x, y, 0, 1024}});
}

void ScreenCanvas::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || !dragging_) return;
    dragging_ = false;
    std::int32_t x = 0, y = 0;
    if (!mapToNaturalPanel(event->position(), x, y)) return;
    emit touchRequested({{x, y, 0, 0}});
}

void ScreenCanvas::startSyntheticGesture(const QVector<QVector<TouchPoint>>& steps) {
    if (steps.isEmpty()) return;
    gestureQueue_ = steps;
    auto first = gestureQueue_.takeFirst();
    emit touchRequested(std::move(first));
    if (!gestureQueue_.isEmpty()) gestureTimer_.start();
}

void ScreenCanvas::wheelEvent(QWheelEvent* event) {
    if (frameImage_.isNull()) return;
    const int dy = event->angleDelta().y();
    if (dy == 0) return;

    std::int32_t cx = 0, cy = 0;
    if (!mapToNaturalPanel(event->position(), cx, cy)) return;

    QVector<QVector<TouchPoint>> steps;
    if (event->modifiers().testFlag(Qt::ControlModifier)) {
        // Ctrl + Wheel -> real 2-finger pinch zoom!
        const int rStart = (dy > 0) ? 100 : 260;
        const int rEnd = (dy > 0) ? 260 : 100;
        constexpr int kSteps = 6;
        for (int i = 0; i <= kSteps; ++i) {
            const int r = rStart + (rEnd - rStart) * i / kSteps;
            const int y1 = std::clamp(cy - r, 20, naturalH_ - 20);
            const int y2 = std::clamp(cy + r, 20, naturalH_ - 20);
            steps.append({{cx, y1, 0, 1024}, {cx, y2, 1, 1024}});
        }
        const int y1End = std::clamp(cy - rEnd, 20, naturalH_ - 20);
        const int y2End = std::clamp(cy + rEnd, 20, naturalH_ - 20);
        steps.append({{cx, y1End, 0, 0}, {cx, y2End, 1, 0}});
    } else {
        // Standard touch-only phone AVDs ignore QEMU MouseWheel; synthesize smooth touch scroll!
        const int travel = (dy > 0) ? 260 : -260;
        constexpr int kSteps = 5;
        for (int i = 0; i <= kSteps; ++i) {
            const int yy = std::clamp(cy + travel * i / kSteps, 40, naturalH_ - 40);
            steps.append({{cx, yy, 0, 1024}});
        }
        const int yEnd = std::clamp(cy + travel, 40, naturalH_ - 40);
        steps.append({{cx, yEnd, 0, 0}});
    }
    startSyntheticGesture(steps);
    event->accept();
}

void ScreenCanvas::keyPressEvent(QKeyEvent* event) {
    if (frameImage_.isNull()) {
        QOpenGLWidget::keyPressEvent(event);
        return;
    }
    if (event->key() == Qt::Key_Escape) {
        emit systemKeyRequested(QStringLiteral("GoBack"));
        return;
    }
    if (event->key() == Qt::Key_Home && event->modifiers() == Qt::NoModifier) {
        emit systemKeyRequested(QStringLiteral("GoHome"));
        return;
    }
    const QString txt = event->text();
    if (!txt.isEmpty() && !event->modifiers().testFlag(Qt::ControlModifier) &&
        !event->modifiers().testFlag(Qt::AltModifier)) {
        const QChar ch = txt.at(0);
        if (ch.unicode() >= 0x20 && ch.unicode() < 0x7F) {
            emit textInputRequested(txt);
            return;
        }
    }
    const auto vk = static_cast<int>(event->nativeVirtualKey());
    if (vk > 0) emit keyEventRequested(vk, true);
}

void ScreenCanvas::keyReleaseEvent(QKeyEvent* event) {
    if (frameImage_.isNull()) {
        QOpenGLWidget::keyReleaseEvent(event);
        return;
    }
    if (event->key() == Qt::Key_Escape ||
        (event->key() == Qt::Key_Home && event->modifiers() == Qt::NoModifier)) {
        return;
    }
    const QString txt = event->text();
    if (!txt.isEmpty() && !event->modifiers().testFlag(Qt::ControlModifier) &&
        !event->modifiers().testFlag(Qt::AltModifier)) {
        const QChar ch = txt.at(0);
        if (ch.unicode() >= 0x20 && ch.unicode() < 0x7F) return;
    }
    const auto vk = static_cast<int>(event->nativeVirtualKey());
    if (vk > 0) emit keyEventRequested(vk, false);
}

}  // namespace joe
