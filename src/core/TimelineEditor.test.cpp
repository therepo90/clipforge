#include "core/TimelineEditor.h"

#include "core/AudioEnvelope.h"
#include "core/Callouts.h"

#include <QSignalSpy>
#include <QTest>

using namespace clipforge;

namespace {

constexpr std::int64_t kSecond = 1'000'000;

MediaInfo video(std::int64_t durationUs) {
    MediaInfo media;
    media.path = QStringLiteral("C:/media/demo.mp4");
    media.durationUs = durationUs;
    media.video = VideoStreamInfo{1280, 720, 30.0, QStringLiteral("h264")};
    media.audio = AudioStreamInfo{48000, 2, QStringLiteral("aac")};
    return media;
}

} // namespace

class TimelineEditorTest : public QObject {
    Q_OBJECT

private slots:
    void setsTheEditingDimensionsAndBackgroundInOneUndoStep() {
        TimelineEditor editor;
        editor.addMedia(video(4 * kSecond), 0, 0);

        editor.setEditingDimensions({1081, 1919}, Qt::white);

        QCOMPARE(editor.timeline().canvasSize(), QSize(1082, 1920));
        QCOMPARE(editor.timeline().background(), QColor(Qt::white));
        editor.undo();
        QCOMPARE(editor.timeline().canvasSize(), QSize(1280, 720));
        QCOMPARE(editor.timeline().background(), QColor(Qt::black));
    }

    void keepsCalloutsOnThePictureWhenTheCanvasChangesShape() {
        TimelineEditor editor;
        editor.addMedia(video(4 * kSecond), 0, 0);  // 1280×720 canvas
        CalloutStyle style = Callouts::defaults(CalloutShape::Rectangle);
        style.rect = {0.5, 0.5, 0.25, 0.25};  // 320×180 px from the centre to the lower right
        style.fontSize = 0.1;                  // 72 px
        const ClipId id = editor.addCallout(style, QStringLiteral("Box"));

        // A 720×1280 canvas fits the old 1280×720 picture at 0.5625 scale in its middle.
        editor.setEditingDimensions({720, 1280}, Qt::black);

        const CalloutStyle& moved = editor.timeline().clip(id)->callout;
        QCOMPARE(moved.rect.x() * 720, 360.0);
        QCOMPARE(moved.rect.y() * 1280, 640.0);
        QVERIFY(std::abs(moved.rect.width() * 720 - 180.0) < 0.01);
        QVERIFY(std::abs(moved.rect.height() * 1280 - 101.25) < 0.01);
        QVERIFY(std::abs(moved.fontSize * 1280 - 40.5) < 0.01);
    }

    void putsCalloutsBackWhenTheCanvasGoesBackToItsShape() {
        TimelineEditor editor;
        editor.addMedia(video(4 * kSecond), 0, 0);  // 1280×720 picture and canvas
        CalloutStyle style = Callouts::defaults(CalloutShape::Rectangle);
        style.rect = {0.1, 0.2, 0.3, 0.4};
        const ClipId id = editor.addCallout(style, QStringLiteral("Box"));

        editor.setEditingDimensions({720, 1280}, Qt::black, {1280, 720});
        editor.setEditingDimensions({1280, 720}, Qt::black, {1280, 720});

        const QRectF back = editor.timeline().clip(id)->callout.rect;
        QVERIFY2(std::abs(back.x() - 0.1) < 1e-6 && std::abs(back.width() - 0.3) < 1e-6 && std::abs(back.height() - 0.4) < 1e-6,
                 qPrintable(QStringLiteral("%1 %2 %3 %4").arg(back.x()).arg(back.y()).arg(back.width()).arg(back.height())));
    }

    void raisesTheVolumeOfTheSelectedClipAndUndoesIt() {
        TimelineEditor editor;
        const ClipId id = editor.addMedia(video(4 * kSecond), 0, 0);

        QVERIFY(editor.changeVolume({id}, {}, AudioEnvelope::kVolumeUpFactor));

        QCOMPARE(AudioEnvelope::volumeAt(editor.timeline().clip(id)->audio.points, 2 * kSecond), 1.25);
        editor.undo();
        QVERIFY(editor.timeline().clip(id)->audio.points.isEmpty());
    }

