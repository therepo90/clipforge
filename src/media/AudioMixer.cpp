#include "media/AudioMixer.h"

#include "core/AudioEnvelope.h"

#include <algorithm>

namespace clipforge {

namespace {

// The volume line is evaluated at the ends of blocks this long and interpolated in between.
constexpr int kVolumeBlockFrames = 64;

std::int64_t sourceUsOf(std::int64_t sourceSample) {
    return sourceSample * 1'000'000 / AudioDecoder::kSampleRate;
}

} // namespace

void AudioMixer::setTimeline(const Timeline& timeline) {
    m_clips.clear();
    for (const ClipId id : timeline.clipIds()) {
        const Clip* clip = timeline.clip(id);
        // Disabled tracks are not heard.
        if (clip->hasAudio && timeline.track(timeline.trackOf(id)).enabled) {
            m_clips.push_back(*clip);
        }
    }
    // Keep decoders of clips that are still there, so a restart continues without reopening files; the others
    // become spares for clips of the same file.
    const auto gone = [this](ClipId id) {
        return std::none_of(m_clips.begin(), m_clips.end(), [&](const Clip& c) { return c.id == id; });
    };
    for (auto it = m_decoders.begin(); it != m_decoders.end();) {
        if (gone(it->first)) {
            m_spare.emplace(it->second->path(), std::move(it->second));
            it = m_decoders.erase(it);
        } else {
            ++it;
        }
    }
    // Spares of files no longer on the timeline are closed.
    for (auto it = m_spare.begin(); it != m_spare.end();) {
        const bool used = std::any_of(m_clips.begin(), m_clips.end(), [&](const Clip& c) { return c.mediaPath == it->first; });
        it = used ? std::next(it) : m_spare.erase(it);
    }
    // One open decoder per file before playback starts: opening takes tens of milliseconds, too long to do in the
    // middle of the sound where a clip starts.
    for (const Clip& clip : m_clips) {
        const bool open = m_spare.contains(clip.mediaPath) ||
                          std::any_of(m_decoders.begin(), m_decoders.end(), [&](const auto& entry) { return entry.second->path() == clip.mediaPath; });
        if (!open) {
            auto decoder = std::make_unique<AudioDecoder>();
            ++m_opened;
            if (decoder->open(clip.mediaPath).isEmpty()) {
                m_spare.emplace(clip.mediaPath, std::move(decoder));
            }
        }
    }
    for (auto it = m_effects.begin(); it != m_effects.end();) {
        it = gone(it->first) ? m_effects.erase(it) : std::next(it);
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
        AudioDecoder* decoder = decoderFor(clip, firstSample, lastSample);
        if (decoder == nullptr) {
            continue;
        }
        const int count = static_cast<int>(to - from);
        m_scratch.resize(static_cast<std::size_t>(count) * channels);
        const std::int64_t sourceSample = AudioDecoder::sampleAt(clip.sourceInUs) + (from - clipStart);
        decoder->read(sourceSample, m_scratch.data(), count);

        applyVolume(clip, sourceSample, m_scratch.data(), count);
        ClipEffects& effects = effectsFor(clip);
        if (effects.nextSample != sourceSample) {
            effects.leveler.reset();
            effects.noise.reset();
        }
        effects.nextSample = sourceSample + count;
        if (clip.audio.noiseRemoval) {
            effects.noise.process(m_scratch.data(), count);
        }
        effects.leveler.process(m_scratch.data(), count);

        float* target = out + (from - firstSample) * channels;
        for (std::size_t i = 0; i < m_scratch.size(); ++i) {
            target[i] += m_scratch[i];
        }
    }
    for (float* sample = out; sample != out + static_cast<std::ptrdiff_t>(frames) * channels; ++sample) {
        *sample = std::clamp(*sample, -1.0f, 1.0f);
    }
}

void AudioMixer::applyVolume(const Clip& clip, std::int64_t firstSourceSample, float* samples, int frames) {
    const QVector<AudioPoint>& points = clip.audio.points;
    if (points.isEmpty()) {
        return;
    }
    for (int block = 0; block < frames; block += kVolumeBlockFrames) {
        const int length = std::min(kVolumeBlockFrames, frames - block);
        const double start = AudioEnvelope::volumeAt(points, sourceUsOf(firstSourceSample + block));
        const double end = AudioEnvelope::volumeAt(points, sourceUsOf(firstSourceSample + block + length));
        for (int i = 0; i < length; ++i) {
            const auto gain = static_cast<float>(start + (end - start) * i / length);
            float* frame = samples + static_cast<std::ptrdiff_t>(block + i) * AudioDecoder::kChannels;
            frame[0] *= gain;
            frame[1] *= gain;
        }
    }
}

AudioMixer::ClipEffects& AudioMixer::effectsFor(const Clip& clip) {
    auto& slot = m_effects[clip.id];
    const bool sameSettings = slot && slot->settings.leveling == clip.audio.leveling &&
                              slot->settings.noiseSensitivity == clip.audio.noiseSensitivity;
    if (!sameSettings) {
        slot = std::make_unique<ClipEffects>(ClipEffects{clip.audio, VolumeLeveler(clip.audio.leveling),
                                                         NoiseRemover(clip.audio.noiseSensitivity), -1});
    }
    return *slot;
}

AudioDecoder* AudioMixer::decoderFor(const Clip& clip, std::int64_t firstSample, std::int64_t lastSample) {
    if (m_failed.contains(clip.id)) {
        return nullptr;
    }
    if (const auto found = m_decoders.find(clip.id); found != m_decoders.end()) {
        return found->second.get();
    }
    // Decoders of the same file held by clips that are not heard in this block go back to the spares.
    for (auto it = m_decoders.begin(); it != m_decoders.end();) {
        const auto holder = std::find_if(m_clips.begin(), m_clips.end(), [&](const Clip& c) { return c.id == it->first; });
        const bool heard = holder != m_clips.end() && AudioDecoder::sampleAt(holder->startUs) < lastSample &&
                           AudioDecoder::sampleAt(holder->endUs()) > firstSample;
        if (!heard && it->second->path() == clip.mediaPath) {
            m_spare.emplace(clip.mediaPath, std::move(it->second));
            it = m_decoders.erase(it);
        } else {
            ++it;
        }
    }
    if (const auto spare = m_spare.find(clip.mediaPath); spare != m_spare.end()) {
        AudioDecoder* decoder = spare->second.get();
        m_decoders.emplace(clip.id, std::move(spare->second));
        m_spare.erase(spare);
        return decoder;
    }
    auto decoder = std::make_unique<AudioDecoder>();
    ++m_opened;
    if (!decoder->open(clip.mediaPath).isEmpty()) {
        m_failed.insert(clip.id);
        return nullptr;
    }
    return m_decoders.emplace(clip.id, std::move(decoder)).first->second.get();
}

} // namespace clipforge
