#include "media/AudioOutput.h"

#include <QAudioFormat>
#include <QAudioSink>
#include <QIODevice>
#include <QMediaDevices>

#include <algorithm>
#include <limits>

namespace clipforge {

namespace {

constexpr int kBytesPerFrame = AudioDecoder::kChannels * static_cast<int>(sizeof(float));
// Small enough that the picture and sound start together, large enough not to crackle when the UI is busy.
constexpr int kBufferMs = 100;

} // namespace

// Hands the sink the mix, block by block, as it asks for it (pull mode).
class AudioOutput::MixerDevice final : public QIODevice {
public:
    MixerDevice(AudioMixer& mixer, std::int64_t firstSample) : m_mixer(mixer), m_nextSample(firstSample) {}

    bool isSequential() const override { return true; }
    // An endless stream: silence once the timeline ends.
    qint64 bytesAvailable() const override { return std::numeric_limits<int>::max(); }

protected:
    qint64 readData(char* data, qint64 maxSize) override {
        const int frames = static_cast<int>(maxSize / kBytesPerFrame);
        m_mixer.mix(m_nextSample, reinterpret_cast<float*>(data), frames);
        m_nextSample += frames;
        return static_cast<qint64>(frames) * kBytesPerFrame;
    }

    qint64 writeData(const char*, qint64) override { return -1; }

private:
    AudioMixer& m_mixer;
    std::int64_t m_nextSample;
};

AudioOutput::AudioOutput(QObject* parent) : QObject(parent) {}

AudioOutput::~AudioOutput() { stop(); }

bool AudioOutput::start(const Timeline& timeline, std::int64_t positionUs) {
    stop();
    QAudioFormat format;
    format.setSampleRate(AudioDecoder::kSampleRate);
    format.setChannelCount(AudioDecoder::kChannels);
    format.setSampleFormat(QAudioFormat::Float);
    const QAudioDevice device = QMediaDevices::defaultAudioOutput();
    if (device.isNull() || !device.isFormatSupported(format)) {
        return false;
    }

    m_mixer.setTimeline(timeline);
    m_device = std::make_unique<MixerDevice>(m_mixer, AudioDecoder::sampleAt(positionUs));
    m_device->open(QIODevice::ReadOnly);
    m_sink = std::make_unique<QAudioSink>(device, format);
    m_sink->setBufferSize(AudioDecoder::kSampleRate * kBytesPerFrame * kBufferMs / 1000);
    m_sink->start(m_device.get());
    return m_sink->error() == QAudio::NoError;
}

void AudioOutput::stop() {
    if (m_sink) {
        m_sink->stop();
        m_sink.reset();
    }
    m_device.reset();
}

bool AudioOutput::isActive() const { return m_sink != nullptr; }

std::int64_t AudioOutput::playedUs() const {
    if (!m_sink) {
        return 0;
    }
    const qint64 queuedBytes = m_sink->bufferSize() - m_sink->bytesFree();
    const std::int64_t queuedUs = AudioDecoder::microsecondsAt(queuedBytes / kBytesPerFrame);
    return std::max<std::int64_t>(m_sink->processedUSecs() - queuedUs, 0);
}

} // namespace clipforge
