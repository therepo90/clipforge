#include "media/Exporter.h"

#include "core/Compositor.h"
#include "media/AudioMixer.h"
#include "media/Ffmpeg.h"
#include "media/FrameDecoder.h"

extern "C" {
#include <libavutil/opt.h>
}

#include <QFile>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <vector>

namespace clipforge {

namespace {

constexpr int kAudioBitRate = 160'000;
// Bits per pixel per frame for the video bit rate; about 7.5 Mbit/s for 1080×1920 at 30 fps.
constexpr double kBitsPerPixel = 0.12;

struct OutputCloser {
    void operator()(AVFormatContext* context) const {
        if (context->pb != nullptr) {
            avio_closep(&context->pb);
        }
        avformat_free_context(context);
    }
};
using OutputPtr = std::unique_ptr<AVFormatContext, OutputCloser>;

class Muxer final {
public:
    Muxer(AVFormatContext* output) : m_output(output), m_packet(av_packet_alloc()) {}

    // Sends a frame (nullptr flushes) and writes the packets that come out. Returns an FFmpeg error code.
    int encode(AVCodecContext* codec, AVStream* stream, const AVFrame* frame) {
        int code = avcodec_send_frame(codec, frame);
        if (code < 0) {
            return code;
        }
        while ((code = avcodec_receive_packet(codec, m_packet.get())) >= 0) {
            av_packet_rescale_ts(m_packet.get(), codec->time_base, stream->time_base);
            m_packet->stream_index = stream->index;
            code = av_interleaved_write_frame(m_output, m_packet.get());
            if (code < 0) {
                return code;
            }
        }
        return code == AVERROR(EAGAIN) || code == AVERROR_EOF ? 0 : code;
    }

private:
    AVFormatContext* m_output;
    ffmpeg::PacketPtr m_packet;
};

ffmpeg::CodecContextPtr openVideoEncoder(const ExportSettings& settings, bool globalHeader, QString& chosen) {
    for (const QString& name : settings.videoEncoders) {
        const AVCodec* codec = avcodec_find_encoder_by_name(name.toUtf8().constData());
        if (codec == nullptr) {
            continue;
        }
        // Hardware encoders want NV12, the software ones planar YUV; try both.
        for (const AVPixelFormat format : {AV_PIX_FMT_YUV420P, AV_PIX_FMT_NV12}) {
            ffmpeg::CodecContextPtr context(avcodec_alloc_context3(codec));
            context->width = settings.size.width();
            context->height = settings.size.height();
            context->time_base = AVRational{1, settings.framesPerSecond};
            context->framerate = AVRational{settings.framesPerSecond, 1};
            context->gop_size = settings.framesPerSecond * 2;
            context->pix_fmt = format;
            context->bit_rate = settings.videoBitRate > 0
                                    ? settings.videoBitRate
                                    : static_cast<int64_t>(kBitsPerPixel * settings.size.width() * settings.size.height() *
                                                           settings.framesPerSecond);
            if (globalHeader) {
                context->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
            }
            if (avcodec_open2(context.get(), codec, nullptr) >= 0) {
                chosen = name;
                return context;
            }
        }
    }
    return nullptr;
}

ffmpeg::CodecContextPtr openAudioEncoder(bool globalHeader) {
    const AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_AAC);
    if (codec == nullptr) {
        return nullptr;
    }
    ffmpeg::CodecContextPtr context(avcodec_alloc_context3(codec));
    context->sample_fmt = AV_SAMPLE_FMT_FLTP;
    context->sample_rate = AudioDecoder::kSampleRate;
    av_channel_layout_default(&context->ch_layout, AudioDecoder::kChannels);
    context->bit_rate = kAudioBitRate;
    context->time_base = AVRational{1, AudioDecoder::kSampleRate};
    if (globalHeader) {
        context->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }
    return avcodec_open2(context.get(), codec, nullptr) >= 0 ? std::move(context) : nullptr;
}

ExportResult failure(const QString& message) { return ExportResult{message, {}, false}; }

// An encoder for the audio-only export: 16-bit PCM for WAV, AAC otherwise.
ffmpeg::CodecContextPtr openExportAudioEncoder(bool wav, bool globalHeader) {
    if (!wav) {
        return openAudioEncoder(globalHeader);
    }
    const AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_PCM_S16LE);
    if (codec == nullptr) {
        return nullptr;
    }
    ffmpeg::CodecContextPtr context(avcodec_alloc_context3(codec));
    context->sample_fmt = AV_SAMPLE_FMT_S16;
    context->sample_rate = AudioDecoder::kSampleRate;
    av_channel_layout_default(&context->ch_layout, AudioDecoder::kChannels);
    context->time_base = AVRational{1, AudioDecoder::kSampleRate};
    return avcodec_open2(context.get(), codec, nullptr) >= 0 ? std::move(context) : nullptr;
}

} // namespace

