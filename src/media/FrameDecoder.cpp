#include "media/FrameDecoder.h"

#include "media/Ffmpeg.h"

#include <algorithm>
#include <cmath>

namespace clipforge {

namespace {

constexpr AVRational kMicroseconds{1, 1'000'000};
// Stepping forward by less than this keeps decoding from the current position instead of seeking: decoding
// a few more frames is cheaper than seeking back to the previous keyframe and decoding from there.
constexpr std::int64_t kForwardDecodeWindowUs = 2'000'000;

FrameResult failure(const QString& message) { return FrameResult{std::nullopt, message}; }

QSize fitInside(int width, int height, QSize maxSize) {
    if (maxSize.isEmpty() || (width <= maxSize.width() && height <= maxSize.height())) {
        return {width, height};
    }
    const double scale = std::min(static_cast<double>(maxSize.width()) / width,
                                  static_cast<double>(maxSize.height()) / height);
    return {std::max(1, static_cast<int>(std::lround(width * scale))),
            std::max(1, static_cast<int>(std::lround(height * scale)))};
}

} // namespace

struct FrameDecoder::State {
    ffmpeg::FormatContextPtr format;
    ffmpeg::CodecContextPtr codec;
    ffmpeg::PacketPtr packet;
    ffmpeg::FramePtr decoded;
    // The latest decoded frame, kept so a request inside it or past the end needs no decoding.
    ffmpeg::FramePtr last;
    ffmpeg::ScalerPtr scaler;
    int streamIndex = -1;
    AVRational timeBase{1, 1};
    std::int64_t startPts = 0;
    std::int64_t frameDurationPts = 1;
    bool hasLast = false;
    std::int64_t lastPts = 0;
    std::int64_t lastDurationPts = 1;
    bool drained = false;
    // A single picture: never seeked (image2 reads nothing after a seek); its one frame answers every position.
    bool still = false;
    // A still's picture, converted once for the size it was asked at.
    QImage stillImage;
    QSize stillRequest;

    std::int64_t toStreamPts(std::int64_t microseconds) const {
        return av_rescale_q(microseconds, kMicroseconds, timeBase) + startPts;
    }

    std::int64_t toMicroseconds(std::int64_t pts) const {
        return av_rescale_q(pts - startPts, timeBase, kMicroseconds);
    }

    bool lastCovers(std::int64_t pts) const { return hasLast && pts >= lastPts && pts < lastPts + lastDurationPts; }

    void seek(std::int64_t pts) {
        // A failed seek leaves the reader where it was; the last frame still answers.
        if (still) {
            return;
        }
        if (av_seek_frame(format.get(), streamIndex, pts, AVSEEK_FLAG_BACKWARD) >= 0) {
            avcodec_flush_buffers(codec.get());
            hasLast = false;
            drained = false;
        }
    }

    // Decodes until a frame covers targetPts or the stream ends. Returns false on a decoding error.
    bool decodeUntil(std::int64_t targetPts) {
        while (true) {
            const int received = avcodec_receive_frame(codec.get(), decoded.get());
            if (received == 0) {
                std::int64_t pts = decoded->best_effort_timestamp;
                if (pts == AV_NOPTS_VALUE) {
                    pts = hasLast ? lastPts + lastDurationPts : startPts;
                }
                av_frame_unref(last.get());
                av_frame_move_ref(last.get(), decoded.get());
                hasLast = true;
                lastPts = pts;
                lastDurationPts = last->duration > 0 ? last->duration : frameDurationPts;
                if (pts + lastDurationPts > targetPts) {
                    return true;
                }
                continue;
            }
            if (received == AVERROR_EOF) {
                return hasLast;
            }
            if (received != AVERROR(EAGAIN)) {
                return false;
            }

            if (drained) {
                return hasLast;
            }
            const int read = av_read_frame(format.get(), packet.get());
            if (read < 0) {
                // End of file (or an unreadable tail): flush the frames the decoder still holds.
                avcodec_send_packet(codec.get(), nullptr);
                drained = true;
                continue;
            }
            if (packet->stream_index == streamIndex) {
                avcodec_send_packet(codec.get(), packet.get());
            }
            av_packet_unref(packet.get());
        }
    }

