#include "media/MediaProbe.h"

#include "media/Ffmpeg.h"

namespace clipforge {

namespace {

ProbeResult failure(const QString& message) { return ProbeResult{std::nullopt, message}; }

} // namespace

MediaType MediaProbe::typeOf(const MediaInfo& media) {
    if (!media.video) {
        return MediaType::Audio;
    }
    return media.durationUs > 0 ? MediaType::Video : MediaType::Image;
}

ProbeResult MediaProbe::probe(const QString& path) const {
    AVFormatContext* raw = nullptr;
    // FFmpeg takes UTF-8 paths on every platform, including Windows.
    const QByteArray utf8Path = path.toUtf8();
    int code = avformat_open_input(&raw, utf8Path.constData(), nullptr, nullptr);
    if (code < 0) {
        return failure(QStringLiteral("Cannot open %1: %2").arg(path, ffmpeg::Error::describe(code)));
    }
    const ffmpeg::FormatContextPtr context(raw);

    code = avformat_find_stream_info(context.get(), nullptr);
    if (code < 0) {
        return failure(QStringLiteral("Cannot read streams of %1: %2").arg(path, ffmpeg::Error::describe(code)));
    }

    MediaInfo info;
    info.path = path;
    // AVFormatContext::duration is in AV_TIME_BASE units, which are microseconds.
    info.durationUs = context->duration == AV_NOPTS_VALUE ? 0 : context->duration;

    if (const int index = ffmpeg::Streams::findBest(context.get(), AVMEDIA_TYPE_VIDEO); index >= 0) {
        AVStream* stream = context->streams[index];
        const AVCodecParameters* parameters = stream->codecpar;
        info.video = VideoStreamInfo{
            parameters->width,
            parameters->height,
            av_q2d(av_guess_frame_rate(context.get(), stream, nullptr)),
            QString::fromUtf8(avcodec_get_name(parameters->codec_id)),
        };
    }

    if (const int index = ffmpeg::Streams::findBest(context.get(), AVMEDIA_TYPE_AUDIO); index >= 0) {
        const AVCodecParameters* parameters = context->streams[index]->codecpar;
        info.audio = AudioStreamInfo{
            parameters->sample_rate,
            parameters->ch_layout.nb_channels,
            QString::fromUtf8(avcodec_get_name(parameters->codec_id)),
        };
    }

    if (!info.video && !info.audio) {
        return failure(QStringLiteral("%1 has no audio or video stream").arg(path));
    }
    // A picture is a still with no length of its own, however it was opened (image2 gives a JPEG one frame's 0.04 s).
    if (!info.audio && ffmpeg::Streams::isStill(context.get())) {
        info.durationUs = 0;
    }
    return ProbeResult{info, {}};
}

} // namespace clipforge
