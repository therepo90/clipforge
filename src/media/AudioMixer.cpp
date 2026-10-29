#include "media/AudioMixer.h"

#include <algorithm>

namespace clipforge {

void AudioMixer::setTimeline(const Timeline& timeline) {
    m_clips.clear();
    for (const ClipId id : timeline.clipIds()) {
        const Clip* clip = timeline.clip(id);
        // Disabled tracks are not heard.
        if (clip->hasAudio && timeline.track(timeline.trackOf(id)).enabled) {
            m_clips.push_back(*clip);
        }
    }
    // Keep decoders of clips that are still there, so a restart continues without reopening files.
    for (auto it = m_decoders.begin(); it != m_decoders.end();) {
        const bool kept = std::any_of(m_clips.begin(), m_clips.end(), [&](const Clip& c) { return c.id == it->first; });
        it = kept ? std::next(it) : m_decoders.erase(it);
    }
}

void AudioMixer::mix(std::int64_t firstSample, float* out, int frames) {
    constexpr int channels = AudioDecoder::kChannels;
    std::fill(out, out + static_cast<std::ptrdiff_t>(frames) * channels, 0.0f);
    const std::int64_t lastSample = firstSample + frames;

    for (const Clip& clip : m_clips) {
        const std::int64_t clipStart = AudioDecoder::sampleAt(clip.startUs);
        const std::int64_t clipEnd = AudioDecoder::sampleAt(clip.endUs());
        const std::int64_t from = std::max(firstSample, clipStart);
        const std::int64_t to = std::min(lastSample, clipEnd);
        if (to <= from) {
            continue;
        }
        AudioDecoder* decoder = decoderFor(clip);
        if (decoder == nullptr) {
            continue;
        }
        const int count = static_cast<int>(to - from);
        m_scratch.resize(static_cast<std::size_t>(count) * channels);
        decoder->read(AudioDecoder::sampleAt(clip.sourceInUs) + (from - clipStart), m_scratch.data(), count);
        float* target = out + (from - firstSample) * channels;
        for (std::size_t i = 0; i < m_scratch.size(); ++i) {
            target[i] += m_scratch[i];
        }
    }
    for (float* sample = out; sample != out + static_cast<std::ptrdiff_t>(frames) * channels; ++sample) {
        *sample = std::clamp(*sample, -1.0f, 1.0f);
    }
}

AudioDecoder* AudioMixer::decoderFor(const Clip& clip) {
    if (m_failed.contains(clip.id)) {
        return nullptr;
    }
    if (const auto found = m_decoders.find(clip.id); found != m_decoders.end()) {
        return found->second.get();
    }
    auto decoder = std::make_unique<AudioDecoder>();
    if (!decoder->open(clip.mediaPath).isEmpty()) {
        m_failed.insert(clip.id);
        return nullptr;
    }
    return m_decoders.emplace(clip.id, std::move(decoder)).first->second.get();
}

} // namespace clipforge
