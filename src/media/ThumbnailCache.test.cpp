#include "media/ThumbnailCache.h"

#include <QSignalSpy>
#include <QTest>

using clipforge::ThumbnailCache;

namespace {

QString fixture(const char* name) { return QStringLiteral(CLIPFORGE_FIXTURES_DIR "/") + QString::fromUtf8(name); }

} // namespace

class ThumbnailCacheTest : public QObject {
    Q_OBJECT

private slots:
    void makesOneFramePerIntervalAtTheThumbnailHeight() {
        const auto thumbnails = ThumbnailCache::build(fixture("testsrc-2s-320x240.mp4"), 2'000'000);

        QVERIFY(thumbnails.has_value());
        QCOMPARE(thumbnails->intervalUs, ThumbnailCache::kMinIntervalUs);
        QCOMPARE(thumbnails->frames.size(), 2);
        QCOMPARE(thumbnails->frames.at(0).height(), ThumbnailCache::kHeight);
        QCOMPARE(thumbnails->frames.at(0).width(), ThumbnailCache::kHeight * 4 / 3);
    }

    void hasNothingForFilesWithoutVideo() {
        QVERIFY(!ThumbnailCache::build(fixture("not-a-video.mp4"), 0).has_value());
    }

    void buildsInTheBackgroundAndOffersAPoster() {
        ThumbnailCache cache;
        QSignalSpy ready(&cache, &ThumbnailCache::ready);
        const QString path = fixture("testsrc-2s-320x240.mp4");

        cache.request(path, 2'000'000);

        QVERIFY(ready.wait(5000));
        QVERIFY(!cache.poster(path).isNull());
    }
};

QTEST_GUILESS_MAIN(ThumbnailCacheTest)
#include "ThumbnailCache.test.moc"
