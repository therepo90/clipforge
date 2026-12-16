#pragma once

#include "core/EditHistory.h"
#include "core/Timeline.h"
#include "media/MediaModels.h"

#include <QObject>
#include <QSet>

#include <functional>

namespace clipforge {

// Everything the user does to the timeline, with the rules of the reference editor (docs/camtasia8-behaviour.md):
// selection, the playhead and its in/out selection, clipboard, undo. Widgets call these methods and repaint
// on changed().
class TimelineEditor final : public QObject {
    Q_OBJECT

public:
    // The editing frame rate: stepping, the ruler and the time display count frames at this rate.
    static constexpr int kFramesPerSecond = 30;
    // How long a new callout stays on screen (the reference editor's default).
    static constexpr std::int64_t kDefaultCalloutDurationUs = 5'000'000;

    explicit TimelineEditor(QObject* parent = nullptr);

    const Timeline& timeline() const { return m_timeline; }
    // Grows with every change to the timeline (not to the selection or playhead); a saved project remembers it
    // to know whether there are unsaved changes.
    quint64 revision() const { return m_revision; }
    // Replaces the edit (New, Open): history, selection and playhead start over.
    void loadTimeline(const Timeline& timeline);
    const QSet<ClipId>& selection() const { return m_selection; }
    std::int64_t playheadUs() const { return m_playheadUs; }
    // The playhead selection between the green (in) and red (out) handles; empty when they meet.
    TimeRange range() const { return {m_inUs, m_outUs}; }

    // The clip a media file becomes on the timeline (whole file; stills get the default still length).
    static Clip clipFor(const MediaInfo& media);

    // Media. track == trackCount() adds a track on top; if the clip does not fit there, it goes on a new top
    // track. Returns the new clip's id.
    ClipId addMedia(const MediaInfo& media, int track, std::int64_t startUs);
    ClipId addMediaAtPlayhead(const MediaInfo& media);
    // A text callout at the playhead (Callouts tab, key C), on the lowest track above Track 1 where it fits.
    ClipId addCallout(const QString& text);
    // A callout of any tool with its look; text is ignored by the effects without text.
    ClipId addCallout(const CalloutStyle& style, const QString& text);
    void setCalloutText(ClipId id, const QString& text);
    // Changes a callout's look or place; one undo step.
    void setCalloutStyle(ClipId id, const CalloutStyle& style);
    // Editing dimensions: the canvas size (made even, 16..8192) and the background colour. One undo step. Callouts
    // move and scale with the picture, whose shape is `picture` (the first video's size; empty = the old canvas).
    void setEditingDimensions(QSize size, const QColor& background, QSize picture = {});
    void addTrack();
    // Track context menu: Insert track above/below, Remove track, Remove all empty tracks, Rename. Undoable.
    void insertTrack(int index);
    void removeTrack(int index);
    void removeEmptyTracks();
    void renameTrack(int index, const QString& name);
    void setTrackLocked(int track, bool locked);
    // A disabled track stays on the timeline but takes no part in the preview, the sound or Produce.
    void setTrackEnabled(int track, bool enabled);

    // Selection.
    void selectClip(ClipId id, SelectMode mode);
    void clearSelection();
    void selectAll();
    // Exactly these clips (a rubber-band selection); clips on locked tracks are left out.
    void setSelection(const QSet<ClipId>& ids);
    // Every clip on the track.
    void selectTrack(int track);
    void selectAdjacentClip(bool next);

    // Playhead.
    // Moves the playhead there; the playhead selection collapses onto it (a click or a seek).
    void setPlayhead(std::int64_t positionUs);
    // Moves the playhead and keeps the playhead selection (playback runs through it).
    void movePlayhead(std::int64_t positionUs);
    void setRangeIn(std::int64_t positionUs);
    void setRangeOut(std::int64_t positionUs);
    void stepFrames(int frames);
    // Shift+arrows: moves the in handle (frames < 0) left or the out handle (frames > 0) right, and back.
    void extendRange(int frames);
    void jumpToStart(bool select);
    void jumpToEnd(bool select);
    void jumpToAdjacentClip(bool next, bool select);

    // Edits.
    void split();
    void splitAll();
    void deleteSelection();
    void cut();
    void copy();
    void paste();
    // Moves clips by whole tracks and time. With ripple, later clips on their tracks move along.
    // With commit == false only checks whether the move is possible.
    bool moveClips(const QSet<ClipId>& ids, int trackDelta, std::int64_t timeDeltaUs, bool ripple, bool commit = true);
    // Drags one edge of a clip to positionUs. With ripple, later clips on the track follow the change.
    bool trimClip(ClipId id, ClipEdge edge, std::int64_t positionUs, bool ripple, bool commit = true);

    // Audio tab. Each edit works on the clips with sound among `clips` (empty = all clips with sound in `range`),
    // within `range` (empty = the whole clips); clips on locked tracks are left alone. They return false when there
    // was nothing to change. One undo step each.
    bool changeVolume(const QSet<ClipId>& clips, TimeRange range, double factor);
    bool fadeAudio(const QSet<ClipId>& clips, TimeRange range, bool fadeIn);
    bool silenceAudio(const QSet<ClipId>& clips, TimeRange range);
    // The audio points (dragged on the timeline's volume line, or set by an agent).
    void setAudioPoints(ClipId id, const QVector<AudioPoint>& points);
    // A point on the volume line at a timeline position, at the volume the line has there.
    void addAudioPoint(ClipId id, std::int64_t positionUs);
    void removeAudioPoint(ClipId id, int index);
    void removeAudioPoints(const QSet<ClipId>& clips);
    void setVolumeLeveling(const QSet<ClipId>& clips, VolumeLeveling leveling);
    void setNoiseRemoval(const QSet<ClipId>& clips, bool enabled, double sensitivity);
    // The clips the audio edits would change.
    QVector<ClipId> audioTargets(const QSet<ClipId>& clips, TimeRange range) const;
    // Where in its media a clip is at a timeline position.
    static std::int64_t sourceAt(const Clip& clip, std::int64_t positionUs) { return clip.sourceInUs + positionUs - clip.startUs; }

    void undo();
    void redo();
    bool canUndo() const { return m_history.canUndo(); }
    bool canRedo() const { return m_history.canRedo(); }
    bool hasClipboard() const { return !m_clipboard.isEmpty(); }

signals:
    void changed();

private:
    // Records the current state for undo, then switches to next.
    void commit(const Timeline& next);
    void pruneSelection();
    std::int64_t frameStepUs(std::int64_t fromUs, int frames) const;
    QVector<ClipboardItem> selectedClips() const;
    void splitTracks(bool onlySelected);
    bool isLocked(ClipId id) const;
    // Applies change(clip audio, from, to in source time) to each audio target; commits when anything changed.
    bool editAudio(const QSet<ClipId>& clips, TimeRange range,
                   const std::function<void(ClipAudio&, std::int64_t, std::int64_t)>& change);
    // Applies change to each clip with sound among ids that is not locked; commits when anything changed.
    void editClipAudio(const QSet<ClipId>& ids, const std::function<void(ClipAudio&)>& change);

    Timeline m_timeline;
    EditHistory m_history;
    QSet<ClipId> m_selection;
    QVector<ClipboardItem> m_clipboard;
    quint64 m_revision = 0;
    std::int64_t m_playheadUs = 0;
    std::int64_t m_inUs = 0;
    std::int64_t m_outUs = 0;
};

} // namespace clipforge
