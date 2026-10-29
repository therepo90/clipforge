#pragma once

#include "core/Timeline.h"
#include "media/AudioDecoder.h"

#include <map>
#include <memory>
#include <set>
#include <vector>

namespace clipforge {

// Mixes the audio of every clip on the timeline (all tracks are heard, as in the reference editor) into the
// editor's format, interleaved stereo float at AudioDecoder::kSampleRate. Not thread-safe.
class AudioMixer final {
public:
    // Takes a copy of the clips that have audio; later edits need another call.
    void setTimeline(const Timeline& timeline);

    // Fills frames × channels samples of the mix starting at timeline sample firstSample.
    void mix(std::int64_t firstSample, float* out, int frames);

private:
    AudioDecoder* decoderFor(const Clip& clip);

    std::vector<Clip> m_clips;
    // One decoder per clip: clips cut from the same file play different parts at once.
    std::map<ClipId, std::unique_ptr<AudioDecoder>> m_decoders;
    std::set<ClipId> m_failed;
    std::vector<float> m_scratch;
};

} // namespace clipforge
