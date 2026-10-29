#include "media/FrameRenderer.h"

#include <QSignalSpy>
#include <QTest>

using clipforge::FrameRenderer;
using clipforge::FrameRequest;

namespace {

QString fixture(const char* name) { return QStringLiteral(CLIPFORGE_FIXTURES_DIR "/") + QString::fromUtf8(name); }

} // namespace

class FrameRendererTest : public QObject {
    Q_OBJECT

private slots:
    void deliversTheRequestedFrame() {
        FrameRenderer renderer;
        QSignalSpy ready(&renderer, &FrameRenderer::frameReady);

        renderer.request(FrameRequest{fixture("testsrc-2s-320x240.mp4"), 500'000, QSize(160, 120), 7});

        QVERIFY(ready.wait(5000));
        QCOMPARE(ready.at(0).at(0).toULongLong(), 7ULL);
        QCOMPARE(ready.at(0).at(1).value<QImage>().size(), QSize(160, 120));
    }

    void servesOnlyTheNewestOfQueuedRequests() {
        FrameRenderer renderer;
        QSignalSpy ready(&renderer, &FrameRenderer::frameReady);
        const QString path = fixture("testsrc-2s-320x240.mp4");

        renderer.request(FrameRequest{path, 100'000, {}, 1});
        renderer.request(FrameRequest{path, 200'000, {}, 2});
        renderer.request(FrameRequest{path, 300'000, {}, 3});

        QVERIFY(ready.wait(5000));
        QTest::qWait(30);
        QCOMPARE(ready.count(), 1);
        QCOMPARE(ready.at(0).at(0).toULongLong(), 3ULL);
    }

    void reportsFilesWithoutVideo() {
        FrameRenderer renderer;
        QSignalSpy failed(&renderer, &FrameRenderer::frameFailed);

        renderer.request(FrameRequest{fixture("not-a-video.mp4"), 0, {}, 9});

        QVERIFY(failed.wait(5000));
        QCOMPARE(failed.at(0).at(0).toULongLong(), 9ULL);
    }
};

QTEST_GUILESS_MAIN(FrameRendererTest)
#include "FrameRenderer.test.moc"