    void silencesOnlyThePlayheadSelectionInSourceTime() {
        TimelineEditor editor;
        const ClipId id = editor.addMedia(video(10 * kSecond), 0, 2 * kSecond);

        // Timeline 4–6 s is 2–4 s into the media.
        QVERIFY(editor.silenceAudio({}, {4 * kSecond, 6 * kSecond}));

        const QVector<AudioPoint>& points = editor.timeline().clip(id)->audio.points;
        QCOMPARE(AudioEnvelope::volumeAt(points, 3 * kSecond), 0.0);
        QCOMPARE(AudioEnvelope::volumeAt(points, kSecond), 1.0);
    }

    void fadesAWholeClipInOverItsFirstSecond() {
        TimelineEditor editor;
        const ClipId id = editor.addMedia(video(4 * kSecond), 0, 0);

        editor.fadeAudio({id}, {}, true);

        const QVector<AudioPoint>& points = editor.timeline().clip(id)->audio.points;
        QCOMPARE(AudioEnvelope::volumeAt(points, 0), 0.0);
        QCOMPARE(AudioEnvelope::volumeAt(points, kSecond / 2), 0.5);
        QCOMPARE(AudioEnvelope::volumeAt(points, 2 * kSecond), 1.0);
    }

    void keepsThePlayheadSelectionWhenPlaybackMovesThePlayhead() {
        TimelineEditor editor;
        editor.addMedia(video(4 * kSecond), 0, 0);
        editor.setRangeOut(3 * kSecond);
        editor.setRangeIn(kSecond);

        editor.movePlayhead(2 * kSecond);

        QCOMPARE(editor.playheadUs(), 2 * kSecond);
        QCOMPARE(editor.range().startUs, kSecond);
        QCOMPARE(editor.range().endUs, 3 * kSecond);
    }

    void collapsesThePlayheadSelectionWhenThePlayheadIsSet() {
        TimelineEditor editor;
        editor.addMedia(video(4 * kSecond), 0, 0);
        editor.setRangeOut(3 * kSecond);

        editor.setPlayhead(2 * kSecond);

        QVERIFY(editor.range().isEmpty());
    }

    void changesNothingWithoutClipsOrRange() {
        TimelineEditor editor;
        editor.addMedia(video(4 * kSecond), 0, 0);
        const quint64 revision = editor.revision();

        QVERIFY(!editor.changeVolume({}, {}, AudioEnvelope::kVolumeUpFactor));
        QCOMPARE(editor.revision(), revision);
    }

    void keepsAudioPointsWithTheirSoundWhenSplit() {
        TimelineEditor editor;
        const ClipId id = editor.addMedia(video(4 * kSecond), 0, 0);
        editor.setAudioPoints(id, {{3 * kSecond, 0.25}});
        editor.setPlayhead(2 * kSecond);
        editor.selectClip(id, SelectMode::Replace);

        editor.split();

        for (const ClipId part : editor.timeline().clipIds()) {
            QCOMPARE(editor.timeline().clip(part)->audio.points.first().sourceUs, 3 * kSecond);
        }
    }

    void addsAndRemovesAnAudioPointOnTheLine() {
        TimelineEditor editor;
        const ClipId id = editor.addMedia(video(4 * kSecond), 0, kSecond);

        editor.addAudioPoint(id, 2 * kSecond);
        QCOMPARE(editor.timeline().clip(id)->audio.points, (QVector<AudioPoint>{{kSecond, 1.0}}));
        editor.removeAudioPoint(id, 0);

        QVERIFY(editor.timeline().clip(id)->audio.points.isEmpty());
    }

