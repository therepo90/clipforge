#pragma once

#include <QString>

#include <cstdint>
#include <memory>

namespace clipforge {

// Decodes the audio of one media file into the editor's mixing format: interleaved stereo float at 48 kHz.
// Reading on from where the last read stopped continues decoding; jumping elsewhere seeks.
// Not thread-safe; use from one thread.
class AudioDecoder final {
public:
    static constexpr int kSampleRate = 48'000;
    static constexpr int kChannels = 2;

    AudioDecoder();
    ~AudioDecoder();
    AudioDecoder(const AudioDecoder&) = delete;
    AudioDecoder& operator=(const AudioDecoder&) = delete;

    // Returns an error message, empty on success.
    QString open(const QString& path);
    // The file last opened.
    const QString& path() const { return m_path; }

    // Fills frames × kChannels samples starting at sample firstSample of the media (sample = one frame at
    // kSampleRate; positions are counted in samples so consecutive reads join without rounding gaps). Where the
    // media has no audio (before its start, after its end) the samples are silence. Returns how many frames came
    // from the media.
    int read(std::int64_t firstSample, float* out, int frames);

    static std::int64_t sampleAt(std::int64_t microseconds) {
        return microseconds * kSampleRate / 1'000'000;
    }
    static std::int64_t microsecondsAt(std::int64_t sample) { return sample * 1'000'000 / kSampleRate; }

private:
    struct State;
    // FFmpeg types stay out of this header (ADR 0002).
    std::unique_ptr<State> m_state;
    QString m_path;
};

} // namespace clipforge