ExportResult Exporter::exportAudio(const Timeline& timeline, const QString& path, const Progress& progress) {
    const std::int64_t durationUs = timeline.durationUs();
    if (durationUs <= 0) {
        return failure(QStringLiteral("The timeline is empty"));
    }
    const bool wav = path.endsWith(QStringLiteral(".wav"), Qt::CaseInsensitive);
    const QByteArray utf8Path = path.toUtf8();
    AVFormatContext* raw = nullptr;
    if (avformat_alloc_output_context2(&raw, nullptr, wav ? "wav" : "ipod", utf8Path.constData()) < 0) {
        return failure(QStringLiteral("Cannot create %1").arg(path));
    }
    OutputPtr output(raw);
    ffmpeg::CodecContextPtr audio = openExportAudioEncoder(wav, (output->oformat->flags & AVFMT_GLOBALHEADER) != 0);
    if (!audio) {
        return failure(QStringLiteral("The audio encoder could not be opened"));
    }
    AVStream* stream = avformat_new_stream(output.get(), nullptr);
    avcodec_parameters_from_context(stream->codecpar, audio.get());
    stream->time_base = audio->time_base;
    int code = avio_open(&output->pb, utf8Path.constData(), AVIO_FLAG_WRITE);
    if (code < 0 || (code = avformat_write_header(output.get(), nullptr)) < 0) {
        return failure(QStringLiteral("Cannot write %1: %2").arg(path, ffmpeg::Error::describe(code)));
    }

    // PCM takes any frame size; AAC wants its own.
    const int frameSize = audio->frame_size > 0 ? audio->frame_size : 1024;
    ffmpeg::FramePtr sound(av_frame_alloc());
    sound->format = audio->sample_fmt;
    sound->nb_samples = frameSize;
    sound->sample_rate = AudioDecoder::kSampleRate;
    av_channel_layout_default(&sound->ch_layout, AudioDecoder::kChannels);
    av_frame_get_buffer(sound.get(), 0);
    std::vector<float> interleaved(static_cast<std::size_t>(frameSize) * AudioDecoder::kChannels);

    AudioMixer mixer;
    mixer.setTimeline(timeline);
    Muxer muxer(output.get());
    const std::int64_t totalSamples = AudioDecoder::sampleAt(durationUs);
    ExportResult result;
    result.audioEncoder = QString::fromUtf8(audio->codec->name);
    for (std::int64_t sample = 0; sample < totalSamples; sample += frameSize) {
        mixer.mix(sample, interleaved.data(), frameSize);
        av_frame_make_writable(sound.get());
        if (wav) {
            auto* pcm = reinterpret_cast<int16_t*>(sound->data[0]);
            for (std::size_t i = 0; i < interleaved.size(); ++i) {
                pcm[i] = static_cast<int16_t>(std::lround(std::clamp(interleaved[i], -1.0f, 1.0f) * 32767.0f));
            }
        } else {
            auto* left = reinterpret_cast<float*>(sound->data[0]);
            auto* right = reinterpret_cast<float*>(sound->data[1]);
            for (int i = 0; i < frameSize; ++i) {
                left[i] = interleaved[static_cast<std::size_t>(i) * 2];
                right[i] = interleaved[static_cast<std::size_t>(i) * 2 + 1];
            }
        }
        sound->pts = sample;
        if ((code = muxer.encode(audio.get(), stream, sound.get())) < 0) {
            result.error = QStringLiteral("Audio encoding failed: %1").arg(ffmpeg::Error::describe(code));
            break;
        }
        if (progress && !progress(static_cast<double>(sample + frameSize) / static_cast<double>(totalSamples))) {
            result.cancelled = true;
            break;
        }
    }
    if (result.error.isEmpty() && !result.cancelled) {
        muxer.encode(audio.get(), stream, nullptr);
        if ((code = av_write_trailer(output.get())) < 0) {
            result.error = QStringLiteral("Cannot finish %1: %2").arg(path, ffmpeg::Error::describe(code));
        }
    }
    output.reset();
    if (!result.ok()) {
        QFile::remove(path);
    }
    return result;
}