    void setsLevelingAndNoiseRemovalOnClipsWithSound() {
        TimelineEditor editor;
        const ClipId id = editor.addMedia(video(4 * kSecond), 0, 0);

        editor.setVolumeLeveling({id}, VolumeLeveling::High);
        editor.setNoiseRemoval({id}, true, 0.8);

        QCOMPARE(editor.timeline().clip(id)->audio.leveling, VolumeLeveling::High);
        QVERIFY(editor.timeline().clip(id)->audio.noiseRemoval);
        QCOMPARE(editor.timeline().clip(id)->audio.noiseSensitivity, 0.8);
    }

    void addsMediaAtThePlayheadAndSelectsIt() {
        TimelineEditor editor;
        editor.setPlayhead(2 * kSecond);

        const ClipId id = editor.addMediaAtPlayhead(video(5 * kSecond));

        QCOMPARE(editor.timeline().clip(id)->startUs, 2 * kSecond);
        QCOMPARE(editor.timeline().clip(id)->name, QStringLiteral("demo"));
        QVERIFY(editor.selection().contains(id));
    }

    void putsMediaOnANewTrackWhenTheDropPlaceIsTaken() {
        TimelineEditor editor;
        editor.addMedia(video(5 * kSecond), 0, 0);

        const ClipId id = editor.addMedia(video(5 * kSecond), 0, 2 * kSecond);

        QCOMPARE(editor.timeline().trackOf(id), 1);
    }

    void splitsOnlySelectedClips() {
        TimelineEditor editor;
        const ClipId lower = editor.addMedia(video(10 * kSecond), 0, 0);
        const ClipId upper = editor.addMedia(video(10 * kSecond), 1, 0);
        editor.selectClip(upper, SelectMode::Replace);
        editor.setPlayhead(4 * kSecond);

        editor.split();

        QCOMPARE(editor.timeline().track(1).clips.size(), 2);
        QCOMPARE(editor.timeline().clip(lower)->durationUs, 10 * kSecond);
    }

    void splitsEveryTrackWhenNothingIsSelected() {
        TimelineEditor editor;
        editor.addMedia(video(10 * kSecond), 0, 0);
        editor.addMedia(video(10 * kSecond), 1, 0);
        editor.clearSelection();
        editor.setPlayhead(4 * kSecond);

        editor.split();

        QCOMPARE(editor.timeline().track(0).clips.size(), 2);
        QCOMPARE(editor.timeline().track(1).clips.size(), 2);
    }

    void deleteLeavesAGapAndCutClosesIt() {
        TimelineEditor deleting;
        deleting.addMedia(video(4 * kSecond), 0, 0);
        const ClipId deletedNeighbour = deleting.addMedia(video(4 * kSecond), 0, 4 * kSecond);
        TimelineEditor cutting;
        const ClipId cut = cutting.addMedia(video(4 * kSecond), 0, 0);
        const ClipId cutNeighbour = cutting.addMedia(video(4 * kSecond), 0, 4 * kSecond);
        deleting.selectClip(deleting.timeline().track(0).clips.at(0).id, SelectMode::Replace);
        cutting.selectClip(cut, SelectMode::Replace);

        deleting.deleteSelection();
        cutting.cut();

        QCOMPARE(deleting.timeline().clip(deletedNeighbour)->startUs, 4 * kSecond);
        QCOMPARE(cutting.timeline().clip(cutNeighbour)->startUs, 0);
    }

    void cutsThePlayheadSelectionAcrossTracks() {
        TimelineEditor editor;
        editor.addMedia(video(10 * kSecond), 0, 0);
        editor.addMedia(video(10 * kSecond), 1, 0);
        editor.setPlayhead(2 * kSecond);
        editor.setRangeOut(5 * kSecond);

        editor.cut();

        QCOMPARE(editor.timeline().durationUs(), 7 * kSecond);
        QCOMPARE(editor.range().isEmpty(), true);
        QCOMPARE(editor.playheadUs(), 2 * kSecond);
    }

    void pastesAtThePlayhead() {
        TimelineEditor editor;
        const ClipId id = editor.addMedia(video(3 * kSecond), 0, 0);
        editor.selectClip(id, SelectMode::Replace);
        editor.copy();
        editor.setPlayhead(5 * kSecond);

        editor.paste();

        QCOMPARE(editor.timeline().track(0).clips.size(), 2);
        QCOMPARE(editor.timeline().track(0).clips.at(1).startUs, 5 * kSecond);
    }

