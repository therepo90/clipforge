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

    void followsTheClipsVolumeLine() {
        Timeline plain;
        plain.insertClip(0, toneClip(0));
        Timeline halved;
        Clip quiet = toneClip(0);
        quiet.audio.points = {{0, 0.5}};
        halved.insertClip(0, quiet);
        AudioMixer full;
        AudioMixer half;
        full.setTimeline(plain);
        half.setTimeline(halved);

        const double ratio = rmsAt(half, kSecond) / rmsAt(full, kSecond);

        QVERIFY2(std::abs(ratio - 0.5) < 0.02, qPrintable(QString::number(ratio)));
    }

    void silencesWhereTheLineIsAtZero() {
        Timeline timeline;
        Clip clip = toneClip(0);
        // The media's second half is silenced; the clip starts half a second into it, so timeline 1.5 s is silent.
        clip.sourceInUs = kSecond / 2;
        clip.durationUs = 3 * kSecond / 2;
        clip.audio.points = {{kSecond, 1.0}, {kSecond + 1, 0.0}};
        timeline.insertClip(0, clip);
        AudioMixer mixer;
        mixer.setTimeline(timeline);

        QVERIFY(rmsAt(mixer, kSecond / 4) > 0.05);
        QCOMPARE(rmsAt(mixer, kSecond), 0.0);
    }

    void opensAFileOnceForAllCutsOfIt() {
        // A recording cut in two, back to back: the second part continues on the first part's decoder (opening a
        // file where a cut starts left a gap in the sound).
        Timeline timeline;
        Clip first = toneClip(0);
        first.durationUs = kSecond;
        Clip second = toneClip(kSecond);
        second.sourceInUs = kSecond;
        second.durationUs = kSecond;
        timeline.insertClip(0, first);
        timeline.insertClip(0, second);
        AudioMixer mixer;
        mixer.setTimeline(timeline);
        QCOMPARE(mixer.openedFiles(), 1);

        for (std::int64_t at = 0; at < 2 * kSecond; at += kSecond / 100) {
            rmsAt(mixer, at);
        }

        QCOMPARE(mixer.openedFiles(), 1);
        QVERIFY(rmsAt(mixer, 3 * kSecond / 2) > 0.05);
    }

    void givesClipsHeardTogetherTheirOwnDecoders() {
        Timeline timeline;
        timeline.insertClip(0, toneClip(0));
        timeline.addTrack();
        timeline.insertClip(1, toneClip(0));
        AudioMixer mixer;
        mixer.setTimeline(timeline);

        rmsAt(mixer, kSecond);

        QCOMPARE(mixer.openedFiles(), 2);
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
