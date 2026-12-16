#pragma once

#include "core/TimelineModels.h"

#include <QSet>
#include <QWidget>

#include <cstdint>
#include <optional>

class QAction;
class QMenu;
class QToolButton;

namespace clipforge {

class ThumbnailCache;
class TimelineEditor;
class WaveformCache;

// Draws the ruler with the playhead and its green/red selection handles, the track headers and the clips,
// and turns mouse gestures into TimelineEditor calls (docs/camtasia8-behaviour.md, "Mouse on the timeline").
// Track 1 sits at the bottom and new tracks stack above it. Scrolls horizontally through setScrollX so the
// track headers stay in place.
class TimelineView final : public QWidget {
    Q_OBJECT

public:
    static constexpr const char* kMediaMimeType = "application/x-clipforge-media";

    explicit TimelineView(TimelineEditor& editor, QWidget* parent = nullptr);

    // Waveforms drawn on clips with audio; repaints as they become ready.
    void setWaveforms(const WaveformCache* waveforms);
    // Filmstrip frames drawn on video clips; repaints as they become ready.
    void setThumbnails(const ThumbnailCache* thumbnails);
    void setPixelsPerSecond(double pixelsPerSecond);
    // Snapping while dragging (Ctrl inverts it for one drag): to the edges of other clips and to the playhead.
    void setSnapping(bool enabled, bool toClipEdges, bool toPlayhead);
    double pixelsPerSecond() const { return m_pixelsPerSecond; }
    // A track's height: the tracks fill the panel's height (up to 320 px each) and grow as the timeline is zoomed in.
    int trackHeight() const;
    // The height from the zoom alone (base 96 px, up to 200 px zoomed in).
    int zoomTrackHeight() const;
    void setScrollX(int scrollX);
    int scrollX() const { return m_scrollX; }
    // Vertical scrolling of the tracks under the ruler, which stays in place: 0 shows the bottom track (Track 1),
    // larger values reveal the tracks above.
    void setScrollY(int scrollY);
    int scrollY() const { return m_scrollY; }
    int maxScrollY() const;

    // Audio editing (the Audio tab is open): clips with sound show their volume line with audio points to drag;
    // double-click the line adds a point. Moving and trimming clips works as usual away from the line.
    void setAudioMode(bool on);
    bool audioMode() const { return m_audioMode; }
    // Widget coordinates of a clip's volume line at a timeline position, and of one of its audio points (tests aim
    // with these).
    QPoint volumeLinePoint(ClipId id, std::int64_t positionUs) const;
    QPoint audioPointPosition(ClipId id, int index) const;

    // The actions the clip context menu offers (cut, copy, paste, delete, split), owned by the window.
    void setClipMenuActions(const QList<QAction*>& actions);
    // The context menus; the caller owns the menu. Public so tests can trigger their entries.
    QMenu* trackMenu(int track);
    QMenu* clipMenu(ClipId id);

    // Width of everything right of the headers, and the part of it on screen.
    int contentWidth() const;
    int visibleContentWidth() const;
    // Horizontal position of a time inside the content (0 = time 0).
    int contentX(std::int64_t positionUs) const;
    // Widget coordinates of a time on a track's row (middle) and on the ruler; tests aim with these.
    QPoint trackPoint(std::int64_t positionUs, int track) const;
    QPoint rulerPoint(std::int64_t positionUs) const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void contentWidthChanged();
    // The user moved the playhead by hand (playback should stop).
    void userSeeked();
    // A Clip Bin clip (by path) or files from the file manager dropped on a track (trackCount() = new track).
    void mediaDropped(const QString& path, int track, std::int64_t startUs);
    void filesDropped(const QStringList& paths, int track, std::int64_t startUs);
    void zoomRequested(int steps);
    void scrollRequested(int pixels);
    // The tracks' height or the view's changed: the vertical scroll range is maxScrollY().
    void verticalRangeChanged();
    // The mouse wheel asks to scroll the tracks (positive = up, towards the top track).
    void verticalScrollRequested(int pixels);

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    // Marquee: pressed on empty track space; a click moves the playhead there, a drag selects the clips it touches.
    // AudioPoint drags one point of a volume line, AudioLine the whole line up or down.
    enum class DragMode { None, Playhead, RangeIn, RangeOut, Move, TrimStart, TrimEnd, Marquee, AudioPoint, AudioLine };