    void pastesOnANewTrackWhenThePlaceIsTaken() {
        TimelineEditor editor;
        const ClipId id = editor.addMedia(video(3 * kSecond), 0, 0);
        editor.selectClip(id, SelectMode::Replace);
        editor.copy();
        editor.setPlayhead(kSecond);

        editor.paste();

        QCOMPARE(editor.timeline().trackCount(), 2);
        QCOMPARE(editor.timeline().track(1).clips.at(0).startUs, kSecond);
    }

    void undoesAndRedoesAnEdit() {
        TimelineEditor editor;
        const ClipId id = editor.addMedia(video(10 * kSecond), 0, 0);
        editor.selectClip(id, SelectMode::Replace);
        editor.setPlayhead(4 * kSecond);
        editor.split();

        editor.undo();
        QCOMPARE(editor.timeline().track(0).clips.size(), 1);

        editor.redo();
        QCOMPARE(editor.timeline().track(0).clips.size(), 2);
    }

    void movesClipsInTimeAndBetweenTracks() {
        TimelineEditor editor;
        const ClipId id = editor.addMedia(video(2 * kSecond), 0, 0);
        editor.addTrack();

        QVERIFY(editor.moveClips({id}, 1, 3 * kSecond, false));

        QCOMPARE(editor.timeline().trackOf(id), 1);
        QCOMPARE(editor.timeline().clip(id)->startUs, 3 * kSecond);
    }

    void refusesAMoveOntoAnotherClip() {
        TimelineEditor editor;
        const ClipId first = editor.addMedia(video(2 * kSecond), 0, 0);
        editor.addMedia(video(2 * kSecond), 0, 4 * kSecond);

        QVERIFY(!editor.moveClips({first}, 0, 3 * kSecond, false));
        QCOMPARE(editor.timeline().clip(first)->startUs, 0);
    }

    void checksAMoveWithoutCommittingIt() {
        TimelineEditor editor;
        const ClipId id = editor.addMedia(video(2 * kSecond), 0, 0);

        QVERIFY(editor.moveClips({id}, 0, kSecond, false, false));
        QCOMPARE(editor.timeline().clip(id)->startUs, 0);
    }

    void rippleMoveTakesLaterClipsAlong() {
        TimelineEditor editor;
        const ClipId first = editor.addMedia(video(2 * kSecond), 0, 0);
        const ClipId second = editor.addMedia(video(2 * kSecond), 0, 3 * kSecond);

        QVERIFY(editor.moveClips({first}, 0, kSecond, true));

        QCOMPARE(editor.timeline().clip(first)->startUs, kSecond);
        QCOMPARE(editor.timeline().clip(second)->startUs, 4 * kSecond);
    }

    void trimsAClipEnd() {
        TimelineEditor editor;
        const ClipId id = editor.addMedia(video(10 * kSecond), 0, 0);

        QVERIFY(editor.trimClip(id, ClipEdge::End, 6 * kSecond, false));

        QCOMPARE(editor.timeline().clip(id)->durationUs, 6 * kSecond);
    }

    void rippleTrimPullsLaterClipsIn() {
        TimelineEditor editor;
        const ClipId first = editor.addMedia(video(10 * kSecond), 0, 0);
        const ClipId second = editor.addMedia(video(2 * kSecond), 0, 10 * kSecond);

        QVERIFY(editor.trimClip(first, ClipEdge::Start, 3 * kSecond, true));

        QCOMPARE(editor.timeline().clip(first)->startUs, 0);
        QCOMPARE(editor.timeline().clip(first)->sourceInUs, 3 * kSecond);
        QCOMPARE(editor.timeline().clip(second)->startUs, 7 * kSecond);
    }

    void stepsByEditingFrames() {
        TimelineEditor editor;

        editor.stepFrames(30);

        QCOMPARE(editor.playheadUs(), kSecond);
    }