QSize Exporter::outputSize(QSize canvas, int maxShorterSide) {
    const int shorter = std::min(canvas.width(), canvas.height());
    const double scale = shorter > maxShorterSide ? static_cast<double>(maxShorterSide) / shorter : 1.0;
    const auto even = [](double value) { return std::max(2, static_cast<int>(std::lround(value / 2)) * 2); };
    return {even(canvas.width() * scale), even(canvas.height() * scale)};
}

ExportResult Exporter::run(const Timeline& timeline, const ExportSettings& settings, const Progress& progress) {
    const std::int64_t durationUs = timeline.durationUs();
    if (durationUs <= 0) {
        return failure(QStringLiteral("The timeline is empty"));
    }
    if (settings.size.isEmpty()) {
        return failure(QStringLiteral("No output size"));
    }

    const QByteArray path = settings.path.toUtf8();
    AVFormatContext* raw = nullptr;
    if (avformat_alloc_output_context2(&raw, nullptr, "mp4", path.constData()) < 0) {
        return failure(QStringLiteral("Cannot create %1").arg(settings.path));
    }
    OutputPtr output(raw);
    const bool globalHeader = (output->oformat->flags & AVFMT_GLOBALHEADER) != 0;

    QString encoderName;
    ffmpeg::CodecContextPtr video = openVideoEncoder(settings, globalHeader, encoderName);
    if (!video) {
        return failure(QStringLiteral("No H.264 or MPEG-4 encoder could be opened"));
    }
    ffmpeg::CodecContextPtr audio = openAudioEncoder(globalHeader);
    if (!audio) {
        return failure(QStringLiteral("The AAC encoder could not be opened"));
    }
    AVStream* videoStream = avformat_new_stream(output.get(), nullptr);
    AVStream* audioStream = avformat_new_stream(output.get(), nullptr);
    avcodec_parameters_from_context(videoStream->codecpar, video.get());
    avcodec_parameters_from_context(audioStream->codecpar, audio.get());
    videoStream->time_base = video->time_base;
    audioStream->time_base = audio->time_base;

    int code = avio_open(&output->pb, path.constData(), AVIO_FLAG_WRITE);
    if (code < 0) {
        return failure(QStringLiteral("Cannot write %1: %2").arg(settings.path, ffmpeg::Error::describe(code)));
    }
    AVDictionary* options = nullptr;
    // The index goes to the front so players can start before the whole file has loaded.
    av_dict_set(&options, "movflags", "+faststart", 0);
    code = avformat_write_header(output.get(), &options);
    av_dict_free(&options);
    if (code < 0) {
        return failure(QStringLiteral("Cannot write %1: %2").arg(settings.path, ffmpeg::Error::describe(code)));
    }

    ffmpeg::FramePtr picture(av_frame_alloc());
    picture->format = video->pix_fmt;
    picture->width = video->width;
    picture->height = video->height;
    av_frame_get_buffer(picture.get(), 0);
    ffmpeg::ScalerPtr scaler(sws_getContext(settings.size.width(), settings.size.height(), AV_PIX_FMT_RGBA,
                                            video->width, video->height, video->pix_fmt, SWS_BICUBIC, nullptr, nullptr,
                                            nullptr));

    const int audioFrameSize = audio->frame_size > 0 ? audio->frame_size : 1024;
    ffmpeg::FramePtr sound(av_frame_alloc());
    sound->format = AV_SAMPLE_FMT_FLTP;
    sound->nb_samples = audioFrameSize;
    sound->sample_rate = AudioDecoder::kSampleRate;
    av_channel_layout_default(&sound->ch_layout, AudioDecoder::kChannels);
    av_frame_get_buffer(sound.get(), 0);
    std::vector<float> interleaved(static_cast<std::size_t>(audioFrameSize) * AudioDecoder::kChannels);

    AudioMixer mixer;
    mixer.setTimeline(timeline);
    std::map<QString, std::unique_ptr<FrameDecoder>> decoders;
    Muxer muxer(output.get());

    const auto frameCount = static_cast<std::int64_t>(
        std::ceil(static_cast<double>(durationUs) * settings.framesPerSecond / 1'000'000.0));
    std::int64_t audioSample = 0;
    ExportResult result{{}, encoderName, false};
    const QSize canvasSize = settings.canvasSize.isEmpty() ? settings.size : settings.canvasSize;

    for (std::int64_t frame = 0; frame < frameCount && result.error.isEmpty(); ++frame) {
        const std::int64_t positionUs = frame * 1'000'000 / settings.framesPerSecond;

        QImage source;
        if (const auto shown = timeline.videoClipAt(positionUs)) {
            auto& decoder = decoders[shown->clip.mediaPath];
            if (!decoder) {
                decoder = std::make_unique<FrameDecoder>();
                decoder->open(shown->clip.mediaPath);
            }
            if (const FrameResult decoded = decoder->frameAt(shown->sourceUs, canvasSize); decoded.ok()) {
                source = decoded.frame->image;
            }
        }
        const QImage canvas = Compositor::fillFrame(
            Compositor::render(canvasSize, source, timeline.calloutsAt(positionUs), positionUs), settings.size, source);

        av_frame_make_writable(picture.get());
        const uint8_t* rows[4] = {canvas.constBits(), nullptr, nullptr, nullptr};
        const int strides[4] = {static_cast<int>(canvas.bytesPerLine()), 0, 0, 0};
        sws_scale(scaler.get(), rows, strides, 0, canvas.height(), picture->data, picture->linesize);
        picture->pts = frame;
        if ((code = muxer.encode(video.get(), videoStream, picture.get())) < 0) {
            result.error = QStringLiteral("Video encoding failed: %1").arg(ffmpeg::Error::describe(code));
            break;
        }

        // Sound up to the end of this picture.
        const std::int64_t audioUntil = AudioDecoder::sampleAt((frame + 1) * 1'000'000 / settings.framesPerSecond);
        while (audioSample < audioUntil) {
            mixer.mix(audioSample, interleaved.data(), audioFrameSize);
            av_frame_make_writable(sound.get());
            auto* left = reinterpret_cast<float*>(sound->data[0]);
            auto* right = reinterpret_cast<float*>(sound->data[1]);
            for (int i = 0; i < audioFrameSize; ++i) {
                left[i] = interleaved[static_cast<std::size_t>(i) * 2];
                right[i] = interleaved[static_cast<std::size_t>(i) * 2 + 1];
            }
            sound->pts = audioSample;
            audioSample += audioFrameSize;
            if ((code = muxer.encode(audio.get(), audioStream, sound.get())) < 0) {
                result.error = QStringLiteral("Audio encoding failed: %1").arg(ffmpeg::Error::describe(code));
                break;
            }
        }

        if (progress && !progress(static_cast<double>(frame + 1) / static_cast<double>(frameCount))) {
            result.cancelled = true;
            break;
        }
    }

    if (result.error.isEmpty() && !result.cancelled) {
        muxer.encode(video.get(), videoStream, nullptr);
        muxer.encode(audio.get(), audioStream, nullptr);
        if ((code = av_write_trailer(output.get())) < 0) {
            result.error = QStringLiteral("Cannot finish %1: %2").arg(settings.path, ffmpeg::Error::describe(code));
        }
    }
    output.reset();
    if (!result.ok()) {
        QFile::remove(settings.path);
    }
    return result;
}

} // namespace clipforge
