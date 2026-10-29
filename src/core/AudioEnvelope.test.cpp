#include "core/AudioEnvelope.h"

#include <QTest>

using namespace clipforge;

namespace {

constexpr std::int64_t kSecond = 1'000'000;

} // namespace

class AudioEnvelopeTest : public QObject {
    Q_OBJECT

private slots:
    void playsAtFullVolumeWithoutPoints() { QCOMPARE(AudioEnvelope::volumeAt({}, 3 * kSecond), 1.0); }

    void interpolatesBetweenPointsAndHoldsBeyondThem() {
        const QVector<AudioPoint> points{{kSecond, 1.0}, {3 * kSecond, 0.0}};

        QCOMPARE(AudioEnvelope::volumeAt(points, 0), 1.0);
        QCOMPARE(AudioEnvelope::volumeAt(points, 2 * kSecond), 0.5);
        QCOMPARE(AudioEnvelope::volumeAt(points, 9 * kSecond), 0.0);
    }

    void raisesTheVolumeOnlyInsideTheSelection() {
        const QVector<AudioPoint> up = AudioEnvelope::scaled({}, kSecond, 3 * kSecond, AudioEnvelope::kVolumeUpFactor);

        QCOMPARE(AudioEnvelope::volumeAt(up, 0), 1.0);
        QCOMPARE(AudioEnvelope::volumeAt(up, 2 * kSecond), 1.25);
        QCOMPARE(AudioEnvelope::volumeAt(up, 4 * kSecond), 1.0);
    }

    void undoesVolumeUpWithVolumeDown() {
        const QVector<AudioPoint> up = AudioEnvelope::scaled({}, kSecond, 3 * kSecond, AudioEnvelope::kVolumeUpFactor);
        const QVector<AudioPoint> back = AudioEnvelope::scaled(up, kSecond, 3 * kSecond, AudioEnvelope::kVolumeDownFactor);

        QCOMPARE(AudioEnvelope::volumeAt(back, 2 * kSecond), 1.0);
    }

    void silencesASelection() {
        const QVector<AudioPoint> silent = AudioEnvelope::scaled({}, kSecond, 3 * kSecond, 0.0);

        QCOMPARE(AudioEnvelope::volumeAt(silent, 2 * kSecond), 0.0);
        QCOMPARE(AudioEnvelope::volumeAt(silent, 3 * kSecond + 1), 1.0);
    }

    void fadesInFromSilenceKeepingWhatComesBefore() {
        const QVector<AudioPoint> fade = AudioEnvelope::faded({}, 2 * kSecond, 4 * kSecond, true);

        QCOMPARE(AudioEnvelope::volumeAt(fade, kSecond), 1.0);
        QCOMPARE(AudioEnvelope::volumeAt(fade, 2 * kSecond), 0.0);
        QCOMPARE(AudioEnvelope::volumeAt(fade, 3 * kSecond), 0.5);
        QCOMPARE(AudioEnvelope::volumeAt(fade, 5 * kSecond), 1.0);
    }

    void fadesOutToSilence() {
        const QVector<AudioPoint> fade = AudioEnvelope::faded({}, 0, 2 * kSecond, false);

        QCOMPARE(AudioEnvelope::volumeAt(fade, kSecond), 0.5);
        QCOMPARE(AudioEnvelope::volumeAt(fade, 2 * kSecond), 0.0);
    }

    void replacesAPointAtTheSameTimeAndClampsTheVolume() {
        QVector<AudioPoint> points = AudioEnvelope::withPoint({}, {kSecond, 0.5});

        points = AudioEnvelope::withPoint(points, {kSecond, 9.0});

        QCOMPARE(points.size(), 1);
        QCOMPARE(points.first().volume, AudioEnvelope::kMaxVolume);
    }

    void namesEveryLevelingBothWays() {
        for (const VolumeLeveling leveling : AudioEnvelope::levelings()) {
            QCOMPARE(AudioEnvelope::levelingFromName(AudioEnvelope::levelingName(leveling)), std::optional(leveling));
        }
        QVERIFY(!AudioEnvelope::levelingFromName(QStringLiteral("loud")).has_value());
    }
};

QTEST_GUILESS_MAIN(AudioEnvelopeTest)
#include "AudioEnvelope.test.moc"
