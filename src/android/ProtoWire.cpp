#include "ProtoWire.h"
#include <cstring>

namespace joe {

void ProtoWriter::writeVarint(std::uint64_t v) {
    do {
        unsigned char byte = static_cast<unsigned char>(v & 0x7Fu);
        v >>= 7;
        if (v != 0) byte |= 0x80u;
        buf_.append(static_cast<char>(byte));
    } while (v != 0);
}

void ProtoWriter::writeTag(std::uint32_t field, std::uint8_t wireType) {
    writeVarint((static_cast<std::uint64_t>(field) << 3) | (wireType & 0x7u));
}

void ProtoWriter::writeBool(std::uint32_t field, bool v) {
    writeTag(field, 0);
    writeVarint(v ? 1u : 0u);
}

void ProtoWriter::writeInt32(std::uint32_t field, std::int32_t v) {
    writeTag(field, 0);
    writeVarint(static_cast<std::uint64_t>(static_cast<std::int64_t>(v)));
}

void ProtoWriter::writeUint32(std::uint32_t field, std::uint32_t v) {
    writeTag(field, 0);
    writeVarint(v);
}

void ProtoWriter::writeUint64(std::uint32_t field, std::uint64_t v) {
    writeTag(field, 0);
    writeVarint(v);
}

void ProtoWriter::writeDouble(std::uint32_t field, double v) {
    writeTag(field, 1);
    std::uint64_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    for (int i = 0; i < 8; ++i) {
        buf_.append(static_cast<char>((bits >> (i * 8)) & 0xFFu));
    }
}

void ProtoWriter::writeFloat(std::uint32_t field, float v) {
    writeTag(field, 5);
    std::uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    for (int i = 0; i < 4; ++i) {
        buf_.append(static_cast<char>((bits >> (i * 8)) & 0xFFu));
    }
}

void ProtoWriter::writeBytes(std::uint32_t field, const QByteArray& data) {
    writeTag(field, 2);
    writeVarint(static_cast<std::uint64_t>(data.size()));
    buf_.append(data);
}

void ProtoWriter::writeString(std::uint32_t field, const QString& text) {
    writeBytes(field, text.toUtf8());
}

void ProtoWriter::writeSubMessage(std::uint32_t field, const QByteArray& sub) {
    writeBytes(field, sub);
}

bool ProtoReader::readVarint(std::uint64_t& out) {
    out = 0;
    int shift = 0;
    while (pos_ < data_.size() && shift < 64) {
        unsigned char b = static_cast<unsigned char>(data_.at(pos_++));
        out |= static_cast<std::uint64_t>(b & 0x7Fu) << shift;
        if ((b & 0x80u) == 0) return true;
        shift += 7;
    }
    return false;
}

bool ProtoReader::nextField(std::uint32_t& field, std::uint8_t& wireType) {
    if (atEnd()) return false;
    std::uint64_t tag = 0;
    if (!readVarint(tag)) return false;
    field = static_cast<std::uint32_t>(tag >> 3);
    wireType = static_cast<std::uint8_t>(tag & 0x7u);
    return field > 0;
}

bool ProtoReader::readFixed64(std::uint64_t& out) {
    if (pos_ + 8 > data_.size()) return false;
    out = 0;
    for (int i = 0; i < 8; ++i) {
        out |= static_cast<std::uint64_t>(static_cast<unsigned char>(data_.at(pos_++))) << (i * 8);
    }
    return true;
}

bool ProtoReader::readFixed32(std::uint32_t& out) {
    if (pos_ + 4 > data_.size()) return false;
    out = 0;
    for (int i = 0; i < 4; ++i) {
        out |= static_cast<std::uint32_t>(static_cast<unsigned char>(data_.at(pos_++))) << (i * 8);
    }
    return true;
}

bool ProtoReader::readDouble(double& out) {
    std::uint64_t bits = 0;
    if (!readFixed64(bits)) return false;
    std::memcpy(&out, &bits, sizeof(out));
    return true;
}

bool ProtoReader::readFloat(float& out) {
    std::uint32_t bits = 0;
    if (!readFixed32(bits)) return false;
    std::memcpy(&out, &bits, sizeof(out));
    return true;
}

bool ProtoReader::readBytes(QByteArray& out) {
    std::uint64_t len = 0;
    if (!readVarint(len)) return false;
    if (len > static_cast<std::uint64_t>(data_.size() - pos_)) return false;
    out = data_.mid(pos_, static_cast<qsizetype>(len));
    pos_ += static_cast<qsizetype>(len);
    return true;
}

bool ProtoReader::readString(QString& out) {
    QByteArray b;
    if (!readBytes(b)) return false;
    out = QString::fromUtf8(b);
    return true;
}

bool ProtoReader::skipField(std::uint8_t wireType) {
    std::uint64_t v = 0;
    QByteArray b;
    std::uint32_t v32 = 0;
    switch (wireType) {
    case 0: return readVarint(v);
    case 1: return readFixed64(v);
    case 2: return readBytes(b);
    case 5: return readFixed32(v32);
    default: return false;
    }
}

QByteArray encodeClipData(const QString& text) {
    ProtoWriter w;
    if (!text.isEmpty()) w.writeString(1, text);
    return w.data();
}

QString decodeClipData(const QByteArray& data) {
    ProtoReader r(data);
    QString text;
    std::uint32_t field = 0;
    std::uint8_t wt = 0;
    while (r.nextField(field, wt)) {
        if (field == 1 && wt == 2) {
            r.readString(text);
        } else if (!r.skipField(wt)) {
            break;
        }
    }
    return text;
}

QByteArray encodeGpsState(const GpsFix& fix) {
    ProtoWriter w;
    // Always write passiveUpdate explicitly (false disables LocationUI 1Hz overwrite).
    w.writeBool(1, fix.passiveUpdate);
    w.writeDouble(2, fix.latitude);
    w.writeDouble(3, fix.longitude);
    if (fix.speed != 0.0) w.writeDouble(4, fix.speed);
    if (fix.bearing != 0.0) w.writeDouble(5, fix.bearing);
    if (fix.altitude != 0.0) w.writeDouble(6, fix.altitude);
    if (fix.satellites > 0) w.writeInt32(7, fix.satellites);
    return w.data();
}

GpsFix decodeGpsState(const QByteArray& data) {
    ProtoReader r(data);
    GpsFix fix;
    std::uint32_t field = 0;
    std::uint8_t wt = 0;
    while (r.nextField(field, wt)) {
        std::uint64_t v = 0;
        if (field == 1 && wt == 0) {
            if (r.readVarint(v)) fix.passiveUpdate = (v != 0);
        } else if (field == 2 && wt == 1) {
            r.readDouble(fix.latitude);
        } else if (field == 3 && wt == 1) {
            r.readDouble(fix.longitude);
        } else if (field == 4 && wt == 1) {
            r.readDouble(fix.speed);
        } else if (field == 5 && wt == 1) {
            r.readDouble(fix.bearing);
        } else if (field == 6 && wt == 1) {
            r.readDouble(fix.altitude);
        } else if (field == 7 && wt == 0) {
            if (r.readVarint(v)) fix.satellites = static_cast<std::int32_t>(v);
        } else if (!r.skipField(wt)) {
            break;
        }
    }
    return fix;
}

QByteArray encodeImageFormat(int imgFormat, std::uint32_t width, std::uint32_t height,
                             int display, const QString& mmapHandle) {
    ProtoWriter w;
    if (imgFormat != 0) w.writeUint32(1, static_cast<std::uint32_t>(imgFormat));
    if (width > 0) w.writeUint32(3, width);
    if (height > 0) w.writeUint32(4, height);
    if (display > 0) w.writeUint32(5, static_cast<std::uint32_t>(display));
    if (!mmapHandle.isEmpty()) {
        ProtoWriter tr;
        tr.writeUint32(1, 1);  // TransportChannel::MMAP
        tr.writeString(2, mmapHandle);
        w.writeSubMessage(6, tr.data());
    }
    return w.data();
}

FrameImage decodeFrameImage(const QByteArray& data) {
    ProtoReader r(data);
    FrameImage img;
    std::uint32_t field = 0;
    std::uint8_t wt = 0;
    while (r.nextField(field, wt)) {
        std::uint64_t v = 0;
        if (field == 1 && wt == 2) {
            QByteArray fmtBytes;
            if (r.readBytes(fmtBytes)) {
                ProtoReader fr(fmtBytes);
                std::uint32_t ff = 0;
                std::uint8_t fwt = 0;
                while (fr.nextField(ff, fwt)) {
                    std::uint64_t fv = 0;
                    if (ff == 1 && fwt == 0) {
                        if (fr.readVarint(fv)) img.format = static_cast<int>(fv);
                    } else if (ff == 2 && fwt == 2) {
                        QByteArray rotBytes;
                        if (fr.readBytes(rotBytes)) {
                            ProtoReader rr(rotBytes);
                            std::uint32_t rf = 0;
                            std::uint8_t rwt = 0;
                            while (rr.nextField(rf, rwt)) {
                                std::uint64_t rv = 0;
                                if (rf == 1 && rwt == 0) {
                                    if (rr.readVarint(rv)) img.rotation = static_cast<int>(rv);
                                } else if (!rr.skipField(rwt)) {
                                    break;
                                }
                            }
                        }
                    } else if (ff == 3 && fwt == 0) {
                        if (fr.readVarint(fv)) img.width = static_cast<std::uint32_t>(fv);
                    } else if (ff == 4 && fwt == 0) {
                        if (fr.readVarint(fv)) img.height = static_cast<std::uint32_t>(fv);
                    } else if (!fr.skipField(fwt)) {
                        break;
                    }
                }
            }
        } else if (field == 2 && wt == 0) {
            if (r.readVarint(v) && img.width == 0) img.width = static_cast<std::uint32_t>(v);
        } else if (field == 3 && wt == 0) {
            if (r.readVarint(v) && img.height == 0) img.height = static_cast<std::uint32_t>(v);
        } else if (field == 4 && wt == 2) {
            r.readBytes(img.pixels);
        } else if (field == 5 && wt == 0) {
            if (r.readVarint(v)) img.seq = static_cast<std::uint32_t>(v);
        } else if (field == 6 && wt == 0) {
            if (r.readVarint(v)) img.timestampUs = v;
        } else if (!r.skipField(wt)) {
            break;
        }
    }
    return img;
}

QByteArray encodeTouchEvent(const QVector<TouchPoint>& touches, int display) {
    ProtoWriter w;
    for (const auto& tp : touches) {
        ProtoWriter tw;
        tw.writeInt32(1, tp.x);
        tw.writeInt32(2, tp.y);
        tw.writeInt32(3, tp.identifier);
        tw.writeInt32(4, tp.pressure);
        w.writeSubMessage(1, tw.data());
    }
    if (display != 0) w.writeInt32(2, display);
    return w.data();
}

QByteArray encodeMouseEvent(std::int32_t x, std::int32_t y, std::int32_t buttons, int display) {
    ProtoWriter w;
    w.writeInt32(1, x);
    w.writeInt32(2, y);
    w.writeInt32(3, buttons);
    if (display != 0) w.writeInt32(4, display);
    return w.data();
}

QByteArray encodeWheelEvent(std::int32_t dx, std::int32_t dy, int display) {
    ProtoWriter w;
    if (dx != 0) w.writeInt32(1, dx);
    if (dy != 0) w.writeInt32(2, dy);
    if (display != 0) w.writeInt32(3, display);
    return w.data();
}

QByteArray encodeKeyboardEvent(int codeType, int eventType, std::int32_t keyCode,
                               const QString& key, const QString& text) {
    ProtoWriter w;
    if (codeType != 0) w.writeInt32(1, codeType);
    if (eventType != 0) w.writeInt32(2, eventType);
    if (keyCode != 0) w.writeInt32(3, keyCode);
    if (!key.isEmpty()) w.writeString(4, key);
    if (!text.isEmpty()) w.writeString(5, text);
    return w.data();
}

QByteArray encodeAudioFormat(std::uint64_t rate, int channels, int sampleFmt, int deliveryMode) {
    ProtoWriter w;
    w.writeUint64(1, rate);
    if (channels != 0) w.writeInt32(2, channels);
    if (sampleFmt != 0) w.writeInt32(3, sampleFmt);
    if (deliveryMode != 0) w.writeInt32(4, deliveryMode);
    return w.data();
}

AudioChunk decodeAudioPacket(const QByteArray& data) {
    ProtoReader r(data);
    AudioChunk chunk;
    std::uint32_t field = 0;
    std::uint8_t wt = 0;
    while (r.nextField(field, wt)) {
        std::uint64_t v = 0;
        if (field == 1 && wt == 2) {
            QByteArray fb;
            if (r.readBytes(fb)) {
                ProtoReader fr(fb);
                std::uint32_t ff = 0;
                std::uint8_t fwt = 0;
                while (fr.nextField(ff, fwt)) {
                    std::uint64_t fv = 0;
                    if (ff == 1 && fwt == 0) {
                        if (fr.readVarint(fv)) chunk.samplingRate = fv;
                    } else if (ff == 2 && fwt == 0) {
                        if (fr.readVarint(fv)) chunk.channels = static_cast<int>(fv);
                    } else if (ff == 3 && fwt == 0) {
                        if (fr.readVarint(fv)) chunk.format = static_cast<int>(fv);
                    } else if (!fr.skipField(fwt)) {
                        break;
                    }
                }
            }
        } else if (field == 2 && wt == 0) {
            if (r.readVarint(v)) chunk.timestamp = v;
        } else if (field == 3 && wt == 2) {
            r.readBytes(chunk.pcm);
        } else if (!r.skipField(wt)) {
            break;
        }
    }
    return chunk;
}

QByteArray encodeRotationModel(float xDeg, float yDeg, float zDeg) {
    ProtoWriter pv;
    QByteArray packed;
    packed.reserve(12);
    float vals[3] = {xDeg, yDeg, zDeg};
    for (float f : vals) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &f, sizeof(bits));
        for (int i = 0; i < 4; ++i) packed.append(static_cast<char>((bits >> (i * 8)) & 0xFFu));
    }
    pv.writeBytes(1, packed);

    ProtoWriter w;
    w.writeInt32(1, 1);  // PhysicalType::ROTATION
    w.writeSubMessage(3, pv.data());
    w.writeInt32(4, 1);  // Interpolation::STEP
    return w.data();
}

}  // namespace joe
