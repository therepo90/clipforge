#pragma once

#include <QImage>
#include <QSize>
#include <QString>
#include <QStringList>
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

// What a file is, for sorting it in the Library: a still picture, a video (with or without sound), or sound alone.
enum class MediaType { Image, Video, Audio };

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

// Small frames of a video at a regular interval, for the filmstrip on timeline clips and the Clip Bin.
struct Thumbnails {
    std::int64_t intervalUs = 0;
    QVector<QImage> frames;
};

struct ExportSettings {
    QString path;
    // Even width and height (the H.264 encoders need them).
    QSize size;
    int framesPerSecond = 30;
    // Tried in order; hardware and system encoders first, the software ones as a fallback. All are LGPL-safe
    // (no x264), see ADR 0002.
    QStringList videoEncoders{QStringLiteral("h264_nvenc"), QStringLiteral("h264_qsv"), QStringLiteral("h264_amf"),
                              QStringLiteral("h264_mf"),    QStringLiteral("libopenh264"), QStringLiteral("mpeg4")};
    // The size the canvas is drawn at; empty = size. When its shape differs from size, the frame is filled
    // around it (Compositor::fillFrame).
    QSize canvasSize;
    // Video bits per second; 0 = chosen from the frame size.
    std::int64_t videoBitRate = 0;
    // AAC bits per second (48 kHz stereo).
    int audioBitRate = 160'000;
};

// The Produce presets: the editing dimensions as they are, fixed frames for YouTube, MP4 at the canvas's own shape
// capped in size, or a size of one's own.
enum class ProducePreset {
    EditingDimensions,
    YouTubeVideo,
    YouTubeShort,
    Mp4Up1080,
    Mp4Up720,
    Mp4Up480,
    Custom,
};

// Where a production spent its time (milliseconds summed over all frames; stages that run in parallel can add up to
// more than the total).
struct ExportStats {
    int frames = 0;
    qint64 totalMs = 0;
    qint64 decodeMs = 0;
    qint64 composeMs = 0;
    qint64 convertMs = 0;
    qint64 encodeMs = 0;

    // Frames produced per second of rendering.
    double framesPerSecond() const { return totalMs > 0 ? frames * 1000.0 / static_cast<double>(totalMs) : 0.0; }
};

struct ExportResult {
    QString error;
    QString videoEncoder;
    bool cancelled = false;
    // Export audio as: the audio encoder used (pcm_s16le, aac).
    QString audioEncoder;
    ExportStats stats;

    bool ok() const { return error.isEmpty() && !cancelled; }
};

struct FrameRequest {
    QString path;
    std::int64_t sourceUs = 0;
    // The frame is scaled down to fit; an empty size keeps the original size.
    QSize maxSize;
    quint64 id = 0;
};

} // namespace clipforge
