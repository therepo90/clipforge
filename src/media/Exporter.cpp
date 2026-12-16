#include "media/Exporter.h"

#include "core/Compositor.h"
#include "media/AudioMixer.h"
#include "media/Ffmpeg.h"
#include "media/FrameDecoder.h"

extern "C" {
#include <libavutil/opt.h>
}

#include <QElapsedTimer>
#include <QFile>
#include <QThread>
#include <QThreadPool>
#include <QtConcurrent/QtConcurrentMap>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <memory>
#include <vector>

namespace clipforge {

namespace {

constexpr int kAudioBitRate = 160'000;
// Frames each worker composes per batch: enough to keep all busy while the next batch decodes.
constexpr int kFramesPerWorker = 2;
// The most one batch of frames may take (source picture, composed canvas, converted frame).
constexpr qint64 kMaxBatchBytes = 512LL * 1024 * 1024;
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
            context->bit_rate = settings.videoBitRate > 0 ? settings.videoBitRate
                                                          : Exporter::automaticVideoBitRate(settings.size, settings.framesPerSecond);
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

ffmpeg::CodecContextPtr openAudioEncoder(bool globalHeader, int bitRate) {
    const AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_AAC);
    if (codec == nullptr) {
        return nullptr;
    }
    ffmpeg::CodecContextPtr context(avcodec_alloc_context3(codec));
    context->sample_fmt = AV_SAMPLE_FMT_FLTP;
    context->sample_rate = AudioDecoder::kSampleRate;
    av_channel_layout_default(&context->ch_layout, AudioDecoder::kChannels);
    context->bit_rate = bitRate > 0 ? bitRate : kAudioBitRate;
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
        return openAudioEncoder(globalHeader, kAudioBitRate);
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

std::int64_t Exporter::automaticVideoBitRate(QSize size, int framesPerSecond) {
    return static_cast<std::int64_t>(kBitsPerPixel * size.width() * size.height() * framesPerSecond);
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
    ffmpeg::CodecContextPtr audio = openAudioEncoder(globalHeader, settings.audioBitRate);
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
    QElapsedTimer total;
    total.start();
    QElapsedTimer stage;

    // Frames are independent once decoded: a pool composes and converts one batch while this thread decodes the next,
    // then this thread encodes the batch in order. Decoding stays on one thread (decoders read forward).
    QThreadPool workers;
    workers.setMaxThreadCount(std::max(2, QThread::idealThreadCount() - 1));
    // Up to three batches are in memory at once (decoding, composing, encoding); large canvases get smaller batches.
    // At 2560×1440 on 20 cores unbounded batches took 3.5 GB and Windows flagged the app as leaking (2026-12-15).
    const qint64 frameBytes = static_cast<qint64>(canvasSize.width()) * canvasSize.height() * 4 * 2 +
                              static_cast<qint64>(settings.size.width()) * settings.size.height() * 3 / 2;
    const int batchSize = static_cast<int>(std::clamp<qint64>(kMaxBatchBytes / std::max<qint64>(frameBytes, 1), 2,
                                                              workers.maxThreadCount() * kFramesPerWorker));
    struct PendingFrame {
        std::int64_t index = 0;
        std::int64_t positionUs = 0;
        QImage source;
        ffmpeg::FramePtr picture;
    };
    const auto decodeBatch = [&](std::int64_t first) {
        std::vector<PendingFrame> batch;
        for (std::int64_t frame = first; frame < std::min<std::int64_t>(first + batchSize, frameCount); ++frame) {
            PendingFrame pending{frame, frame * 1'000'000 / settings.framesPerSecond, {}, ffmpeg::FramePtr(av_frame_alloc())};
            if (const auto shown = timeline.videoClipAt(pending.positionUs)) {
                auto& decoder = decoders[shown->clip.mediaPath];
                if (!decoder) {
                    decoder = std::make_unique<FrameDecoder>();
                    decoder->open(shown->clip.mediaPath);
                }
                if (const FrameResult decoded = decoder->frameAt(shown->sourceUs, canvasSize); decoded.ok()) {
                    pending.source = decoded.frame->image;
                }
            }
            pending.picture->format = video->pix_fmt;
            pending.picture->width = video->width;
            pending.picture->height = video->height;
            av_frame_get_buffer(pending.picture.get(), 0);
            batch.push_back(std::move(pending));
        }
        return batch;
    };
    std::atomic<qint64> composeMs{0};
    std::atomic<qint64> convertMs{0};
    const AVPixelFormat pixelFormat = video->pix_fmt;
    const QSize encodedSize(video->width, video->height);
    const auto composeAndConvert = [&](PendingFrame& pending) {
        QElapsedTimer timer;
        timer.start();
        const QImage canvas = Compositor::fillFrame(
            Compositor::render(canvasSize, pending.source, timeline.calloutsAt(pending.positionUs), pending.positionUs,
                               timeline.background()),
            settings.size, pending.source);
        composeMs += timer.restart();
        // One scaler per worker thread, reused across frames.
        thread_local ffmpeg::ScalerPtr scaler;
        scaler.reset(sws_getCachedContext(scaler.release(), canvas.width(), canvas.height(), AV_PIX_FMT_RGBA, encodedSize.width(),
                                          encodedSize.height(), pixelFormat, SWS_BICUBIC, nullptr, nullptr, nullptr));
        const uint8_t* rows[4] = {canvas.constBits(), nullptr, nullptr, nullptr};
        const int strides[4] = {static_cast<int>(canvas.bytesPerLine()), 0, 0, 0};
        sws_scale(scaler.get(), rows, strides, 0, canvas.height(), pending.picture->data, pending.picture->linesize);
        pending.picture->pts = pending.index;
        convertMs += timer.elapsed();
    };

    // Three stages overlap: while the pool composes batch N+1, this thread encodes batch N and then decodes N+2.
    // Batches live behind unique_ptrs so their frames stay put while the pool works on them.
    using Batch = std::unique_ptr<std::vector<PendingFrame>>;
    stage.start();
    Batch current = std::make_unique<std::vector<PendingFrame>>(decodeBatch(0));
    Batch next = std::make_unique<std::vector<PendingFrame>>(batchSize < frameCount ? decodeBatch(batchSize) : std::vector<PendingFrame>{});
    result.stats.decodeMs += stage.elapsed();
    QFuture<void> composingCurrent = QtConcurrent::map(&workers, *current, composeAndConvert);
    composingCurrent.waitForFinished();
    for (std::int64_t first = 0; first < frameCount && result.error.isEmpty() && !result.cancelled; first += batchSize) {
        QFuture<void> composingNext = QtConcurrent::map(&workers, *next, composeAndConvert);

        stage.start();
        for (PendingFrame& pending : *current) {
            if ((code = muxer.encode(video.get(), videoStream, pending.picture.get())) < 0) {
                result.error = QStringLiteral("Video encoding failed: %1").arg(ffmpeg::Error::describe(code));
                break;
            }
            // Sound up to the end of this picture.
            const std::int64_t audioUntil = AudioDecoder::sampleAt((pending.index + 1) * 1'000'000 / settings.framesPerSecond);
            while (audioSample < audioUntil && result.error.isEmpty()) {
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
                }
            }
            result.stats.frames = static_cast<int>(pending.index + 1);
            if (!result.error.isEmpty()) {
                break;
            }
            if (progress && !progress(static_cast<double>(pending.index + 1) / static_cast<double>(frameCount))) {
                result.cancelled = true;
                break;
            }
        }
        result.stats.encodeMs += stage.restart();

        const std::int64_t after = first + 2 * static_cast<std::int64_t>(batchSize);
        Batch decoded = std::make_unique<std::vector<PendingFrame>>(
            after < frameCount && result.error.isEmpty() && !result.cancelled ? decodeBatch(after) : std::vector<PendingFrame>{});
        result.stats.decodeMs += stage.elapsed();
        composingNext.waitForFinished();
        current = std::move(next);
        next = std::move(decoded);
    }    result.stats.composeMs = composeMs;
    result.stats.convertMs = convertMs;
    if (result.error.isEmpty() && !result.cancelled) {
        muxer.encode(video.get(), videoStream, nullptr);
        muxer.encode(audio.get(), audioStream, nullptr);
        if ((code = av_write_trailer(output.get())) < 0) {
            result.error = QStringLiteral("Cannot finish %1: %2").arg(settings.path, ffmpeg::Error::describe(code));
        }
    }
    result.stats.totalMs = total.elapsed();
    output.reset();
    if (!result.ok()) {
        QFile::remove(settings.path);
    }
    return result;
}

} // namespace clipforge
