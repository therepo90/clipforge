#include "media/AudioEffects.h"

#include "media/AudioDecoder.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace clipforge {

namespace {

// How fast a level follower reacts, as the per-sample smoothing coefficient for a time constant.
double coefficient(double seconds) { return 1.0 - std::exp(-1.0 / (seconds * AudioDecoder::kSampleRate)); }

double toDb(double level) { return 20.0 * std::log10(std::max(level, 1e-9)); }

double fromDb(double db) { return std::pow(10.0, db / 20.0); }

constexpr double kLevelerAttackSeconds = 0.005;
constexpr double kLevelerReleaseSeconds = 0.15;
constexpr double kGateAttackSeconds = 0.002;
constexpr double kGateReleaseSeconds = 0.05;
constexpr double kGateOpenSeconds = 0.005;
constexpr double kGateCloseSeconds = 0.08;
// Noise thresholds from the least to the most sensitive setting (dBFS).
constexpr double kQuietestThresholdDb = -65.0;
constexpr double kLoudestThresholdDb = -30.0;
// The low cut's corner: under the voice, above mains hum's lower harmonics and rumble.
constexpr double kLowCutHz = 80.0;

} // namespace

VolumeLeveler::VolumeLeveler(VolumeLeveling leveling) {
    // Threshold, ratio and make-up gain per strength; make-up gives back about half of what loud parts lose.
    switch (leveling) {
    case VolumeLeveling::Off:
        return;
    case VolumeLeveling::Low:
        m_thresholdDb = -18.0;
        m_ratio = 2.0;
        m_makeupDb = 3.0;
        break;
    case VolumeLeveling::Medium:
        m_thresholdDb = -22.0;
        m_ratio = 3.0;
        m_makeupDb = 6.0;
        break;
    case VolumeLeveling::High:
        m_thresholdDb = -26.0;
        m_ratio = 5.0;
        m_makeupDb = 9.0;
        break;
    }
    m_enabled = true;
}

void VolumeLeveler::reset() { m_envelope = 0.0; }

void VolumeLeveler::process(float* interleaved, int frames) {
    if (!m_enabled) {
        return;
    }
    const double attack = coefficient(kLevelerAttackSeconds);
    const double release = coefficient(kLevelerReleaseSeconds);
    for (int i = 0; i < frames; ++i) {
        float* frame = interleaved + static_cast<std::ptrdiff_t>(i) * AudioDecoder::kChannels;
        // Both channels share one gain, so the stereo image does not wander.
        const double level = std::max(std::abs(frame[0]), std::abs(frame[1]));
        m_envelope += (level > m_envelope ? attack : release) * (level - m_envelope);
        const double over = toDb(m_envelope) - m_thresholdDb;
        const double gainDb = (over > 0 ? -over * (1.0 - 1.0 / m_ratio) : 0.0) + m_makeupDb;
        const auto gain = static_cast<float>(fromDb(gainDb));
        frame[0] *= gain;
        frame[1] *= gain;
    }
}

NoiseRemover::NoiseRemover(double sensitivity)
    : m_thresholdDb(kQuietestThresholdDb + std::clamp(sensitivity, 0.0, 1.0) * (kLoudestThresholdDb - kQuietestThresholdDb)) {}

void NoiseRemover::reset() {
    m_level = 0.0;
    m_gain = 1.0;
    std::fill(std::begin(m_previousIn), std::end(m_previousIn), 0.0);
    std::fill(std::begin(m_previousOut), std::end(m_previousOut), 0.0);
}

void NoiseRemover::process(float* interleaved, int frames) {
    const double cut = 1.0 / (1.0 + 2.0 * std::numbers::pi * kLowCutHz / AudioDecoder::kSampleRate);
    const double levelAttack = coefficient(kGateAttackSeconds);
    const double levelRelease = coefficient(kGateReleaseSeconds);
    const double open = coefficient(kGateOpenSeconds);
    const double close = coefficient(kGateCloseSeconds);
    const double threshold = fromDb(m_thresholdDb);
    for (int i = 0; i < frames; ++i) {
        float* frame = interleaved + static_cast<std::ptrdiff_t>(i) * AudioDecoder::kChannels;
        double peak = 0.0;
        for (int c = 0; c < AudioDecoder::kChannels; ++c) {
            const double in = frame[c];
            const double out = cut * (m_previousOut[c] + in - m_previousIn[c]);
            m_previousIn[c] = in;
            m_previousOut[c] = out;
            frame[c] = static_cast<float>(out);
            peak = std::max(peak, std::abs(out));
        }
        m_level += (peak > m_level ? levelAttack : levelRelease) * (peak - m_level);
        const double target = m_level >= threshold ? 1.0 : kFloorGain;
        m_gain += (target > m_gain ? open : close) * (target - m_gain);
        frame[0] = static_cast<float>(frame[0] * m_gain);
        frame[1] = static_cast<float>(frame[1] * m_gain);
    }
}

} // namespace clipforge
