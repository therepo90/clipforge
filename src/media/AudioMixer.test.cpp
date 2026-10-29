#include "media/AudioMixer.h"

#include <QTest>

#include <cmath>
#include <vector>

using namespace clipforge;

namespace {

constexpr std::int64_t kSecond = 1'000'000;
constexpr int kFrames = AudioDecoder::kSampleRate / 100;

QString fixture(const char* name) { return QStringLiteral(CLIPFORGE_FIXTURES_DIR "/") + QString::fromUtf8(name); }

Clip toneClip(std::int64_t startUs) {
    Clip clip;
    clip.mediaPath = fixture("testsrc-2s-320x240.mp4");
    clip.startUs = startUs;
    clip.durationUs = 2 * kSecond;
    clip.mediaDurationUs = 2 * kSecond;
    clip.hasAudio = true;
    return clip;
}

double rmsAt(AudioMixer& mixer, std::int64_t positionUs) {
    std::vector<float> samples(kFrames * AudioDecoder::kChannels);
    mixer.mix(AudioDecoder::sampleAt(positionUs), samples.data(), kFrames);
    double sum = 0;
    for (const float s : samples) {
        sum += static_cast<double>(s) * s;
    }
    return std::sqrt(sum / static_cast<double>(samples.size()));
}

} // namespace

class AudioMixerTest : public QObject {
    Q_OBJECT

private slots:
    void playsAClipWhereItLies() {
        Timeline timeline;
        timeline.insertClip(0, toneClip(3 * kSecond));
        AudioMixer mixer;
        mixer.setTimeline(timeline);

        QVERIFY(rmsAt(mixer, 4 * kSecond) > 0.05);
    }

    void isSilentInGaps() {
        Timeline timeline;
        timeline.insertClip(0, toneClip(3 * kSecond));
        AudioMixer mixer;
        mixer.setTimeline(timeline);

        QCOMPARE(rmsAt(mixer, kSecond), 0.0);
    }

    void addsClipsOnDifferentTracks() {
        Timeline single;
        single.insertClip(0, toneClip(0));
        Timeline doubled;
        doubled.insertClip(0, toneClip(0));
        doubled.addTrack();
        doubled.insertClip(1, toneClip(0));
        AudioMixer one;
        AudioMixer two;
        one.setTimeline(single);
        two.setTimeline(doubled);

        const double ratio = rmsAt(two, kSecond) / rmsAt(one, kSecond);

        QVERIFY2(std::abs(ratio - 2.0) < 0.05, qPrintable(QString::number(ratio)));
    }

    void ignoresClipsWithoutAudio() {
        Timeline timeline;
        Clip silent = toneClip(0);
        silent.hasAudio = false;
        timeline.insertClip(0, silent);
        AudioMixer mixer;
        mixer.setTimeline(timeline);

        QCOMPARE(rmsAt(mixer, kSecond), 0.0);
    }
};

QTEST_GUILESS_MAIN(AudioMixerTest)
#include "AudioMixer.test.moc"
