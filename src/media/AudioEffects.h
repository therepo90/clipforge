#pragma once

#include "core/TimelineModels.h"

namespace clipforge {

// The Audio tab's "Enable volume leveling": a compressor that brings loud parts down and the whole back up, so quiet
// and loud speech end up closer. Works on interleaved stereo float at AudioDecoder::kSampleRate; keeps state between
// calls (reset() after a seek).
class VolumeLeveler final {
public:
    explicit VolumeLeveler(VolumeLeveling leveling);

    void reset();
    void process(float* interleaved, int frames);

private:
    double m_thresholdDb = 0.0;
    double m_ratio = 1.0;
    double m_makeupDb = 0.0;
    double m_envelope = 0.0;
    bool m_enabled = false;
};

// The Audio tab's "Enable noise removal": a low cut against hum and rumble, and a gate that turns the sound down
// where it is no louder than the noise floor (pauses between words). Sensitivity 0..1 raises the threshold. Simpler
// than the reference editor's trained spectral removal: it does not clean noise under speech (ADR 0013).
class NoiseRemover final {
public:
    // Below the threshold the sound is turned down to this share (−30 dB).
    static constexpr double kFloorGain = 0.03;

    explicit NoiseRemover(double sensitivity);

    void reset();
    void process(float* interleaved, int frames);
    // The level (dBFS) under which the gate closes.
    double thresholdDb() const { return m_thresholdDb; }

private:
    double m_thresholdDb = 0.0;
    double m_level = 0.0;
    double m_gain = 1.0;
    // Low cut (one-pole high-pass) state per channel.
    double m_previousIn[2] = {0.0, 0.0};
    double m_previousOut[2] = {0.0, 0.0};
};

} // namespace clipforge
