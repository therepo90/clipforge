#pragma once

#include "core/TimelineModels.h"

#include <QColor>

#include <QSize>

#include <optional>

namespace clipforge {

// The edit itself: tracks and the clips placed on them. Pure data with checked operations; every operation
// that would overlap clips or reach outside the media returns false / 0 and changes nothing.
// Track 0 is the bottom track; higher tracks are drawn above and cover the ones below in the preview.
class Timeline final {
public:
    // Stills (images) have no duration of their own.
    static constexpr std::int64_t kDefaultStillDurationUs = 5'000'000;

    Timeline();

    // The editing dimensions: the size of the canvas everything is composed on and produced at.
    // Empty until the first video is added, which then sets it (as the reference editor does).
    QSize canvasSize() const { return m_canvasSize; }
    void setCanvasSize(QSize size) { m_canvasSize = size; }
    // What shows on the canvas where no video covers it (around a video of another shape, or with no video).
    QColor background() const { return m_background; }
    void setBackground(const QColor& color) { m_background = color; }

    int trackCount() const { return static_cast<int>(m_tracks.size()); }
    const Track& track(int index) const { return m_tracks.at(index); }

    // Adds a track on top; returns its index.
    int addTrack();
    // An empty track at index (0 = bottom); the tracks from index up move one up.
    void insertTrack(int index);
    // Removes the track with its clips. The last track is only emptied: a timeline always has one.
    void removeTrack(int index);
    void setTrackName(int index, const QString& name);
    // "Track N" unless the user named it.
    QString trackName(int index) const;
    void setTrackLocked(int index, bool locked);
    void setTrackEnabled(int index, bool enabled);

    // Whether [startUs, startUs + durationUs) is free on the track (ignoring one clip).
    bool fits(int track, std::int64_t startUs, std::int64_t durationUs, ClipId ignore = 0) const;

    // Places a new clip and gives it an id; 0 if it does not fit.
    ClipId insertClip(int track, Clip clip);
    // Places a clip that already has an id (moves, undo of a removal).
    bool placeClip(int track, const Clip& clip);
    bool removeClip(ClipId id);
    bool moveClip(ClipId id, int track, std::int64_t startUs);
    // Splits at a position strictly inside the clip; returns the id of the right part, 0 otherwise.
    ClipId splitClip(ClipId id, std::int64_t atUs);
    // New timeline bounds of the clip; the source in-point follows the start.
    bool trimClip(ClipId id, std::int64_t startUs, std::int64_t endUs);
    // Replaces a clip's volume line and audio enhancements; false for an unknown clip.
    bool setClipAudio(ClipId id, const ClipAudio& audio);

    // Removes what lies in the range on unlocked tracks, cutting clips at its edges. With closeGap, what
    // follows moves left by the range's length (Cut); without, a gap stays (Delete).
    void removeRange(TimeRange range, bool closeGap);
    // The parts of clips inside the range on unlocked tracks, starts relative to the range start.
    QVector<ClipboardItem> copyRange(TimeRange range) const;
    // Moves clips of the track that start at or after fromUs; used by ripple edits. False if they would
    // collide or start before 0.
    bool shiftClips(int track, std::int64_t fromUs, std::int64_t deltaUs);

    const Clip* clip(ClipId id) const;
    int trackOf(ClipId id) const;
    QVector<ClipId> clipIds() const;
    // The video shown at a position: the top enabled track's. Disabled tracks are left out of the scene.
    std::optional<ClipAt> videoClipAt(std::int64_t positionUs) const;
    // Callouts visible at a position on enabled tracks, bottom track first (drawing order).
    QVector<Clip> calloutsAt(std::int64_t positionUs) const;
    // Start of every clip, sorted, without duplicates.
    QVector<std::int64_t> clipStarts() const;
    // Start and end of every clip, for snapping.
    QVector<std::int64_t> clipEdges(ClipId ignore = 0) const;
    // End of the latest clip on any track.
    std::int64_t durationUs() const;

private:
    Clip* find(ClipId id, int* trackIndex = nullptr);
    void sortTrack(int index);

    QVector<Track> m_tracks;
    ClipId m_nextId = 1;
    QSize m_canvasSize;
    QColor m_background{Qt::black};
};

} // namespace clipforge
