#pragma once
#include "android/ProtoWire.h"
#include <QElapsedTimer>
#include <QImage>
#include <QOpenGLWidget>
#include <QPointF>
#include <QRectF>
#include <QTimer>
#include <QVector>

namespace joe {

// Hardware-accelerated OpenGL Android screen canvas with touch, mouse-wheel scroll,
// Ctrl+wheel 2-finger pinch zoom, right-click Back, and keyboard forwarding.
class ScreenCanvas final : public QOpenGLWidget {
    Q_OBJECT
public:
    explicit ScreenCanvas(QWidget* parent = nullptr);

    void setDeviceNaturalSize(int width, int height);
    void setFrame(const FrameImage& frame);
    void setPlaceholderText(const QString& text);
    void clearFrame();

    quint64 frameCount() const { return frameCount_; }
    int fps() const { return currentFps_; }
    std::uint32_t lastSeq() const { return lastSeq_; }
    QSize frameSize() const { return frameImage_.size(); }
    int rotation() const { return rotation_; }
    const QImage& latestImage() const { return frameImage_; }

signals:
    void touchRequested(QVector<TouchPoint> touches);
    void systemKeyRequested(QString keyName);
    void keyEventRequested(int winVirtualKey, bool down);
    void textInputRequested(QString text);
    void statsUpdated();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;

private:
    QRectF computeDrawRect() const;
    bool mapToNaturalPanel(const QPointF& widgetPos, std::int32_t& outX, std::int32_t& outY) const;
    void startSyntheticGesture(const QVector<QVector<TouchPoint>>& steps);

    QImage frameImage_;
    QString placeholder_ = QStringLiteral("正在建立 Android 画面流…");
    int naturalW_ = 1080;
    int naturalH_ = 2280;
    int rotation_ = 0;
    quint64 frameCount_ = 0;
    std::uint32_t lastSeq_ = 0;
    int framesInWindow_ = 0;
    int currentFps_ = 0;
    QElapsedTimer fpsClock_;
    QElapsedTimer dragThrottle_;
    bool dragging_ = false;
    QPointF lastRipplePos_;
    bool showRipple_ = false;
    QTimer rippleTimer_;
    QTimer gestureTimer_;
    QVector<QVector<TouchPoint>> gestureQueue_;
};

}  // namespace joe
