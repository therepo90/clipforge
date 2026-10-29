#pragma once

#include <QImage>
#include <QSize>
#include <QString>
#include <QVector>

#include <cstdint>
#include <optional>

namespace clipforge {

struct VideoStreamInfo {
    int width = 0;
    int height = 0;
    double framesPerSecond = 0.0;
    QString codec;
};

struct AudioStreamInfo {
    int sampleRate = 0;
    int channels = 0;
    QString codec;
};

struct MediaInfo {
    QString path;
    // 0 when the container does not know it (e.g. a still image).
    std::int64_t durationUs = 0;
    std::optional<VideoStreamInfo> video;
    std::optional<AudioStreamInfo> audio;
};

struct ProbeResult {
    std::optional<MediaInfo> info;
    QString error;

    bool ok() const { return info.has_value(); }
};

struct DecodedFrame {
    QImage image;
    // Presentation time of the frame in the media, microseconds from the start of the stream.
    std::int64_t ptsUs = 0;
};

struct FrameResult {
    std::optional<DecodedFrame> frame;
    QString error;

    bool ok() const { return frame.has_value(); }
};

// Loudness outline of a file's audio for drawing: the peak (0..1) of every slice of 1 / peaksPerSecond s.
struct Waveform {
    int peaksPerSecond = 0;
    QVector<float> peaks;
};

struct FrameRequest {
    QString path;
    std::int64_t sourceUs = 0;
    // The frame is scaled down to fit; an empty size keeps the original size.
    QSize maxSize;
    quint64 id = 0;
};

} // namespace clipforge
