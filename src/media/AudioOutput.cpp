#include "media/AudioOutput.h"

#include "media/AudioMixer.h"

#include <QAudioFormat>
#include <QAudioSink>
#include <QIODevice>
#include <QMediaDevices>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <functional>
#include <limits>
#include <memory>

namespace clipforge {

namespace {

constexpr int kBytesPerFrame = AudioDecoder::kChannels * static_cast<int>(sizeof(float));
// Small enough that the picture and sound start together, large enough not to crackle when the system is busy.
constexpr int kBufferMs = 100;
// How often the audio thread reads the device's position for the clock.
constexpr int kClockPollMs = 5;
// How long closing waits for the audio thread; a hung audio service must not keep the app from quitting.
constexpr int kShutdownWaitMs = 2000;

enum class DeviceState : int { Starting, Playing, Failed };

} // namespace

// What the audio thread tells the UI thread.
struct AudioOutput::Clock {
    std::atomic<quint64> generation{0};
    std::atomic<int> state{static_cast<int>(DeviceState::Starting)};
    std::atomic<std::int64_t> playedUs{0};
};

// Hands the sink the mix, block by block, as it asks for it (pull mode). Runs on the audio thread.
class MixerDevice final : public QIODevice {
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

// Lives on the audio thread; owns the mixer, the device and the sink.
class AudioOutput::Worker final : public QObject {
public:
    explicit Worker(std::shared_ptr<Clock> clock) : m_clock(std::move(clock)) {}

    void start(quint64 generation, const Timeline& timeline, std::int64_t positionUs) {
        stop();
        if (generation != m_clock->generation.load()) {
            return; // A newer start or a stop came in meanwhile.
        }
        QAudioFormat format;
        format.setSampleRate(AudioDecoder::kSampleRate);
        format.setChannelCount(AudioDecoder::kChannels);
        format.setSampleFormat(QAudioFormat::Float);
        const QAudioDevice device = QMediaDevices::defaultAudioOutput();
        if (device.isNull() || !device.isFormatSupported(format)) {
            fail(generation, device.isNull() ? QStringLiteral("no audio output device")
                                             : QStringLiteral("%1 does not take 48 kHz stereo float").arg(device.description()));
            return;
        }
        m_mixer.setTimeline(timeline);
        m_device = std::make_unique<MixerDevice>(m_mixer, AudioDecoder::sampleAt(positionUs));
        m_device->open(QIODevice::ReadOnly);
        m_sink = std::make_unique<QAudioSink>(device, format);
        m_sink->setBufferSize(AudioDecoder::kSampleRate * kBytesPerFrame * kBufferMs / 1000);
        QObject::connect(m_sink.get(), &QAudioSink::stateChanged, this, [this, generation](QAudio::State state) {
            if (m_sink && state == QAudio::StoppedState && m_sink->error() != QAudio::NoError) {
                fail(generation, QStringLiteral("audio device error %1 while playing").arg(static_cast<int>(m_sink->error())));
            }
        });
        m_sink->start(m_device.get());
        if (m_sink->error() != QAudio::NoError) {
            fail(generation, QStringLiteral("cannot start %1 (error %2)").arg(device.description()).arg(static_cast<int>(m_sink->error())));
            stop();
            return;
        }
        qInfo("audio: playing on %s from %lld us", qPrintable(device.description()), static_cast<long long>(positionUs));
        m_generation = generation;
        if (!m_poll) {
            m_poll = new QTimer(this);
            m_poll->setInterval(kClockPollMs);
            QObject::connect(m_poll, &QTimer::timeout, this, [this] { publishClock(); });
        }
        m_poll->start();
        publishClock();
    }

    void stop() {
        if (m_poll) {
            m_poll->stop();
        }
        if (m_sink) {
            m_sink->stop();
            m_sink.reset();
        }
        m_device.reset();
    }

    std::function<void(const QString&)> onFailed;

private:
    void publishClock() {
        if (!m_sink || m_generation != m_clock->generation.load()) {
            return;
        }
        const qint64 queuedBytes = m_sink->bufferSize() - m_sink->bytesFree();
        const std::int64_t queuedUs = AudioDecoder::microsecondsAt(queuedBytes / kBytesPerFrame);
        m_clock->playedUs = std::max<std::int64_t>(m_sink->processedUSecs() - queuedUs, 0);
        if (m_clock->state.load() == static_cast<int>(DeviceState::Starting)) {
            m_clock->state = static_cast<int>(DeviceState::Playing);
        }
    }

    void fail(quint64 generation, const QString& reason) {
        qWarning("audio: %s; playing without sound", qPrintable(reason));
        if (generation == m_clock->generation.load()) {
            m_clock->state = static_cast<int>(DeviceState::Failed);
            if (onFailed) {
                onFailed(reason);
            }
        }
    }

    std::shared_ptr<Clock> m_clock;
    AudioMixer m_mixer;
    std::unique_ptr<MixerDevice> m_device;
    std::unique_ptr<QAudioSink> m_sink;
    QTimer* m_poll = nullptr;
    quint64 m_generation = 0;
};

AudioOutput::AudioOutput(QObject* parent) : QObject(parent), m_clock(std::make_shared<Clock>()), m_thread(new QThread) {
    m_thread->setObjectName(QStringLiteral("sillyclipforge-audio"));
    m_worker = new Worker(m_clock);
    m_worker->moveToThread(m_thread);
    m_worker->onFailed = [this](const QString& reason) {
        QMetaObject::invokeMethod(this, [this, reason] { emit failed(reason); }, Qt::QueuedConnection);
    };
    m_thread->start();
}

AudioOutput::~AudioOutput() {
    stop();
    m_worker->onFailed = nullptr;
    Worker* worker = m_worker;
    QMetaObject::invokeMethod(worker, [worker] { worker->stop(); });
    m_thread->quit();
    if (m_thread->wait(kShutdownWaitMs)) {
        delete m_worker;
        delete m_thread;
    } else {
        // The audio service does not answer: leave the thread to the OS rather than hang the app on exit.
        qWarning("audio: the audio thread did not stop within %d ms; leaving it", kShutdownWaitMs);
    }
}

void AudioOutput::start(const Timeline& timeline, std::int64_t positionUs) {
    Clock& clock = *m_clock;
    const quint64 generation = ++m_generation;
    clock.generation = generation;
    clock.state = static_cast<int>(DeviceState::Starting);
    clock.playedUs = 0;
    m_active = true;
    m_wallClock.start();
    Worker* worker = m_worker;
    QMetaObject::invokeMethod(worker, [worker, generation, timeline, positionUs] { worker->start(generation, timeline, positionUs); },
                              Qt::QueuedConnection);
}

void AudioOutput::stop() {
    if (!m_active) {
        return;
    }
    m_active = false;
    // A new generation makes any start still queued a no-op.
    m_clock->generation = ++m_generation;
    Worker* worker = m_worker;
    QMetaObject::invokeMethod(worker, [worker] { worker->stop(); }, Qt::QueuedConnection);
}

std::int64_t AudioOutput::playedUs() const {
    if (!m_active) {
        return 0;
    }
    const Clock& clock = *m_clock;
    const auto state = static_cast<DeviceState>(clock.state.load());
    const std::int64_t wallUs = m_wallClock.nsecsElapsed() / 1000;
    if (state == DeviceState::Playing) {
        return clock.playedUs.load();
    }
    if (state == DeviceState::Failed || m_wallClock.elapsed() > kStartTimeoutMs) {
        return wallUs;
    }
    return 0;
}

} // namespace clipforge
