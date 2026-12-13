#pragma once
#include <QByteArray>
#include <QString>
#include <QVector>
#include <cstdint>

namespace joe {

class ProtoWriter {
public:
    void writeVarint(std::uint64_t v);
    void writeTag(std::uint32_t field, std::uint8_t wireType);
    void writeBool(std::uint32_t field, bool v);
    void writeInt32(std::uint32_t field, std::int32_t v);
    void writeUint32(std::uint32_t field, std::uint32_t v);
    void writeUint64(std::uint32_t field, std::uint64_t v);
    void writeDouble(std::uint32_t field, double v);
    void writeFloat(std::uint32_t field, float v);
    void writeBytes(std::uint32_t field, const QByteArray& data);
    void writeString(std::uint32_t field, const QString& text);
    void writeSubMessage(std::uint32_t field, const QByteArray& sub);
    const QByteArray& data() const { return buf_; }

private:
    QByteArray buf_;
};

class ProtoReader {
public:
    explicit ProtoReader(const QByteArray& data) : data_(data) {}
    bool atEnd() const { return pos_ >= data_.size(); }
    bool nextField(std::uint32_t& field, std::uint8_t& wireType);
    bool readVarint(std::uint64_t& out);
    bool readFixed64(std::uint64_t& out);
    bool readFixed32(std::uint32_t& out);
    bool readDouble(double& out);
    bool readFloat(float& out);
    bool readBytes(QByteArray& out);
    bool readString(QString& out);
    bool skipField(std::uint8_t wireType);

private:
    const QByteArray& data_;
    qsizetype pos_ = 0;
};

struct GpsFix {
    bool passiveUpdate = false;
    double latitude = 0.0;
    double longitude = 0.0;
    double speed = 0.0;
    double bearing = 0.0;
    double altitude = 0.0;
    std::int32_t satellites = 7;
};

struct TouchPoint {
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t identifier = 0;
    std::int32_t pressure = 0;  // >0 pressed, 0 released
};

struct FrameImage {
    int format = 1;       // 0=PNG, 1=RGBA8888, 2=RGB888
    int rotation = 0;     // 0=PORTRAIT, 1=LANDSCAPE, 2=REV_PORTRAIT, 3=REV_LANDSCAPE
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    QByteArray pixels;
    std::uint32_t seq = 0;
    std::uint64_t timestampUs = 0;
};

struct AudioChunk {
    std::uint64_t samplingRate = 44100;
    int channels = 1;  // 0=Mono, 1=Stereo
    int format = 1;    // 0=U8, 1=S16
    std::uint64_t timestamp = 0;
    QByteArray pcm;
};

QByteArray encodeClipData(const QString& text);
QString decodeClipData(const QByteArray& data);

QByteArray encodeGpsState(const GpsFix& fix);
GpsFix decodeGpsState(const QByteArray& data);

QByteArray encodeImageFormat(int imgFormat, std::uint32_t width, std::uint32_t height,
                             int display = 0, const QString& mmapHandle = {});
FrameImage decodeFrameImage(const QByteArray& data);

QByteArray encodeTouchEvent(const QVector<TouchPoint>& touches, int display = 0);
QByteArray encodeMouseEvent(std::int32_t x, std::int32_t y, std::int32_t buttons, int display = 0);
QByteArray encodeWheelEvent(std::int32_t dx, std::int32_t dy, int display = 0);
QByteArray encodeKeyboardEvent(int codeType, int eventType, std::int32_t keyCode,
                               const QString& key = {}, const QString& text = {});
QByteArray encodeAudioFormat(std::uint64_t rate = 44100, int channels = 1, int sampleFmt = 1,
                             int deliveryMode = 1);
AudioChunk decodeAudioPacket(const QByteArray& data);
QByteArray encodeRotationModel(float xDeg, float yDeg, float zDeg);

}  // namespace joe
