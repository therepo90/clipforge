#include "core/HangDetector.h"

#include <QTest>

using namespace clipforge;

class HangDetectorTest final : public QObject {
    Q_OBJECT

private slots:
    void reportsNothingBeforeTheFirstBeat() {
        HangDetector detector(5000);
        QVERIFY(!detector.check(100'000));
    }

    void reportsNothingWhileBeatsArrive() {
        HangDetector detector(5000);
        detector.beat(0);
        detector.beat(4000);
        QVERIFY(!detector.check(8000));
    }

    void reportsAHangOnceWhenBeatsStop() {
        HangDetector detector(5000);
        detector.beat(1000);
        const auto started = detector.check(6500);
        QVERIFY(started);
        QCOMPARE(started->event, HangDetector::Event::Started);
        QCOMPARE(started->stalledMs, 5500);
        QVERIFY(!detector.check(20'000));
        QVERIFY(detector.hanging());
    }

    void reportsTheEndWithHowLongItLasted() {
        HangDetector detector(5000);
        detector.beat(1000);
        detector.check(7000);
        detector.beat(13'000);
        const auto ended = detector.check(13'100);
        QVERIFY(ended);
        QCOMPARE(ended->event, HangDetector::Event::Ended);
        QCOMPARE(ended->stalledMs, 12'000);
        QVERIFY(!detector.hanging());
    }
};

QTEST_GUILESS_MAIN(HangDetectorTest)
#include "HangDetector.test.moc"