    void keepsThePlayheadSelectionWhenStepping() {
        TimelineEditor editor;
        editor.setPlayhead(kSecond);
        editor.extendRange(30);

        editor.stepFrames(-15);

        QCOMPARE(editor.range().startUs, kSecond);
        QCOMPARE(editor.range().endUs, 2 * kSecond);
        QCOMPARE(editor.playheadUs(), 3 * kSecond / 2);
    }

    void movesTheInAndOutHandles() {
        TimelineEditor editor;
        editor.setPlayhead(kSecond);

        editor.extendRange(-30);
        editor.extendRange(60);

        QCOMPARE(editor.range().startUs, 0);
        QCOMPARE(editor.range().endUs, 3 * kSecond);
    }

    void jumpsBetweenClipStarts() {
        TimelineEditor editor;
        editor.addMedia(video(2 * kSecond), 0, 0);
        editor.addMedia(video(2 * kSecond), 0, 5 * kSecond);
        editor.setPlayhead(kSecond);

        editor.jumpToAdjacentClip(true, false);
        QCOMPARE(editor.playheadUs(), 5 * kSecond);

        editor.jumpToAdjacentClip(true, false);
        QCOMPARE(editor.playheadUs(), 7 * kSecond);
    }

    void ignoresClipsOnLockedTracks() {
        TimelineEditor editor;
        const ClipId id = editor.addMedia(video(10 * kSecond), 0, 0);
        editor.setTrackLocked(0, true);
        editor.setPlayhead(4 * kSecond);

        editor.selectAll();
        editor.split();

        QVERIFY(editor.selection().isEmpty());
        QCOMPARE(editor.timeline().clip(id)->durationUs, 10 * kSecond);
    }

    void takesTheCanvasSizeFromTheFirstVideo() {
        TimelineEditor editor;
        MediaInfo portrait = video(5 * kSecond);
        portrait.video->width = 1080;
        portrait.video->height = 1920;

        editor.addMedia(portrait, 0, 0);
        editor.addMedia(video(5 * kSecond), 0, 5 * kSecond);

        QCOMPARE(editor.timeline().canvasSize(), QSize(1080, 1920));
    }

    void addsACalloutAboveTheVideoAtThePlayhead() {
        TimelineEditor editor;
        editor.addMedia(video(10 * kSecond), 0, 0);
        editor.setPlayhead(2 * kSecond);

        const ClipId id = editor.addCallout(QStringLiteral("Hello"));

        QCOMPARE(editor.timeline().trackOf(id), 1);
        QCOMPARE(editor.timeline().clip(id)->startUs, 2 * kSecond);
        QCOMPARE(editor.timeline().clip(id)->durationUs, TimelineEditor::kDefaultCalloutDurationUs);
        QCOMPARE(editor.timeline().calloutsAt(3 * kSecond).size(), 1);
        // The preview still shows the video under the callout.
        QVERIFY(editor.timeline().videoClipAt(3 * kSecond)->clip.kind == ClipKind::Media);
    }

    void changesACalloutsTextUndoably() {
        TimelineEditor editor;
        const ClipId id = editor.addCallout(QStringLiteral("Hello"));

        editor.setCalloutText(id, QStringLiteral("Bye"));
        QCOMPARE(editor.timeline().clip(id)->text, QStringLiteral("Bye"));

        editor.undo();
        QCOMPARE(editor.timeline().clip(id)->text, QStringLiteral("Hello"));
    }

    void leavesADisabledTrackOutOfTheScene() {
        TimelineEditor editor;
        editor.addMedia(video(10 * kSecond), 0, 0);
        const ClipId upper = editor.addMedia(video(10 * kSecond), 1, 0);
        editor.addCallout(QStringLiteral("Hi"));

        editor.setTrackEnabled(1, false);

        QVERIFY(editor.timeline().videoClipAt(kSecond)->clip.id != upper);
        QCOMPARE(editor.timeline().calloutsAt(kSecond).size(), 1);
        editor.setTrackEnabled(2, false);
        QCOMPARE(editor.timeline().calloutsAt(kSecond).size(), 0);
    }

