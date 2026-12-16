#include "media/AudioDecoder.h"

#include "media/Ffmpeg.h"

#include <algorithm>
#include <vector>

namespace clipforge {

namespace {

// Reading further ahead than this from the decoded audio seeks instead of decoding through the gap.
constexpr std::int64_t kForwardDecodeWindowSamples = AudioDecoder::kSampleRate / 2;
// Seeks land this much before the wanted sample: codecs like AAC need the previous frames to rebuild a frame
// exactly (and drop the first one after a flush), so audio right at a seek point is incomplete.
constexpr std::int64_t kSeekPrerollSamples = AudioDecoder::kSampleRate / 10;

} // namespace

struct AudioDecoder::State {
    ffmpeg::FormatContextPtr format;
    ffmpeg::CodecContextPtr codec;
    ffmpeg::PacketPtr packet;
    ffmpeg::FramePtr frame;
    ffmpeg::ResamplerPtr resampler;
    int streamIndex = -1;
    AVRational timeBase{1, 1};
    std::int64_t startPts = 0;

    // Decoded, converted audio: interleaved stereo; bufferStart is the sample index of buffer[0], -1 when
    // the position is not known yet (right after a seek).
    std::vector<float> buffer;
    std::int64_t bufferStart = -1;
    bool ended = false;
    bool drained = false;

    std::int64_t bufferEnd() const { return bufferStart + static_cast<std::int64_t>(buffer.size()) / kChannels; }

    bool resetResampler() {
        AVChannelLayout stereo{};
        av_channel_layout_default(&stereo, kChannels);
        SwrContext* raw = nullptr;
        const int code = swr_alloc_set_opts2(&raw, &stereo, AV_SAMPLE_FMT_FLT, kSampleRate, &codec->ch_layout,
                                             codec->sample_fmt, codec->sample_rate, 0, nullptr);
        resampler.reset(raw);
        return code >= 0 && swr_init(resampler.get()) >= 0;
    }

    void seek(std::int64_t sample) {
        const std::int64_t target = std::max<std::int64_t>(sample - kSeekPrerollSamples, 0);
        const std::int64_t pts = av_rescale_q(microsecondsAt(target), AVRational{1, 1'000'000}, timeBase) + startPts;
        av_seek_frame(format.get(), streamIndex, pts, AVSEEK_FLAG_BACKWARD);
        avcodec_flush_buffers(codec.get());
        resetResampler();
        buffer.clear();
        bufferStart = -1;
        ended = false;
        drained = false;
    }

    void append(const AVFrame* decoded) {
        if (bufferStart < 0) {
            const std::int64_t pts = decoded->best_effort_timestamp == AV_NOPTS_VALUE ? startPts : decoded->best_effort_timestamp;
            bufferStart = sampleAt(av_rescale_q(pts - startPts, timeBase, AVRational{1, 1'000'000}));
        }
        const int capacity = swr_get_out_samples(resampler.get(), decoded->nb_samples);
        if (capacity <= 0) {
            return;
        }
        const std::size_t offset = buffer.size();
        buffer.resize(offset + static_cast<std::size_t>(capacity) * kChannels);
        auto* output = reinterpret_cast<uint8_t*>(buffer.data() + offset);
        const int converted = swr_convert(resampler.get(), &output, capacity,
                                          const_cast<const uint8_t**>(decoded->extended_data), decoded->nb_samples);
        buffer.resize(offset + static_cast<std::size_t>(std::max(converted, 0)) * kChannels);
    }

    // Decodes until the buffer reaches the sample or the stream ends.
    void decodeUntil(std::int64_t sample) {
        while (!ended && (bufferStart < 0 || bufferEnd() < sample)) {
            const int received = avcodec_receive_frame(codec.get(), frame.get());
            if (received == 0) {
                append(frame.get());
                av_frame_unref(frame.get());
                continue;
            }
            if (received != AVERROR(EAGAIN) || drained) {
                ended = true;
                return;
            }
            if (av_read_frame(format.get(), packet.get()) < 0) {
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
};

AudioDecoder::AudioDecoder() = default;
AudioDecoder::~AudioDecoder() = default;

QString AudioDecoder::open(const QString& path) {
    m_state.reset();
    m_path = path;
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
    state->streamIndex = ffmpeg::Streams::findBest(state->format.get(), AVMEDIA_TYPE_AUDIO);
    if (state->streamIndex < 0) {
        return QStringLiteral("%1 has no audio stream").arg(path);
    }
    AVStream* stream = state->format->streams[state->streamIndex];
    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (codec == nullptr) {
        return QStringLiteral("No audio decoder for %1").arg(path);
    }
    state->codec.reset(avcodec_alloc_context3(codec));
    avcodec_parameters_to_context(state->codec.get(), stream->codecpar);
    code = avcodec_open2(state->codec.get(), codec, nullptr);
    if (code < 0) {
        return QStringLiteral("Cannot open the audio decoder for %1: %2").arg(path, ffmpeg::Error::describe(code));
    }
    if (!state->resetResampler()) {
        return QStringLiteral("Cannot convert the audio of %1").arg(path);
    }
    state->timeBase = stream->time_base;
    state->startPts = stream->start_time == AV_NOPTS_VALUE ? 0 : stream->start_time;
    state->packet.reset(av_packet_alloc());
    state->frame.reset(av_frame_alloc());

    m_state = std::move(state);
    return {};
}

int AudioDecoder::read(std::int64_t firstSample, float* out, int frames) {
    std::fill(out, out + static_cast<std::ptrdiff_t>(frames) * kChannels, 0.0f);
    if (!m_state || frames <= 0) {
        return 0;
    }
    State& state = *m_state;
    const std::int64_t first = std::max<std::int64_t>(firstSample, 0);
    const std::int64_t last = first + frames;

    const bool known = state.bufferStart >= 0;
    if (known && (first < state.bufferStart || first > state.bufferEnd() + kForwardDecodeWindowSamples)) {
        state.seek(first);
    } else if (!known && !state.ended && state.buffer.empty() && first > kForwardDecodeWindowSamples) {
        state.seek(first);
    }
    state.decodeUntil(last);
    if (state.bufferStart < 0) {
        return 0;
    }

    const std::int64_t from = std::max(first, state.bufferStart);
    const std::int64_t to = std::min(last, state.bufferEnd());
    if (to > from) {
        std::copy_n(state.buffer.begin() + (from - state.bufferStart) * kChannels, (to - from) * kChannels,
                    out + (from - first) * kChannels);
    }
    // What lies before this read will not be asked for again unless the playhead jumps back (which seeks).
    if (from > state.bufferStart) {
        const std::int64_t drop = std::min(from, state.bufferEnd()) - state.bufferStart;
        state.buffer.erase(state.buffer.begin(), state.buffer.begin() + drop * kChannels);
        state.bufferStart += drop;
    }
    return static_cast<int>(std::max<std::int64_t>(to - from, 0));
}

} // namespace clipforge
