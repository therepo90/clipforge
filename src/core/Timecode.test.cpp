#include "core/Timecode.h"

#include <QTest>

using clipforge::Timecode;

class TimecodeTest : public QObject {
    Q_OBJECT

private slots:
    void formatsZero() { QCOMPARE(Timecode::format(0, 30), QStringLiteral("00:00:00;00")); }

    void formatsHoursMinutesSecondsAndFrames() {
        const std::int64_t position = ((1 * 3600 + 2 * 60 + 3) * Timecode::kMicrosecondsPerSecond) + 500'000;

        QCOMPARE(Timecode::format(position, 30), QStringLiteral("01:02:03;15"));
    }

    void roundsFramesDown() { QCOMPARE(Timecode::format(999'999, 25), QStringLiteral("00:00:00;24")); }

    void clampsNegativePositionsToZero() { QCOMPARE(Timecode::format(-5, 30), QStringLiteral("00:00:00;00")); }

    void findsTheFrameAtAPosition() { QCOMPARE(Timecode::frameAt(1'010'000, 30), 30); }

    void startsEveryFrameInsideItself() {
        for (std::int64_t frame = 0; frame < 300; ++frame) {
            QCOMPARE(Timecode::frameAt(Timecode::frameStart(frame, 30), 30), frame);
        }
    }
};

QTEST_GUILESS_MAIN(TimecodeTest)
#include "Timecode.test.moc"