    void changesACalloutsLookInOneUndoStep() {
        TimelineEditor editor;
        const ClipId id = editor.addCallout(Callouts::defaults(CalloutShape::Rectangle), QStringLiteral("Box"));
        CalloutStyle moved = editor.timeline().clip(id)->callout;
        moved.rect.moveTo(0.05, 0.05);
        moved.fillColor = Qt::red;

        editor.setCalloutStyle(id, moved);
        QCOMPARE(editor.timeline().clip(id)->callout.rect.topLeft(), QPointF(0.05, 0.05));

        editor.undo();
        QCOMPARE(editor.timeline().clip(id)->callout.rect, Callouts::defaults(CalloutShape::Rectangle).rect);
    }

    void namesEffectsByTheirTool() {
        TimelineEditor editor;

        const ClipId id = editor.addCallout(Callouts::defaults(CalloutShape::Blur), QStringLiteral("ignored"));

        QCOMPARE(editor.timeline().clip(id)->name, QStringLiteral("Blur"));
        QVERIFY(editor.timeline().clip(id)->text.isEmpty());
    }

    void announcesChanges() {
        TimelineEditor editor;
        QSignalSpy changed(&editor, &TimelineEditor::changed);

        editor.setPlayhead(kSecond);

        QCOMPARE(changed.count(), 1);
    }

    void insertsATrackBelowAndMovesTheOthersUp() {
        TimelineEditor editor;
        const ClipId id = editor.addMedia(video(2 * kSecond), 0, 0);

        editor.insertTrack(0);

        QCOMPARE(editor.timeline().trackCount(), 2);
        QCOMPARE(editor.timeline().trackOf(id), 1);
        editor.undo();
        QCOMPARE(editor.timeline().trackOf(id), 0);
    }

    void removesATrackWithItsClipsInOneUndoStep() {
        TimelineEditor editor;
        editor.addMedia(video(2 * kSecond), 0, 0);
        const ClipId upper = editor.addMedia(video(2 * kSecond), 1, 0);

        editor.removeTrack(1);

        QCOMPARE(editor.timeline().trackCount(), 1);
        QVERIFY(editor.timeline().clip(upper) == nullptr);
        editor.undo();
        QVERIFY(editor.timeline().clip(upper) != nullptr);
    }

    void keepsOneTrackWhenTheLastIsRemoved() {
        TimelineEditor editor;
        editor.addMedia(video(2 * kSecond), 0, 0);

        editor.removeTrack(0);

        QCOMPARE(editor.timeline().trackCount(), 1);
        QVERIFY(editor.timeline().clipIds().isEmpty());
    }

    void removesOnlyEmptyTracks() {
        TimelineEditor editor;
        editor.addTrack();
        editor.addTrack();
        const ClipId id = editor.addMedia(video(2 * kSecond), 1, 0);

        editor.removeEmptyTracks();

        QCOMPARE(editor.timeline().trackCount(), 1);
        QCOMPARE(editor.timeline().trackOf(id), 0);
    }

    void renamesATrack() {
        TimelineEditor editor;

        editor.renameTrack(0, QStringLiteral("  Voice  "));

        QCOMPARE(editor.timeline().trackName(0), QStringLiteral("Voice"));
        editor.undo();
        QCOMPARE(editor.timeline().trackName(0), QStringLiteral("Track 1"));
    }

    void selectsSeveralClipsButNotLockedOnes() {
        TimelineEditor editor;
        const ClipId first = editor.addMedia(video(2 * kSecond), 0, 0);
        const ClipId second = editor.addMedia(video(2 * kSecond), 0, 3 * kSecond);
        const ClipId locked = editor.addMedia(video(2 * kSecond), 1, 0);
        editor.setTrackLocked(1, true);

        editor.setSelection({first, second, locked});

        QCOMPARE(editor.selection(), (QSet<ClipId>{first, second}));
        editor.selectTrack(0);
        QCOMPARE(editor.selection(), (QSet<ClipId>{first, second}));
    }
};

QTEST_GUILESS_MAIN(TimelineEditorTest)
#include "TimelineEditor.test.moc"