    void onEditorChanged();
    void paintRuler(QPainter& painter) const;
    void paintTracks(QPainter& painter) const;
    void paintTrackHeader(QPainter& painter, int index) const;
    void paintClip(QPainter& painter, const Clip& clip, int track, std::int64_t startUs, std::int64_t durationUs,
                   bool ghost) const;
    void paintThumbnails(QPainter& painter, const Clip& clip, const QRectF& area) const;
    QString toolTipAt(QPointF position) const;
    void paintWaveform(QPainter& painter, const Clip& clip, const QRectF& area) const;
    void paintPlayhead(QPainter& painter) const;
    void paintDropGhost(QPainter& painter) const;
    void paintVolumeLine(QPainter& painter, const Clip& clip, const QRectF& strip) const;
    // Starts dragging a point or the line in audio mode; false when the press is elsewhere.
    bool pressOnVolumeLine(QPointF position, ClipId id);
    void updateVolumeDrag(QPointF position);
    // The points shown for a clip: while one is being dragged, the dragged copy.
    const QVector<AudioPoint>& shownPoints(const Clip& clip) const;
    // Where a clip draws its sound: the lower strip of a video clip, or (in audio mode) its whole body.
    QRectF audioStrip(const Clip& clip, int track) const;
    double yForVolume(const QRectF& strip, double volume) const;
    double volumeForY(const QRectF& strip, double y) const;
    // Hit testing in audio mode: the point under the mouse (-1 for none), or whether the line is.
    int audioPointAt(QPointF position, ClipId id) const;
    bool onVolumeLine(QPointF position, ClipId id) const;
    void pressOnClip(QMouseEvent* event, ClipId id, int track);
    void updateMove(QPointF position, Qt::KeyboardModifiers modifiers);
    void updateTrim(QPointF position, Qt::KeyboardModifiers modifiers);
    void updateMarquee(QPointF position);
    QRectF marqueeRect() const;
    void renameTrack(int track);
    void updateCursor(QPointF position);
    void placeAddTrackButton();

    // Hit testing.
    ClipId clipAt(QPointF position, int* track = nullptr) const;
    std::optional<ClipEdge> edgeAt(QPointF position, ClipId id) const;
    QRectF inHandleRect() const;
    QRectF outHandleRect() const;
    QRect lockRect(int track) const;
    QRect eyeRect(int track) const;

    // Geometry.
    int trackTop(int index) const;
    // Track under y; trackCount() for the free space above the top track; -1 for the ruler.
    int trackAtY(qreal y) const;
    int requiredHeight() const;
    qreal xFor(std::int64_t positionUs) const;
    std::int64_t positionFor(qreal x) const;
    // Snaps to clip edges (and, with toPlayhead, the playhead and its handles; with toRangeEnds, only the handles)
    // unless Ctrl inverts the setting.
    // What can be snapped to (0, clip edges except ignore's, the playhead and/or the selection's ends); nullopt when
    // snapping is off for this drag (the setting, inverted while Ctrl is held).
    std::optional<QVector<std::int64_t>> snapTargets(const QSet<ClipId>& ignore, Qt::KeyboardModifiers modifiers, bool toPlayhead,
                                                     bool toRangeEnds) const;
    std::int64_t snapThresholdUs() const;
    std::int64_t snapped(std::int64_t positionUs, const QSet<ClipId>& ignore, Qt::KeyboardModifiers modifiers,
                         bool toPlayhead = true, bool toRangeEnds = false) const;

    TimelineEditor& m_editor;
    const WaveformCache* m_waveforms = nullptr;
    const ThumbnailCache* m_thumbnails = nullptr;
    QToolButton* m_addTrackButton = nullptr;
    double m_pixelsPerSecond = 12.0;
    int m_scrollX = 0;
    int m_scrollY = 0;
    QList<QAction*> m_clipMenuActions;
    QPointF m_marqueeEnd;
    // The selection when the marquee started (kept with Ctrl/Shift).
    QSet<ClipId> m_marqueeBase;

    DragMode m_drag = DragMode::None;
    QPointF m_pressPosition;
    bool m_dragStarted = false;
    ClipId m_dragClip = 0;
    int m_dragTrack = 0;
    QSet<ClipId> m_dragClips;
    bool m_selectOnRelease = false;
    int m_moveTrackDelta = 0;
    std::int64_t m_moveTimeDelta = 0;
    bool m_ripple = false;
    std::int64_t m_trimUs = 0;

    bool m_audioMode = false;
    QVector<AudioPoint> m_dragPoints;
    // The points when the line drag started (an empty line becomes one point at full volume).
    QVector<AudioPoint> m_dragBasePoints;
    int m_dragPointIndex = -1;
    double m_dragStartVolume = 1.0;
    bool m_snapping = true;
    bool m_snapToEdges = true;
    bool m_snapToPlayhead = true;
    // Where the last snap landed, drawn as a guide line while dragging.
    mutable std::optional<std::int64_t> m_snapGuideUs;

    bool m_dropActive = false;
    int m_dropTrack = 0;
    std::int64_t m_dropStartUs = 0;
    std::int64_t m_dropDurationUs = 0;
};

} // namespace clipforge
