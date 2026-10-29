#include "core/Playback.h"

#include <QSignalSpy>
#include <QTest>

using clipforge::Playback;

class PlaybackTest : public QObject {
    Q_OBJECT

private slots:
    void advancesAndStopsAtTheEnd() {
        Playback playback;
        QSignalSpy positions(&playback, &Playback::positionChanged);
        QSignalSpy playing(&playback, &Playback::playingChanged);

        playback.play(1'000'000, 1'040'000);

        QTRY_VERIFY_WITH_TIMEOUT(!playback.isPlaying(), 2000);
        QCOMPARE(positions.last().at(0).toLongLong(), 1'040'000LL);
        QCOMPARE(playing.count(), 2);
    }

    void followsTheGivenClock() {
        Playback playback;
        QSignalSpy positions(&playback, &Playback::positionChanged);
        std::int64_t played = 0;

        playback.play(1'000'000, 60'000'000, [&played] { return played; });
        QTRY_VERIFY_WITH_TIMEOUT(!positions.isEmpty(), 1000);
        played = 250'000;
        QTRY_VERIFY_WITH_TIMEOUT(positions.last().at(0).toLongLong() == 1'250'000LL, 1000);

        playback.stop();
    }

    void remembersWherePlaybackStarted() {
        Playback playback;

        playback.play(3'000'000, 60'000'000);
        playback.stop();

        QCOMPARE(playback.startedAtUs(), 3'000'000);
        QVERIFY(!playback.isPlaying());
    }
};

QTEST_GUILESS_MAIN(PlaybackTest)
#include "Playback.test.moc"
