#include "media/FrameDecoder.h"

#include <QTest>

using clipforge::FrameDecoder;

namespace {

QString fixture(const char* name) { return QStringLiteral(CLIPFORGE_FIXTURES_DIR "/") + QString::fromUtf8(name); }

// The fixture is 25 fps, so frames start every 40 ms.
constexpr std::int64_t kFrameUs = 40'000;

} // namespace

class FrameDecoderTest : public QObject {
    Q_OBJECT

private slots:
    void decodesAStillJpegAtItsStart() {
        FrameDecoder decoder;
        QVERIFY(decoder.open(fixture("still-320x180.jpg")).isEmpty());

        const auto result = decoder.frameAt(0, {});

        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.frame->image.size(), QSize(320, 180));
    }

    void showsAStillJpegAtAnyPosition() {
        // A still stretched on the timeline is asked for frames far past its single picture.
        FrameDecoder decoder;
        QVERIFY(decoder.open(fixture("still-320x180.jpg")).isEmpty());

        const auto later = decoder.frameAt(3'000'000, {});
        const auto again = decoder.frameAt(500'000, {});

        QVERIFY2(later.ok(), qPrintable(later.error));
        QVERIFY2(again.ok(), qPrintable(again.error));
        QCOMPARE(later.frame->image, again.frame->image);
    }

    void decodesTheFrameShownAtAPosition() {
        FrameDecoder decoder;
        QVERIFY(decoder.open(fixture("testsrc-2s-320x240.mp4")).isEmpty());

        const auto result = decoder.frameAt(1'010'000, {});

        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.frame->ptsUs, 25 * kFrameUs);
        QCOMPARE(result.frame->image.size(), QSize(320, 240));
    }

    void seeksBackAfterDecodingForward() {
        FrameDecoder decoder;
        QVERIFY(decoder.open(fixture("testsrc-2s-320x240.mp4")).isEmpty());
        QVERIFY(decoder.frameAt(1'500'000, {}).ok());

        const auto result = decoder.frameAt(200'000, {});

        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.frame->ptsUs, 5 * kFrameUs);
    }

    void stepsForwardFrameByFrame() {
        FrameDecoder decoder;
        QVERIFY(decoder.open(fixture("testsrc-2s-320x240.mp4")).isEmpty());
        QVERIFY(decoder.frameAt(400'000, {}).ok());

        const auto result = decoder.frameAt(440'000, {});

        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.frame->ptsUs, 11 * kFrameUs);
    }

    void returnsTheLastFramePastTheEnd() {
        FrameDecoder decoder;
        QVERIFY(decoder.open(fixture("testsrc-2s-320x240.mp4")).isEmpty());

        const auto result = decoder.frameAt(10'000'000, {});

        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.frame->ptsUs, 49 * kFrameUs);
    }

    void scalesTheFrameToFitKeepingTheAspectRatio() {
        FrameDecoder decoder;
        QVERIFY(decoder.open(fixture("testsrc-2s-320x240.mp4")).isEmpty());

        const auto result = decoder.frameAt(0, QSize(200, 200));

        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.frame->image.size(), QSize(200, 150));
    }

    void showsDifferentPicturesAtDifferentTimes() {
        FrameDecoder decoder;
        QVERIFY(decoder.open(fixture("testsrc-2s-320x240.mp4")).isEmpty());

        const QImage first = decoder.frameAt(0, {}).frame->image;
        const QImage later = decoder.frameAt(1'000'000, {}).frame->image;

        QVERIFY(first != later);
    }

    void failsToOpenAFileThatIsNotMedia() {
        FrameDecoder decoder;

        const QString error = decoder.open(fixture("not-a-video.mp4"));

        QVERIFY(!error.isEmpty());
        QVERIFY(!decoder.frameAt(0, {}).ok());
    }
};

QTEST_GUILESS_MAIN(FrameDecoderTest)
#include "FrameDecoder.test.moc"
