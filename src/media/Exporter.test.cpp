#include "media/Exporter.h"

#include "core/TimelineEditor.h"
#include "media/FrameDecoder.h"
#include "media/MediaProbe.h"

#include <QTemporaryDir>
#include <QTest>

using namespace clipforge;

namespace {

constexpr std::int64_t kSecond = 1'000'000;

QString fixture(const char* name) { return QStringLiteral(CLIPFORGE_FIXTURES_DIR "/") + QString::fromUtf8(name); }

// Two seconds of fixture, its second half cut away, then the whole fixture again (3 s), with a 5 s callout on top.
TimelineEditor& useCase(TimelineEditor& editor) {
    const MediaInfo media = *MediaProbe().probe(fixture("testsrc-2s-320x240.mp4")).info;
    const ClipId first = editor.addMedia(media, 0, 0);
    editor.setPlayhead(kSecond);
    editor.selectClip(first, SelectMode::Replace);
    editor.split();
    editor.selectClip(editor.timeline().track(0).clips.at(1).id, SelectMode::Replace);
    editor.deleteSelection();
    editor.addMedia(media, 0, kSecond);
    editor.setPlayhead(0);
    editor.addCallout(QStringLiteral("Hello"));
    return editor;
}

} // namespace

class ExporterTest : public QObject {
    Q_OBJECT

private slots:
    void producesAnMp4WithPictureAndSound() {
        TimelineEditor editor;
        useCase(editor);
        QTemporaryDir directory;
        const ExportSettings settings{directory.filePath(QStringLiteral("out.mp4")), QSize(320, 240), 30};

        const ExportResult result = Exporter::run(editor.timeline(), settings, {});

        QVERIFY2(result.ok(), qPrintable(result.error));
        const ProbeResult produced = MediaProbe().probe(settings.path);
        QVERIFY2(produced.ok(), qPrintable(produced.error));
        // The callout outlasts the video, so the production is as long as the callout.
        QVERIFY2(std::llabs(produced.info->durationUs - 5 * kSecond) < kSecond / 5,
                 qPrintable(QString::number(produced.info->durationUs)));
        QCOMPARE(produced.info->video->width, 320);
        QCOMPARE(produced.info->video->height, 240);
        QVERIFY(produced.info->video->codec == QStringLiteral("h264") || produced.info->video->codec == QStringLiteral("mpeg4"));
        QCOMPARE(produced.info->audio->codec, QStringLiteral("aac"));
    }

    void drawsTheCalloutIntoThePicture() {
        TimelineEditor withText;
        useCase(withText);
        TimelineEditor withoutText;
        useCase(withoutText);
        withoutText.undo();
        QTemporaryDir directory;
        const ExportSettings a{directory.filePath(QStringLiteral("a.mp4")), QSize(320, 240), 30, {QStringLiteral("mpeg4")}};
        const ExportSettings b{directory.filePath(QStringLiteral("b.mp4")), QSize(320, 240), 30, {QStringLiteral("mpeg4")}};
        QVERIFY(Exporter::run(withText.timeline(), a, {}).ok());
        QVERIFY(Exporter::run(withoutText.timeline(), b, {}).ok());
        FrameDecoder first;
        FrameDecoder second;
        QVERIFY(first.open(a.path).isEmpty());
        QVERIFY(second.open(b.path).isEmpty());

        const QImage text = first.frameAt(500'000, {}).frame->image;
        const QImage plain = second.frameAt(500'000, {}).frame->image;

        // Both timelines are identical but for the callout, and MPEG-4 encodes identical input identically.
        QVERIFY(text != plain);
    }

    void stopsWhenCancelled() {
        TimelineEditor editor;
        useCase(editor);
        QTemporaryDir directory;
        const ExportSettings settings{directory.filePath(QStringLiteral("out.mp4")), QSize(320, 240), 30};

        const ExportResult result = Exporter::run(editor.timeline(), settings, [](double done) { return done < 0.2; });

        QVERIFY(result.cancelled);
        QVERIFY(!QFile::exists(settings.path));
    }

    void refusesAnEmptyTimeline() {
        const Timeline empty;

        QVERIFY(!Exporter::run(empty, ExportSettings{QStringLiteral("x.mp4"), QSize(320, 240), 30}, {}).ok());
    }

    void producesAVerticalFrameAroundAWideCanvas() {
        TimelineEditor editor;
        useCase(editor);
        QTemporaryDir directory;
        ExportSettings settings{directory.filePath(QStringLiteral("short.mp4")), QSize(180, 320), 30, {QStringLiteral("mpeg4")}};
        settings.canvasSize = QSize(180, 136);
        settings.videoBitRate = 400'000;

        const ExportResult result = Exporter::run(editor.timeline(), settings, {});

        QVERIFY2(result.ok(), qPrintable(result.error));
        const ProbeResult produced = MediaProbe().probe(settings.path);
        QVERIFY2(produced.ok(), qPrintable(produced.error));
        QCOMPARE(produced.info->video->width, 180);
        QCOMPARE(produced.info->video->height, 320);
        // Above the canvas is the blurred copy of the test picture, not black.
        FrameDecoder decoder;
        QVERIFY(decoder.open(settings.path).isEmpty());
        const QImage frame = decoder.frameAt(500'000, {}).frame->image;
        QVERIFY2(qGray(frame.pixel(90, 30)) > 20, qPrintable(QString::number(qGray(frame.pixel(90, 30)))));
    }

    void exportsTheMixAsWavOrM4a() {
        TimelineEditor editor;
        useCase(editor);
        QTemporaryDir directory;

        for (const QString name : {QStringLiteral("mix.wav"), QStringLiteral("mix.m4a")}) {
            const QString path = directory.filePath(name);
            const ExportResult result = Exporter::exportAudio(editor.timeline(), path, {});

            QVERIFY2(result.ok(), qPrintable(result.error));
            const ProbeResult produced = MediaProbe().probe(path);
            QVERIFY2(produced.ok(), qPrintable(produced.error));
            QVERIFY(!produced.info->video.has_value());
            QCOMPARE(produced.info->audio->codec, name.endsWith(QStringLiteral(".wav")) ? QStringLiteral("pcm_s16le") : QStringLiteral("aac"));
            QVERIFY2(std::llabs(produced.info->durationUs - 5 * kSecond) < kSecond / 5, qPrintable(QString::number(produced.info->durationUs)));
        }
    }

    void scalesTheCanvasToThePresetKeepingEvenSides() {
        QCOMPARE(Exporter::outputSize(QSize(1080, 1920), 720), QSize(720, 1280));
        QCOMPARE(Exporter::outputSize(QSize(1080, 1920), 1080), QSize(1080, 1920));
        QCOMPARE(Exporter::outputSize(QSize(1281, 721), 1080), QSize(1282, 722));
    }
};

QTEST_MAIN(ExporterTest)
#include "Exporter.test.moc"
