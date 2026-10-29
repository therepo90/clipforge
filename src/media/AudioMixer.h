#pragma once

#include "core/Timeline.h"
#include "media/AudioDecoder.h"
#include "media/AudioEffects.h"

#include <map>
#include <memory>
#include <set>
#include <vector>

namespace clipforge {

// Mixes the audio of every clip on the timeline (all tracks are heard, as in the reference editor) into the
// editor's format, interleaved stereo float at AudioDecoder::kSampleRate. Each clip's sound goes through its volume
// line (audio points), noise removal and volume leveling first. Not thread-safe.
class AudioMixer final {
public:
    // Takes a copy of the clips that have audio; later edits need another call.
    void setTimeline(const Timeline& timeline);

    // Fills frames × channels samples of the mix starting at timeline sample firstSample.
    void mix(std::int64_t firstSample, float* out, int frames);

private:
    // The effects of one clip and where its sound was last read: reading anywhere else (a seek) starts them over.
    struct ClipEffects {
        ClipAudio settings;
        VolumeLeveler leveler;
        NoiseRemover noise;
        std::int64_t nextSample = -1;
    };

    AudioDecoder* decoderFor(const Clip& clip);
    ClipEffects& effectsFor(const Clip& clip);
    // Multiplies the clip's samples (starting at its source sample) by its volume line.
    static void applyVolume(const Clip& clip, std::int64_t firstSourceSample, float* samples, int frames);

    std::vector<Clip> m_clips;
    // One decoder per clip: clips cut from the same file play different parts at once.
    std::map<ClipId, std::unique_ptr<AudioDecoder>> m_decoders;
    std::map<ClipId, std::unique_ptr<ClipEffects>> m_effects;
    std::set<ClipId> m_failed;
    std::vector<float> m_scratch;
};

} // namespace clipforge
