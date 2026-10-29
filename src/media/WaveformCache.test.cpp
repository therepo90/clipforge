#include "media/WaveformCache.h"

#include <QSignalSpy>
#include <QTest>

#include <algorithm>

using clipforge::WaveformCache;

namespace {

QString fixture(const char* name) { return QStringLiteral(CLIPFORGE_FIXTURES_DIR "/") + QString::fromUtf8(name); }

} // namespace

class WaveformCacheTest : public QObject {
    Q_OBJECT

private slots:
    void outlinesTheWholeFile() {
        const auto waveform = WaveformCache::build(fixture("testsrc-2s-320x240.mp4"));

        QVERIFY(waveform.has_value());
        QCOMPARE(waveform->peaksPerSecond, WaveformCache::kPeaksPerSecond);
        QVERIFY2(std::abs(waveform->peaks.size() - 2 * WaveformCache::kPeaksPerSecond) <= 5,
                 qPrintable(QString::number(waveform->peaks.size())));
        // The fixture's sine peaks at 1/8.
        const float loudest = *std::max_element(waveform->peaks.begin(), waveform->peaks.end());
        QVERIFY2(loudest > 0.1f && loudest < 0.2f, qPrintable(QString::number(loudest)));
    }

    void hasNothingForFilesWithoutAudio() { QVERIFY(!WaveformCache::build(fixture("not-a-video.mp4")).has_value()); }

    void buildsInTheBackgroundAndAnnouncesIt() {
        WaveformCache cache;
        QSignalSpy ready(&cache, &WaveformCache::ready);
        const QString path = fixture("testsrc-2s-320x240.mp4");

        cache.request(path);

        QVERIFY(ready.wait(5000));
        QVERIFY(cache.waveform(path) != nullptr);
    }
};

QTEST_GUILESS_MAIN(WaveformCacheTest)
#include "WaveformCache.test.moc"
