#include "core/Timeline.h"

#include <QTest>

using namespace clipforge;

namespace {

constexpr std::int64_t kSecond = 1'000'000;

Clip clipAt(std::int64_t startUs, std::int64_t durationUs, std::int64_t mediaDurationUs = 0) {
    Clip clip;
    clip.mediaPath = QStringLiteral("a.mp4");
    clip.name = QStringLiteral("a");
    clip.startUs = startUs;
    clip.durationUs = durationUs;
    clip.mediaDurationUs = mediaDurationUs;
    return clip;
}

} // namespace

class TimelineTest : public QObject {
    Q_OBJECT

private slots:
    void startsWithOneEmptyTrack() {
        const Timeline timeline;

        QCOMPARE(timeline.trackCount(), 1);
        QCOMPARE(timeline.durationUs(), 0);
    }

    void givesInsertedClipsDistinctIds() {
        Timeline timeline;

        const ClipId first = timeline.insertClip(0, clipAt(0, kSecond));
        const ClipId second = timeline.insertClip(0, clipAt(kSecond, kSecond));

        QVERIFY(first != 0);
        QVERIFY(second != 0);
        QVERIFY(first != second);
    }

    void refusesOverlappingClips() {
        Timeline timeline;
        timeline.insertClip(0, clipAt(0, 2 * kSecond));

        const ClipId id = timeline.insertClip(0, clipAt(kSecond, kSecond));

        QCOMPARE(id, 0);
        QCOMPARE(timeline.track(0).clips.size(), 1);
    }

    void splitsAClipIntoTwoThatContinueTheSource() {
        Timeline timeline;
        const ClipId id = timeline.insertClip(0, clipAt(kSecond, 4 * kSecond, 10 * kSecond));

        const ClipId right = timeline.splitClip(id, 3 * kSecond);

        QVERIFY(right != 0);
        QCOMPARE(timeline.clip(id)->durationUs, 2 * kSecond);
        QCOMPARE(timeline.clip(right)->startUs, 3 * kSecond);
        QCOMPARE(timeline.clip(right)->sourceInUs, 2 * kSecond);
        QCOMPARE(timeline.clip(right)->durationUs, 2 * kSecond);
    }

    void doesNotSplitAtAClipEdge() {
        Timeline timeline;
        const ClipId id = timeline.insertClip(0, clipAt(kSecond, kSecond));

        QCOMPARE(timeline.splitClip(id, kSecond), 0);
        QCOMPARE(timeline.splitClip(id, 2 * kSecond), 0);
    }

    void trimsTheStartAndMovesTheSourceInPoint() {
        Timeline timeline;
        const ClipId id = timeline.insertClip(0, clipAt(0, 4 * kSecond, 4 * kSecond));

        QVERIFY(timeline.trimClip(id, kSecond, 4 * kSecond));

        QCOMPARE(timeline.clip(id)->sourceInUs, kSecond);
        QCOMPARE(timeline.clip(id)->durationUs, 3 * kSecond);
    }

    void doesNotTrimPastTheEndOfTheMedia() {
        Timeline timeline;
        const ClipId id = timeline.insertClip(0, clipAt(0, 4 * kSecond, 4 * kSecond));

        QVERIFY(!timeline.trimClip(id, 0, 5 * kSecond));
        QCOMPARE(timeline.clip(id)->durationUs, 4 * kSecond);
    }

    void stretchesStillsWithoutLimit() {
        Timeline timeline;
        const ClipId id = timeline.insertClip(0, clipAt(0, 5 * kSecond, 0));

        QVERIFY(timeline.trimClip(id, 0, 60 * kSecond));
    }

    void removesARangeAndLeavesAGap() {
        Timeline timeline;
        const ClipId id = timeline.insertClip(0, clipAt(0, 10 * kSecond, 10 * kSecond));

        timeline.removeRange({2 * kSecond, 5 * kSecond}, false);

        QCOMPARE(timeline.track(0).clips.size(), 2);
        QCOMPARE(timeline.clip(id)->endUs(), 2 * kSecond);
        QCOMPARE(timeline.track(0).clips.at(1).startUs, 5 * kSecond);
        QCOMPARE(timeline.track(0).clips.at(1).sourceInUs, 5 * kSecond);
    }

    void removesARangeAndClosesTheGap() {
        Timeline timeline;
        timeline.insertClip(0, clipAt(0, 10 * kSecond, 10 * kSecond));

        timeline.removeRange({2 * kSecond, 5 * kSecond}, true);

        QCOMPARE(timeline.track(0).clips.at(1).startUs, 2 * kSecond);
        QCOMPARE(timeline.durationUs(), 7 * kSecond);
    }

    void leavesLockedTracksAloneWhenRemovingARange() {
        Timeline timeline;
        timeline.insertClip(0, clipAt(0, 10 * kSecond));
        timeline.setTrackLocked(0, true);

        timeline.removeRange({2 * kSecond, 5 * kSecond}, true);

        QCOMPARE(timeline.track(0).clips.size(), 1);
        QCOMPARE(timeline.durationUs(), 10 * kSecond);
    }

    void copiesThePartsOfClipsInARange() {
        Timeline timeline;
        timeline.insertClip(0, clipAt(0, 10 * kSecond, 10 * kSecond));

        const auto items = timeline.copyRange({2 * kSecond, 5 * kSecond});

        QCOMPARE(items.size(), 1);
        QCOMPARE(items.at(0).clip.startUs, 0);
        QCOMPARE(items.at(0).clip.sourceInUs, 2 * kSecond);
        QCOMPARE(items.at(0).clip.durationUs, 3 * kSecond);
    }

    void refusesAShiftIntoAnEarlierClip() {
        Timeline timeline;
        timeline.insertClip(0, clipAt(0, 2 * kSecond));
        timeline.insertClip(0, clipAt(3 * kSecond, 2 * kSecond));

        QVERIFY(!timeline.shiftClips(0, 3 * kSecond, -2 * kSecond));
        QCOMPARE(timeline.track(0).clips.at(1).startUs, 3 * kSecond);
    }

    void showsTheTopVideoClipInThePreview() {
        Timeline timeline;
        timeline.insertClip(0, clipAt(0, 10 * kSecond));
        timeline.addTrack();
        Clip upper = clipAt(2 * kSecond, 2 * kSecond);
        upper.sourceInUs = kSecond;
        const ClipId upperId = timeline.insertClip(1, upper);

        const auto shown = timeline.videoClipAt(3 * kSecond);

        QVERIFY(shown.has_value());
        QCOMPARE(shown->clip.id, upperId);
        QCOMPARE(shown->sourceUs, 2 * kSecond);
    }

    void skipsAudioOnlyClipsInThePreview() {
        Timeline timeline;
        timeline.insertClip(0, clipAt(0, 10 * kSecond));
        timeline.addTrack();
        Clip audio = clipAt(0, 10 * kSecond);
        audio.hasVideo = false;
        timeline.insertClip(1, audio);

        QCOMPARE(timeline.videoClipAt(kSecond)->track, 0);
    }
};

QTEST_GUILESS_MAIN(TimelineTest)
#include "Timeline.test.moc"
