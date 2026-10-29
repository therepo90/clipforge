#pragma once

#include "media/AudioMixer.h"

#include <QObject>

#include <memory>

class QAudioSink;

namespace clipforge {

// Plays the timeline's mixed audio on the default output device. The device's progress is the playback
// clock while it plays, so the picture follows what is heard.
class AudioOutput final : public QObject {
    Q_OBJECT

public:
    explicit AudioOutput(QObject* parent = nullptr);
    ~AudioOutput() override;

    // Starts from positionUs; false when there is no usable output device (playback then runs silent).
    bool start(const Timeline& timeline, std::int64_t positionUs);
    void stop();
    bool isActive() const;
    // Time heard since start(): what the device has played, not what was handed to it.
    std::int64_t playedUs() const;

private:
    class MixerDevice;

    AudioMixer m_mixer;
    std::unique_ptr<MixerDevice> m_device;
    std::unique_ptr<QAudioSink> m_sink;
};

} // namespace clipforge
