#pragma once

// Internal to src/media: RAII owners, error text and stream lookup for FFmpeg objects.
// Only .cpp files in src/media include this, so FFmpeg headers stay out of the rest of the code (ADR 0002).

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

#include <QString>

#include <memory>

namespace clipforge::ffmpeg {

struct FormatContextDeleter {
    void operator()(AVFormatContext* context) const { avformat_close_input(&context); }
};
struct CodecContextDeleter {
    void operator()(AVCodecContext* context) const { avcodec_free_context(&context); }
};
struct PacketDeleter {
    void operator()(AVPacket* packet) const { av_packet_free(&packet); }
};
struct FrameDeleter {
    void operator()(AVFrame* frame) const { av_frame_free(&frame); }
};
struct ScalerDeleter {
    void operator()(SwsContext* context) const { sws_freeContext(context); }
};

using FormatContextPtr = std::unique_ptr<AVFormatContext, FormatContextDeleter>;
using CodecContextPtr = std::unique_ptr<AVCodecContext, CodecContextDeleter>;
using PacketPtr = std::unique_ptr<AVPacket, PacketDeleter>;
using FramePtr = std::unique_ptr<AVFrame, FrameDeleter>;
using ScalerPtr = std::unique_ptr<SwsContext, ScalerDeleter>;

struct ResamplerDeleter {
    void operator()(SwrContext* context) const { swr_free(&context); }
};
using ResamplerPtr = std::unique_ptr<SwrContext, ResamplerDeleter>;

class Error final {
public:
    static QString describe(int code) {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {};
        av_strerror(code, buffer, sizeof buffer);
        return QString::fromUtf8(buffer);
    }
};

class Streams final {
public:
    // Index of the best stream of the type, or -1. Cover art in audio files shows up as a one-frame
    // video stream; it is not video.
    static int findBest(AVFormatContext* context, AVMediaType type) {
        const int index = av_find_best_stream(context, type, -1, -1, nullptr, 0);
        if (index < 0 || (context->streams[index]->disposition & AV_DISPOSITION_ATTACHED_PIC) != 0) {
            return -1;
        }
        return index;
    }

    // Whether the file is a single picture (JPEG, PNG, BMP...): opened by the image2 demuxer or one of the
    // *_pipe image demuxers. Animated formats (GIF, animated WebP) have their own demuxers and are video.
    // image2 gives a picture the duration of one frame and, once seeked, reads nothing more.
    static bool isStill(const AVFormatContext* context) {
        const QLatin1StringView demuxer(context->iformat->name);
        return demuxer == QLatin1StringView("image2") || demuxer.endsWith(QLatin1StringView("_pipe"));
    }
};

} // namespace clipforge::ffmpeg
