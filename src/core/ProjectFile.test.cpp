#include "core/ProjectFile.h"

#include "core/Callouts.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace clipforge;

namespace {

constexpr std::int64_t kSecond = 1'000'000;

ProjectData sampleProject(const QString& mediaPath) {
    ProjectData project;
    project.timeline.setCanvasSize({1080, 1920});
    project.timeline.setBackground(QColor(0x12, 0x34, 0x56));
    Clip video;
    video.mediaPath = mediaPath;
    video.name = QStringLiteral("phone");
    video.startUs = 0;
    video.durationUs = 4 * kSecond;
    video.sourceInUs = kSecond;
    video.mediaDurationUs = 10 * kSecond;
    video.hasAudio = true;
    video.audio.points = {{kSecond, 0.0}, {2 * kSecond, 1.5}};
    video.audio.leveling = VolumeLeveling::Medium;
    video.audio.noiseRemoval = true;
    video.audio.noiseSensitivity = 0.7;
    project.timeline.insertClip(0, video);
    project.timeline.addTrack();
    Clip callout;
    callout.kind = ClipKind::Callout;
    callout.text = QStringLiteral("Hello");
    callout.callout = Callouts::defaults(CalloutShape::Ellipse);
    callout.callout.rect = {0.1, 0.2, 0.3, 0.4};
    callout.callout.fillColor = QColor(10, 20, 30, 40);
    callout.callout.shadow = false;
    callout.callout.gradient = false;
    callout.callout.tail = {0.75, 1.5};
    callout.name = callout.text;
    callout.durationUs = 5 * kSecond;
    callout.hasVideo = false;
    project.timeline.insertClip(1, callout);
    project.timeline.setTrackLocked(1, true);
    project.timeline.setTrackEnabled(0, false);
    project.timeline.setTrackName(1, QStringLiteral("Titles"));
    project.clipBin = {mediaPath};
    project.groups = {ClipBinGroup{QStringLiteral("Interviews"), {mediaPath}, true}};
    return project;
}

} // namespace

class ProjectFileTest : public QObject {
    Q_OBJECT

private slots:
    void savesAndLoadsTheWholeEdit() {
        QTemporaryDir directory;
        const QString media = directory.filePath(QStringLiteral("media/phone.mp4"));
        const QString path = directory.filePath(QStringLiteral("demo.cfproj"));
        const ProjectData saved = sampleProject(media);

        QCOMPARE(ProjectFile::save(path, saved), QString());
        QString error;
        const auto loaded = ProjectFile::load(path, error);

        QVERIFY2(loaded.has_value(), qPrintable(error));
        QCOMPARE(loaded->timeline.canvasSize(), QSize(1080, 1920));
        QCOMPARE(loaded->timeline.background(), QColor(0x12, 0x34, 0x56));
        QCOMPARE(loaded->timeline.trackCount(), 2);
        QVERIFY(loaded->timeline.track(1).locked);
        const Clip& video = loaded->timeline.track(0).clips.at(0);
        QCOMPARE(video.sourceInUs, kSecond);
        QCOMPARE(video.durationUs, 4 * kSecond);
        QCOMPARE(QDir::cleanPath(video.mediaPath), QDir::cleanPath(media));
        QCOMPARE(video.audio, saved.timeline.track(0).clips.at(0).audio);
        QCOMPARE(loaded->timeline.track(1).clips.at(0).kind, ClipKind::Callout);
        QCOMPARE(loaded->timeline.track(1).clips.at(0).text, QStringLiteral("Hello"));
        const CalloutStyle& style = loaded->timeline.track(1).clips.at(0).callout;
        QCOMPARE(style.shape, CalloutShape::Ellipse);
        QCOMPARE(style.rect, QRectF(0.1, 0.2, 0.3, 0.4));
        QCOMPARE(style.fillColor, QColor(10, 20, 30, 40));
        QVERIFY(!style.shadow);
        QVERIFY(!style.gradient);
        QCOMPARE(style.tail, QPointF(0.75, 1.5));
        QVERIFY(!loaded->timeline.track(0).enabled);
        QCOMPARE(loaded->timeline.trackName(1), QStringLiteral("Titles"));
        QCOMPARE(loaded->timeline.trackName(0), QStringLiteral("Track 1"));
        QCOMPARE(loaded->clipBin.size(), 1);
        QCOMPARE(loaded->groups.size(), 1);
        QCOMPARE(loaded->groups.at(0).name, QStringLiteral("Interviews"));
        QVERIFY(loaded->groups.at(0).collapsed);
        QCOMPARE(QDir::cleanPath(loaded->groups.at(0).paths.at(0)), QDir::cleanPath(media));
    }

    void findsMediaNextToAMovedProject() {
        QTemporaryDir first;
        QTemporaryDir second;
        QDir(first.path()).mkpath(QStringLiteral("media"));
        QDir(second.path()).mkpath(QStringLiteral("media"));
        QVERIFY(QFile(first.filePath(QStringLiteral("media/phone.mp4"))).open(QIODevice::WriteOnly));
        QVERIFY(QFile(second.filePath(QStringLiteral("media/phone.mp4"))).open(QIODevice::WriteOnly));
        const QString original = first.filePath(QStringLiteral("demo.cfproj"));
        QCOMPARE(ProjectFile::save(original, sampleProject(first.filePath(QStringLiteral("media/phone.mp4")))), QString());
        const QString moved = second.filePath(QStringLiteral("demo.cfproj"));
        QVERIFY(QFile::copy(original, moved));

        QString error;
        const auto loaded = ProjectFile::load(moved, error);

        QVERIFY2(loaded.has_value(), qPrintable(error));
        QCOMPARE(QDir::cleanPath(loaded->timeline.track(0).clips.at(0).mediaPath),
                 QDir::cleanPath(second.filePath(QStringLiteral("media/phone.mp4"))));
    }

    void rejectsAFileThatIsNotAProject() {
        QTemporaryDir directory;
        const QString path = directory.filePath(QStringLiteral("notes.cfproj"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{\"hello\": 1}");
        file.close();

        QString error;
        QVERIFY(!ProjectFile::load(path, error).has_value());
        QVERIFY(error.contains(QStringLiteral("not a SillyClipforge project")));
    }
};

QTEST_GUILESS_MAIN(ProjectFileTest)
#include "ProjectFile.test.moc"
