#include "media/AudioEffects.h"

#include "media/AudioDecoder.h"

#include <QTest>

#include <cmath>
#include <numbers>
#include <vector>

using namespace clipforge;

namespace {

// A stereo sine of the given amplitude, one second long.
std::vector<float> tone(double amplitude, double hz = 440.0) {
    std::vector<float> samples(static_cast<std::size_t>(AudioDecoder::kSampleRate) * AudioDecoder::kChannels);
    for (std::size_t i = 0; i < samples.size() / 2; ++i) {
        const auto value = static_cast<float>(amplitude * std::sin(2 * std::numbers::pi * hz * i / AudioDecoder::kSampleRate));
        samples[2 * i] = value;
        samples[2 * i + 1] = value;
    }
    return samples;
}

// The loudest sample in the last tenth (after the effect has settled).
double settledPeak(const std::vector<float>& samples) {
    double peak = 0.0;
    for (std::size_t i = samples.size() * 9 / 10; i < samples.size(); ++i) {
        peak = std::max(peak, static_cast<double>(std::abs(samples[i])));
    }
    return peak;
}

std::vector<float> leveled(double amplitude, VolumeLeveling leveling) {
    std::vector<float> samples = tone(amplitude);
    VolumeLeveler leveler(leveling);
    leveler.process(samples.data(), static_cast<int>(samples.size() / 2));
    return samples;
}

std::vector<float> denoised(double amplitude, double sensitivity) {
    std::vector<float> samples = tone(amplitude);
    NoiseRemover remover(sensitivity);
    remover.process(samples.data(), static_cast<int>(samples.size() / 2));
    return samples;
}

} // namespace

class AudioEffectsTest : public QObject {
    Q_OBJECT

private slots:
    void bringsLoudAndQuietPartsCloser() {
        const double before = 0.8 / 0.05;

        const double after = settledPeak(leveled(0.8, VolumeLeveling::High)) / settledPeak(leveled(0.05, VolumeLeveling::High));

        QVERIFY2(after < before / 3, qPrintable(QString::number(after)));
    }

    void leavesTheSoundAloneWhenLevelingIsOff() {
        QCOMPARE(settledPeak(leveled(0.5, VolumeLeveling::Off)), settledPeak(tone(0.5)));
    }

    void turnsDownSoundUnderTheNoiseFloor() {
        // −60 dBFS hiss against the most sensitive setting's −30 dB threshold.
        QVERIFY(settledPeak(denoised(0.001, 1.0)) < 0.001 * NoiseRemover::kFloorGain * 2);
    }

    void keepsSpeechLevelSound() {
        QVERIFY(settledPeak(denoised(0.3, 0.5)) > 0.27);
    }

    void raisesTheThresholdWithSensitivity() { QVERIFY(NoiseRemover(1.0).thresholdDb() > NoiseRemover(0.0).thresholdDb()); }

    void cutsRumbleBelowTheVoice() {
        std::vector<float> rumble = tone(0.5, 20.0);
        NoiseRemover remover(0.0);

        remover.process(rumble.data(), static_cast<int>(rumble.size() / 2));

        QVERIFY2(settledPeak(rumble) < 0.2, qPrintable(QString::number(settledPeak(rumble))));
    }
};

QTEST_GUILESS_MAIN(AudioEffectsTest)
#include "AudioEffects.test.moc"