    FrameResult convertLast(QSize maxSize) {
        if (still && !stillImage.isNull() && stillRequest == maxSize) {
            return FrameResult{DecodedFrame{stillImage, toMicroseconds(lastPts)}, {}};
        }
        const QSize size = fitInside(last->width, last->height, maxSize);
        scaler.reset(sws_getCachedContext(scaler.release(), last->width, last->height,
                                          static_cast<AVPixelFormat>(last->format), size.width(), size.height(),
                                          AV_PIX_FMT_RGBA, SWS_BILINEAR, nullptr, nullptr, nullptr));
        if (!scaler) {
            return failure(QStringLiteral("Cannot convert the frame to RGB"));
        }
        QImage image(size, QImage::Format_RGBA8888);
        uint8_t* destination[4] = {image.bits(), nullptr, nullptr, nullptr};
        const int destinationStride[4] = {static_cast<int>(image.bytesPerLine()), 0, 0, 0};
        sws_scale(scaler.get(), last->data, last->linesize, 0, last->height, destination, destinationStride);
        if (still) {
            stillImage = image;
            stillRequest = maxSize;
        }
        return FrameResult{DecodedFrame{std::move(image), toMicroseconds(lastPts)}, {}};
    }
};

FrameDecoder::FrameDecoder() = default;
FrameDecoder::~FrameDecoder() = default;

QString FrameDecoder::open(const QString& path) {
    m_state.reset();
    auto state = std::make_unique<State>();

    AVFormatContext* raw = nullptr;
    const QByteArray utf8Path = path.toUtf8();
    int code = avformat_open_input(&raw, utf8Path.constData(), nullptr, nullptr);
    if (code < 0) {
        return QStringLiteral("Cannot open %1: %2").arg(path, ffmpeg::Error::describe(code));
    }
    state->format.reset(raw);
    code = avformat_find_stream_info(state->format.get(), nullptr);
    if (code < 0) {
        return QStringLiteral("Cannot read streams of %1: %2").arg(path, ffmpeg::Error::describe(code));
    }

    state->streamIndex = ffmpeg::Streams::findBest(state->format.get(), AVMEDIA_TYPE_VIDEO);
    if (state->streamIndex < 0) {
        return QStringLiteral("%1 has no video stream").arg(path);
    }
    AVStream* stream = state->format->streams[state->streamIndex];
    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (codec == nullptr) {
        return QStringLiteral("No decoder for %1 in %2").arg(QString::fromUtf8(avcodec_get_name(stream->codecpar->codec_id)), path);
    }
    state->codec.reset(avcodec_alloc_context3(codec));
    avcodec_parameters_to_context(state->codec.get(), stream->codecpar);
    // 0 lets FFmpeg pick the thread count for the machine.
    state->codec->thread_count = 0;
    code = avcodec_open2(state->codec.get(), codec, nullptr);
    if (code < 0) {
        return QStringLiteral("Cannot open the decoder for %1: %2").arg(path, ffmpeg::Error::describe(code));
    }

    state->still = ffmpeg::Streams::isStill(state->format.get());
    state->timeBase = stream->time_base;
    state->startPts = stream->start_time == AV_NOPTS_VALUE ? 0 : stream->start_time;
    const AVRational frameRate = av_guess_frame_rate(state->format.get(), stream, nullptr);
    if (frameRate.num > 0 && frameRate.den > 0) {
        state->frameDurationPts = std::max<std::int64_t>(av_rescale_q(1, av_inv_q(frameRate), state->timeBase), 1);
    }
    state->packet.reset(av_packet_alloc());
    state->decoded.reset(av_frame_alloc());
    state->last.reset(av_frame_alloc());

    m_state = std::move(state);
    return {};
}

FrameResult FrameDecoder::frameAt(std::int64_t positionUs, QSize maxSize) {
    if (!m_state) {
        return failure(QStringLiteral("The decoder is not open"));
    }
    State& state = *m_state;
    const std::int64_t targetPts = state.toStreamPts(std::max<std::int64_t>(positionUs, 0));

    if (!state.lastCovers(targetPts)) {
        const bool closeAhead = state.hasLast && targetPts >= state.lastPts &&
                                targetPts - state.lastPts < state.toStreamPts(kForwardDecodeWindowUs) - state.startPts;
        if (!closeAhead) {
            state.seek(targetPts);
        }
        if (!state.decodeUntil(targetPts)) {
            return failure(QStringLiteral("Cannot decode a frame at %1 µs").arg(positionUs));
        }
    }
    return state.convertLast(maxSize);
}

} // namespace clipforge
