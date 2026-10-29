#include "media/MediaProbe.h"

#include <QTest>

using clipforge::MediaProbe;

namespace {

QString fixture(const char* name) { return QStringLiteral(CLIPFORGE_FIXTURES_DIR "/") + QString::fromUtf8(name); }

} // namespace

class MediaProbeTest : public QObject {
    Q_OBJECT

private slots:
    void readsDurationOfAVideoFile() {
        const auto result = MediaProbe().probe(fixture("testsrc-2s-320x240.mp4"));

        QVERIFY2(result.ok(), qPrintable(result.error));
        QVERIFY(result.info->durationUs >= 1'900'000);
        QVERIFY(result.info->durationUs <= 2'100'000);
    }

    void readsAJpegAsAStillWithoutDuration() {
        const auto result = MediaProbe().probe(fixture("still-320x180.jpg"));

        QVERIFY2(result.ok(), qPrintable(result.error));
        // FFmpeg gives a JPEG the length of one frame; a still has none, so it can be stretched like a PNG.
        QCOMPARE(result.info->durationUs, std::int64_t{0});
        QCOMPARE(result.info->video->width, 320);
    }

    void tellsPicturesVideosAndSoundApart() {
        const MediaProbe probe;

        QCOMPARE(MediaProbe::typeOf(*probe.probe(fixture("still-320x180.jpg")).info), clipforge::MediaType::Image);
        QCOMPARE(MediaProbe::typeOf(*probe.probe(fixture("testsrc-2s-320x240.mp4")).info), clipforge::MediaType::Video);
        clipforge::MediaInfo sound;
        sound.audio = clipforge::AudioStreamInfo{48000, 2, QStringLiteral("aac")};
        QCOMPARE(MediaProbe::typeOf(sound), clipforge::MediaType::Audio);
    }

    void readsTheVideoStream() {
        const auto result = MediaProbe().probe(fixture("testsrc-2s-320x240.mp4"));

        QVERIFY2(result.ok(), qPrintable(result.error));
        QVERIFY(result.info->video.has_value());
        QCOMPARE(result.info->video->width, 320);
        QCOMPARE(result.info->video->height, 240);
        QCOMPARE(qRound(result.info->video->framesPerSecond), 25);
        QCOMPARE(result.info->video->codec, QStringLiteral("mpeg4"));
    }

    void readsTheAudioStream() {
        const auto result = MediaProbe().probe(fixture("testsrc-2s-320x240.mp4"));

        QVERIFY2(result.ok(), qPrintable(result.error));
        QVERIFY(result.info->audio.has_value());
        QCOMPARE(result.info->audio->sampleRate, 48000);
        QCOMPARE(result.info->audio->channels, 2);
        QCOMPARE(result.info->audio->codec, QStringLiteral("aac"));
    }

    void failsOnAFileThatIsNotMedia() {
        const auto result = MediaProbe().probe(fixture("not-a-video.mp4"));

        QVERIFY(!result.ok());
        QVERIFY(!result.error.isEmpty());
    }

    void failsOnAMissingFile() {
        const auto result = MediaProbe().probe(fixture("does-not-exist.mp4"));

        QVERIFY(!result.ok());
        QVERIFY(result.error.contains(QStringLiteral("Cannot open")));
    }
};

QTEST_GUILESS_MAIN(MediaProbeTest)
#include "MediaProbe.test.moc"
