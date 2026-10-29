#include "ui/TimelineView.h"

#include "core/Snapping.h"
#include "core/Timecode.h"
#include "core/TimelineEditor.h"
#include "media/WaveformCache.h"

#include <QDataStream>
#include <QFontMetrics>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolButton>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace clipforge {

namespace {

constexpr int kHeaderWidth = 115;
constexpr int kRulerHeight = 34;
constexpr int kAddTrackRowHeight = 36;
constexpr int kTrackHeight = 56;
constexpr int kClipInset = 4;
constexpr int kEdgeGrabPx = 6;
constexpr int kSnapPx = 8;
constexpr int kDragThresholdPx = 3;
constexpr int kMinLabelSpacingPx = 100;
constexpr int kMinorTicksPerMajor = 5;
// Space after the last clip, and the least the ruler shows on an empty project.
constexpr std::int64_t kTrailingSpaceUs = 30 * Timecode::kMicrosecondsPerSecond;
constexpr std::int64_t kMinVisibleUs = 180 * Timecode::kMicrosecondsPerSecond;
// Ruler label steps in seconds; the smallest one that keeps labels kMinLabelSpacingPx apart wins.
constexpr std::array kMajorTickSeconds{1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1800, 3600};

const QColor kRulerColor(0x2b, 0x2b, 0x2d);
const QColor kTrackColor(0x1e, 0x1e, 0x20);
const QColor kHeaderColor(0x2b, 0x2b, 0x2d);
const QColor kLockedTrackColor(0x26, 0x26, 0x28);
const QColor kLineColor(0x45, 0x45, 0x48);
const QColor kTextColor(0xc8, 0xc8, 0xcc);
const QColor kVideoClipColor(0x4a, 0x7f, 0xb5);
const QColor kAudioClipColor(0x4f, 0x9a, 0x5a);
const QColor kCalloutClipColor(0x9a, 0x6a, 0xc8);
const QColor kSelectedBorderColor(0xff, 0xd2, 0x4a);
const QColor kRangeColor(0x5b, 0x9b, 0xd5, 0x40);
const QColor kPlayheadColor(0xd0, 0xd0, 0xd4);
const QColor kInColor(0x4c, 0xc2, 0x5a);
const QColor kOutColor(0xe0, 0x3a, 0x3a);
const QColor kInvalidColor(0xe0, 0x3a, 0x3a);
const QColor kWaveformColor(0xa8, 0xe6, 0xa0);

} // namespace

TimelineView::TimelineView(TimelineEditor& editor, QWidget* parent)
    : QWidget(parent), m_editor(editor), m_addTrackButton(new QToolButton(this)) {
    m_addTrackButton->setText(QStringLiteral("+"));
    m_addTrackButton->setToolTip(tr("Add track"));
    m_addTrackButton->setFocusPolicy(Qt::NoFocus);
    connect(m_addTrackButton, &QToolButton::clicked, &m_editor, &TimelineEditor::addTrack);
    connect(&m_editor, &TimelineEditor::changed, this, &TimelineView::onEditorChanged);

    setAcceptDrops(true);
    setMouseTracking(true);
    setFocusPolicy(Qt::ClickFocus);
    onEditorChanged();
}

void TimelineView::setWaveforms(const WaveformCache* waveforms) {
    m_waveforms = waveforms;
    connect(waveforms, &WaveformCache::ready, this, qOverload<>(&QWidget::update));
    update();
}

void TimelineView::setPixelsPerSecond(double pixelsPerSecond) {
    m_pixelsPerSecond = pixelsPerSecond;
    emit contentWidthChanged();
    update();
}

void TimelineView::setScrollX(int scrollX) {
    m_scrollX = scrollX;
    update();
}

int TimelineView::contentWidth() const {
    const std::int64_t shownUs = std::max(m_editor.timeline().durationUs() + kTrailingSpaceUs, kMinVisibleUs);
    return contentX(shownUs);
}

int TimelineView::visibleContentWidth() const { return std::max(width() - kHeaderWidth, 0); }

int TimelineView::contentX(std::int64_t positionUs) const {
    return static_cast<int>(std::lround(static_cast<double>(positionUs) / Timecode::kMicrosecondsPerSecond *
                                        m_pixelsPerSecond));
}

QPoint TimelineView::trackPoint(std::int64_t positionUs, int track) const {
    return {qRound(xFor(positionUs)), trackTop(track) + kTrackHeight / 2};
}

QPoint TimelineView::rulerPoint(std::int64_t positionUs) const { return {qRound(xFor(positionUs)), kRulerHeight / 3}; }

QSize TimelineView::sizeHint() const { return {800, requiredHeight()}; }

QSize TimelineView::minimumSizeHint() const { return {kHeaderWidth + 100, requiredHeight()}; }

void TimelineView::onEditorChanged() {
    setMinimumHeight(requiredHeight());
    updateGeometry();
    placeAddTrackButton();
    emit contentWidthChanged();
    update();
}

void TimelineView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), kTrackColor);
    paintTracks(painter);
    paintDropGhost(painter);
    paintRuler(painter);
    paintPlayhead(painter);
}

void TimelineView::paintRuler(QPainter& painter) const {
    painter.fillRect(0, 0, width(), kRulerHeight, kRulerColor);
    painter.setPen(kLineColor);
    painter.drawLine(0, kRulerHeight - 1, width(), kRulerHeight - 1);

    const auto step = std::find_if(kMajorTickSeconds.begin(), kMajorTickSeconds.end(),
                                   [this](int seconds) { return seconds * m_pixelsPerSecond >= kMinLabelSpacingPx; });
    const std::int64_t majorUs =
        static_cast<std::int64_t>(step == kMajorTickSeconds.end() ? kMajorTickSeconds.back() : *step) *
        Timecode::kMicrosecondsPerSecond;
    const std::int64_t minorUs = majorUs / kMinorTicksPerMajor;
    const std::int64_t firstUs = positionFor(kHeaderWidth) / minorUs * minorUs;
    const std::int64_t lastUs = positionFor(width());

    painter.save();
    painter.setClipRect(kHeaderWidth, 0, width() - kHeaderWidth, kRulerHeight);
    QFont font = painter.font();
    font.setPointSizeF(font.pointSizeF() * 0.85);
    painter.setFont(font);
    for (std::int64_t tick = firstUs; tick <= lastUs; tick += minorUs) {
        const int x = qRound(xFor(tick));
        const bool major = tick % majorUs == 0;
        painter.setPen(major ? kTextColor : kLineColor);
        painter.drawLine(x, major ? kRulerHeight - 12 : kRulerHeight - 6, x, kRulerHeight - 1);
        if (major) {
            painter.drawText(x + 3, kRulerHeight - 16,
                             Timecode::format(tick, TimelineEditor::kFramesPerSecond));
        }
    }
    painter.restore();
    painter.fillRect(0, 0, kHeaderWidth, kRulerHeight, kHeaderColor);
}

void TimelineView::paintTracks(QPainter& painter) const {
    const Timeline& timeline = m_editor.timeline();
    const TimeRange range = m_editor.range();

    for (int index = 0; index < timeline.trackCount(); ++index) {
        const Track& track = timeline.track(index);
        const int top = trackTop(index);
        if (track.locked) {
            painter.fillRect(kHeaderWidth, top, width() - kHeaderWidth, kTrackHeight, kLockedTrackColor);
        }
        painter.setPen(kLineColor);
        painter.drawLine(0, top, width(), top);

        painter.save();
        painter.setClipRect(kHeaderWidth, top, width() - kHeaderWidth, kTrackHeight);
        for (const Clip& clip : track.clips) {
            paintClip(painter, clip, index, clip.startUs, clip.durationUs, false);
        }
        painter.restore();

        painter.fillRect(0, top, kHeaderWidth, kTrackHeight, kHeaderColor);
        painter.setPen(kTextColor);
        painter.drawText(QRect(12, top, kHeaderWidth - 40, kTrackHeight), Qt::AlignVCenter | Qt::AlignLeft,
                         tr("Track %1").arg(index + 1));

        // Padlock: closed when locked.
        const QRect lock = lockRect(index);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(track.locked ? kSelectedBorderColor : kTextColor, 1.5));
        painter.setBrush(Qt::NoBrush);
        const QRectF body(lock.left() + 2, lock.top() + 7, lock.width() - 4, lock.height() - 7);
        painter.drawRoundedRect(body, 1.5, 1.5);
        QPainterPath shackle;
        const qreal shackleRight = track.locked ? body.right() - 2 : body.right() + 3;
        shackle.moveTo(body.left() + 2, body.top());
        shackle.lineTo(body.left() + 2, lock.top() + 3);
        shackle.quadTo(lock.center().x(), lock.top() - 2, shackleRight, lock.top() + 3);
        shackle.lineTo(shackleRight, track.locked ? body.top() : lock.top() + 5);
        painter.drawPath(shackle);
        painter.setRenderHint(QPainter::Antialiasing, false);
    }

    const int addRowTop = trackTop(timeline.trackCount() - 1) - kAddTrackRowHeight;
    painter.setPen(QPen(kLineColor, 1, Qt::DashLine));
    painter.drawLine(kHeaderWidth, addRowTop, width(), addRowTop);

    if (!range.isEmpty()) {
        const int top = trackTop(timeline.trackCount() - 1);
        painter.fillRect(QRectF(xFor(range.startUs), top, xFor(range.endUs) - xFor(range.startUs), height() - top)
                             .intersected(QRectF(kHeaderWidth, 0, width(), height())),
                         kRangeColor);
    }

    // What a drag will do, drawn over the clips.
    painter.save();
    painter.setClipRect(kHeaderWidth, kRulerHeight, width() - kHeaderWidth, height());
    if (m_dragStarted && m_drag == DragMode::Move) {
        for (const ClipId id : m_dragClips) {
            const Clip* clip = timeline.clip(id);
            paintClip(painter, *clip, timeline.trackOf(id) + m_moveTrackDelta, clip->startUs + m_moveTimeDelta,
                      clip->durationUs, true);
        }
    } else if (m_dragStarted && (m_drag == DragMode::TrimStart || m_drag == DragMode::TrimEnd)) {
        const Clip* clip = timeline.clip(m_dragClip);
        const std::int64_t start = m_drag == DragMode::TrimStart ? m_trimUs : clip->startUs;
        const std::int64_t end = m_drag == DragMode::TrimEnd ? m_trimUs : clip->endUs();
        paintClip(painter, *clip, m_dragTrack, start, end - start, true);
    }
    painter.restore();

    painter.setPen(kLineColor);
    painter.drawLine(kHeaderWidth, kRulerHeight, kHeaderWidth, height());
}

void TimelineView::paintClip(QPainter& painter, const Clip& clip, int track, std::int64_t startUs,
                             std::int64_t durationUs, bool ghost) const {
    const QRectF box(xFor(startUs), trackTop(track) + kClipInset,
                     static_cast<double>(durationUs) / Timecode::kMicrosecondsPerSecond * m_pixelsPerSecond,
                     kTrackHeight - 2 * kClipInset);
    const bool selected = m_editor.selection().contains(clip.id);
    QColor fill = clip.kind == ClipKind::Callout ? kCalloutClipColor : clip.hasVideo ? kVideoClipColor : kAudioClipColor;
    if (selected && !ghost) {
        fill = fill.lighter(125);
    }
    painter.setRenderHint(QPainter::Antialiasing);
    if (ghost) {
        fill.setAlpha(110);
        painter.setPen(QPen(Qt::white, 1, Qt::DashLine));
    } else {
        painter.setPen(QPen(selected ? kSelectedBorderColor : fill.lighter(150), selected ? 2 : 1));
    }
    painter.setBrush(fill);
    painter.drawRoundedRect(box, 3, 3);
    if (!ghost && clip.hasAudio) {
        // Video clips carry their sound in the lower half, as in the reference editor; audio clips use it all.
        const QRectF area = clip.hasVideo ? box.adjusted(1, box.height() / 2, -1, -2) : box.adjusted(1, 2, -1, -2);
        paintWaveform(painter, clip, area);
    }
    if (!ghost) {
        painter.setPen(Qt::white);
        const QRectF textBox = clip.hasAudio && clip.hasVideo ? box.adjusted(6, 0, -6, -box.height() / 2)
                                                              : box.adjusted(6, 0, -6, 0);
        painter.drawText(textBox, Qt::AlignVCenter | Qt::AlignLeft,
                         QFontMetrics(painter.font()).elidedText(clip.name, Qt::ElideRight, qMax(0, qRound(textBox.width()))));
    }
    painter.setRenderHint(QPainter::Antialiasing, false);
}

void TimelineView::paintWaveform(QPainter& painter, const Clip& clip, const QRectF& area) const {
    const Waveform* waveform = m_waveforms != nullptr ? m_waveforms->waveform(clip.mediaPath) : nullptr;
    if (waveform == nullptr || waveform->peaks.isEmpty()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(kWaveformColor);
    const double centre = area.center().y();
    const double halfHeight = area.height() / 2;
    // One line per screen pixel, from the loudest slice that pixel covers.
    const int left = std::max(qRound(area.left()), kHeaderWidth);
    const int right = std::min(qRound(area.right()), width());
    for (int x = left; x < right; ++x) {
        const double fromUs = clip.sourceInUs + (x - area.left()) / m_pixelsPerSecond * Timecode::kMicrosecondsPerSecond;
        const double toUs = fromUs + Timecode::kMicrosecondsPerSecond / m_pixelsPerSecond;
        const auto first = static_cast<qsizetype>(fromUs * waveform->peaksPerSecond / Timecode::kMicrosecondsPerSecond);
        const auto last = std::max(first + 1, static_cast<qsizetype>(toUs * waveform->peaksPerSecond / Timecode::kMicrosecondsPerSecond));
        float peak = 0.0f;
        for (qsizetype i = std::max<qsizetype>(first, 0); i < std::min(last, waveform->peaks.size()); ++i) {
            peak = std::max(peak, waveform->peaks.at(i));
        }
        const double extent = std::max(0.5, peak * halfHeight);
        painter.drawLine(QPointF(x, centre - extent), QPointF(x, centre + extent));
    }
    painter.restore();
}

void TimelineView::paintPlayhead(QPainter& painter) const {
    const TimeRange range = m_editor.range();
    painter.save();
    painter.setClipRect(kHeaderWidth - 10, 0, width(), height());
    painter.setRenderHint(QPainter::Antialiasing);

    const qreal inX = xFor(range.startUs);
    const qreal outX = xFor(range.endUs);
    painter.setPen(QPen(kInColor, 1));
    painter.drawLine(QPointF(inX, kRulerHeight), QPointF(inX, height()));
    if (!range.isEmpty()) {
        painter.setPen(QPen(kOutColor, 1));
        painter.drawLine(QPointF(outX, kRulerHeight), QPointF(outX, height()));
    }

    // Head on the playhead; green (in) flag to its left, red (out) flag to its right.
    const qreal headX = xFor(m_editor.playheadUs());
    painter.setPen(Qt::NoPen);
    painter.setBrush(kPlayheadColor);
    painter.drawRoundedRect(QRectF(headX - 6, 2, 12, 11), 2, 2);
    const QRectF in = inHandleRect();
    painter.setBrush(kInColor);
    painter.drawPolygon(QPolygonF{in.topRight(), in.bottomRight(), QPointF(in.left(), in.center().y())});
    const QRectF out = outHandleRect();
    painter.setBrush(kOutColor);
    painter.drawPolygon(QPolygonF{out.topLeft(), out.bottomLeft(), QPointF(out.right(), out.center().y())});
    painter.restore();
}

void TimelineView::paintDropGhost(QPainter& painter) const {
    if (!m_dropActive) {
        return;
    }
    const int top = m_dropTrack < m_editor.timeline().trackCount()
                        ? trackTop(m_dropTrack)
                        : trackTop(m_editor.timeline().trackCount() - 1) - kAddTrackRowHeight;
    const int rowHeight = m_dropTrack < m_editor.timeline().trackCount() ? kTrackHeight : kAddTrackRowHeight;
    const QRectF box(xFor(m_dropStartUs), top + kClipInset,
                     static_cast<double>(m_dropDurationUs) / Timecode::kMicrosecondsPerSecond * m_pixelsPerSecond,
                     rowHeight - 2 * kClipInset);
    painter.save();
    painter.setClipRect(kHeaderWidth, kRulerHeight, width() - kHeaderWidth, height());
    painter.setPen(QPen(Qt::white, 1, Qt::DashLine));
    painter.setBrush(QColor(255, 255, 255, 40));
    painter.drawRect(box);
    painter.restore();
}

void TimelineView::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        return;
    }
    const QPointF position = event->position();
    m_pressPosition = position;
    m_dragStarted = false;
    m_drag = DragMode::None;

    if (position.y() < kRulerHeight) {
        if (inHandleRect().contains(position)) {
            m_drag = DragMode::RangeIn;
        } else if (outHandleRect().contains(position)) {
            m_drag = DragMode::RangeOut;
        } else if (position.x() >= kHeaderWidth) {
            m_drag = DragMode::Playhead;
            m_editor.setPlayhead(positionFor(position.x()));
            emit userSeeked();
        }
        return;
    }

    const int track = trackAtY(position.y());
    if (position.x() < kHeaderWidth) {
        if (track >= 0 && track < m_editor.timeline().trackCount() && lockRect(track).contains(position.toPoint())) {
            m_editor.setTrackLocked(track, !m_editor.timeline().track(track).locked);
        }
        return;
    }

    int clipTrack = -1;
    const ClipId id = clipAt(position, &clipTrack);
    if (id != 0) {
        pressOnClip(event, id, clipTrack);
    } else if ((event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) == 0) {
        m_editor.clearSelection();
    }
}

void TimelineView::pressOnClip(QMouseEvent* event, ClipId id, int track) {
    if (m_editor.timeline().track(track).locked) {
        return;
    }
    m_dragClip = id;
    m_dragTrack = track;
    if (const auto edge = edgeAt(event->position(), id)) {
        m_drag = *edge == ClipEdge::Start ? DragMode::TrimStart : DragMode::TrimEnd;
        m_editor.selectClip(id, SelectMode::Replace);
        m_trimUs = *edge == ClipEdge::Start ? m_editor.timeline().clip(id)->startUs : m_editor.timeline().clip(id)->endUs();
        return;
    }

    const Qt::KeyboardModifiers modifiers = event->modifiers();
    m_selectOnRelease = false;
    if (modifiers & Qt::ControlModifier) {
        m_editor.selectClip(id, SelectMode::Toggle);
    } else if (modifiers & Qt::ShiftModifier) {
        m_editor.selectClip(id, SelectMode::Add);
    } else if (!m_editor.selection().contains(id)) {
        m_editor.selectClip(id, SelectMode::Replace);
    } else {
        // Clicking one clip of a multi-selection keeps the group for a drag, or selects only it on release.
        m_selectOnRelease = true;
    }
    if (m_editor.selection().contains(id)) {
        m_drag = DragMode::Move;
        m_dragClips = m_editor.selection();
        m_moveTrackDelta = 0;
        m_moveTimeDelta = 0;
    }
}

void TimelineView::mouseMoveEvent(QMouseEvent* event) {
    const QPointF position = event->position();
    if (m_drag == DragMode::None || (event->buttons() & Qt::LeftButton) == 0) {
        updateCursor(position);
        return;
    }
    if (!m_dragStarted && (position - m_pressPosition).manhattanLength() < kDragThresholdPx) {
        return;
    }
    m_dragStarted = true;

    switch (m_drag) {
    case DragMode::Playhead:
        m_editor.setPlayhead(positionFor(position.x()));
        emit userSeeked();
        break;
    case DragMode::RangeIn:
        m_editor.setRangeIn(snapped(positionFor(position.x()), {}, event->modifiers(), false));
        emit userSeeked();
        break;
    case DragMode::RangeOut:
        m_editor.setRangeOut(snapped(positionFor(position.x()), {}, event->modifiers(), false));
        emit userSeeked();
        break;
    case DragMode::Move:
        updateMove(position, event->modifiers());
        break;
    case DragMode::TrimStart:
    case DragMode::TrimEnd:
        updateTrim(position, event->modifiers());
        break;
    case DragMode::None:
        break;
    }
}

void TimelineView::updateMove(QPointF position, Qt::KeyboardModifiers modifiers) {
    const Timeline& timeline = m_editor.timeline();
    const Clip* anchor = timeline.clip(m_dragClip);
    m_ripple = (modifiers & Qt::ShiftModifier) != 0;

    std::int64_t delta = positionFor(position.x()) - positionFor(m_pressPosition.x());
    // Snap whichever edge of the dragged clip lands closer to a target.
    const std::int64_t start = anchor->startUs + delta;
    const std::int64_t snappedStart = snapped(start, m_dragClips, modifiers);
    const std::int64_t snappedEnd = snapped(start + anchor->durationUs, m_dragClips, modifiers) - anchor->durationUs;
    if (snappedStart != start || snappedEnd != start) {
        delta = (std::llabs(snappedStart - start) <= std::llabs(snappedEnd - start) && snappedStart != start)
                    ? snappedStart - anchor->startUs
                    : snappedEnd - anchor->startUs;
    }
    std::int64_t earliest = anchor->startUs;
    for (const ClipId id : m_dragClips) {
        earliest = std::min(earliest, timeline.clip(id)->startUs);
    }
    delta = std::max(delta, -earliest);

    int trackDelta = 0;
    const int hovered = trackAtY(position.y());
    if (hovered >= 0) {
        trackDelta = std::clamp(hovered, 0, timeline.trackCount() - 1) - m_dragTrack;
    }
    // Where the move would collide, the ghost stays at the last place that works, so clips stop at neighbours.
    if (m_editor.moveClips(m_dragClips, trackDelta, delta, m_ripple, false)) {
        m_moveTrackDelta = trackDelta;
        m_moveTimeDelta = delta;
    } else if (m_editor.moveClips(m_dragClips, m_moveTrackDelta, delta, m_ripple, false)) {
        m_moveTimeDelta = delta;
    }
    update();
}

void TimelineView::updateTrim(QPointF position, Qt::KeyboardModifiers modifiers) {
    m_ripple = (modifiers & Qt::ShiftModifier) != 0;
    const std::int64_t target = snapped(positionFor(position.x()), {m_dragClip}, modifiers);
    const ClipEdge edge = m_drag == DragMode::TrimStart ? ClipEdge::Start : ClipEdge::End;
    if (m_editor.trimClip(m_dragClip, edge, target, m_ripple, false)) {
        m_trimUs = target;
    }
    update();
}

void TimelineView::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        return;
    }
    const DragMode drag = std::exchange(m_drag, DragMode::None);
    if (!m_dragStarted) {
        if (drag == DragMode::Move && m_selectOnRelease) {
            m_editor.selectClip(m_dragClip, SelectMode::Replace);
        }
        return;
    }
    m_dragStarted = false;
    if (drag == DragMode::Move) {
        m_editor.moveClips(m_dragClips, m_moveTrackDelta, m_moveTimeDelta, m_ripple);
    } else if (drag == DragMode::TrimStart || drag == DragMode::TrimEnd) {
        m_editor.trimClip(m_dragClip, drag == DragMode::TrimStart ? ClipEdge::Start : ClipEdge::End, m_trimUs, m_ripple);
    }
    update();
}

void TimelineView::wheelEvent(QWheelEvent* event) {
    const int steps = event->angleDelta().y() / 120;
    if (event->modifiers() & Qt::ControlModifier) {
        emit zoomRequested(steps);
        event->accept();
    } else if (event->modifiers() & Qt::ShiftModifier) {
        emit scrollRequested(-steps * 60);
        event->accept();
    } else {
        event->ignore();
    }
}

void TimelineView::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasFormat(QString::fromLatin1(kMediaMimeType))) {
        event->acceptProposedAction();
    }
}

void TimelineView::dragMoveEvent(QDragMoveEvent* event) {
    QByteArray payload = event->mimeData()->data(QString::fromLatin1(kMediaMimeType));
    QDataStream stream(&payload, QIODevice::ReadOnly);
    qint32 index = 0;
    qint64 duration = 0;
    stream >> index >> duration;

    m_dropActive = true;
    m_dropDurationUs = duration > 0 ? duration : Timeline::kDefaultStillDurationUs;
    m_dropTrack = std::max(trackAtY(event->position().y()), 0);
    m_dropStartUs = std::max<std::int64_t>(snapped(positionFor(event->position().x()), {}, event->modifiers()), 0);
    event->acceptProposedAction();
    update();
}

void TimelineView::dragLeaveEvent(QDragLeaveEvent*) {
    m_dropActive = false;
    update();
}

void TimelineView::dropEvent(QDropEvent* event) {
    QByteArray payload = event->mimeData()->data(QString::fromLatin1(kMediaMimeType));
    QDataStream stream(&payload, QIODevice::ReadOnly);
    qint32 index = 0;
    stream >> index;
    m_dropActive = false;
    event->acceptProposedAction();
    emit mediaDropped(index, m_dropTrack, m_dropStartUs);
}

void TimelineView::resizeEvent(QResizeEvent*) {
    placeAddTrackButton();
    emit contentWidthChanged();
}

void TimelineView::updateCursor(QPointF position) {
    const ClipId id = position.y() >= kRulerHeight && position.x() >= kHeaderWidth ? clipAt(position) : 0;
    setCursor(id != 0 && edgeAt(position, id) ? Qt::SizeHorCursor : Qt::ArrowCursor);
}

void TimelineView::placeAddTrackButton() {
    const int rowTop = trackTop(m_editor.timeline().trackCount() - 1) - kAddTrackRowHeight;
    const int side = kAddTrackRowHeight - 12;
    m_addTrackButton->setGeometry(kHeaderWidth - side - 10, rowTop + 6, side, side);
}

ClipId TimelineView::clipAt(QPointF position, int* track) const {
    const int index = trackAtY(position.y());
    if (index < 0 || index >= m_editor.timeline().trackCount()) {
        return 0;
    }
    const std::int64_t time = positionFor(position.x());
    const qreal grab = kEdgeGrabPx / m_pixelsPerSecond * Timecode::kMicrosecondsPerSecond;
    for (const Clip& clip : m_editor.timeline().track(index).clips) {
        // Edges are grabbable slightly outside the clip, as in the reference editor.
        if (time >= clip.startUs - grab && time < clip.endUs() + grab) {
            if (track != nullptr) {
                *track = index;
            }
            return clip.id;
        }
    }
    return 0;
}

std::optional<ClipEdge> TimelineView::edgeAt(QPointF position, ClipId id) const {
    const Clip* clip = m_editor.timeline().clip(id);
    if (clip == nullptr) {
        return std::nullopt;
    }
    if (std::abs(position.x() - xFor(clip->startUs)) <= kEdgeGrabPx) {
        return ClipEdge::Start;
    }
    if (std::abs(position.x() - xFor(clip->endUs())) <= kEdgeGrabPx) {
        return ClipEdge::End;
    }
    return std::nullopt;
}

QRectF TimelineView::inHandleRect() const {
    return {xFor(m_editor.range().startUs) - 9, kRulerHeight - 15.0, 9, 13};
}

QRectF TimelineView::outHandleRect() const { return {xFor(m_editor.range().endUs), kRulerHeight - 15.0, 9, 13}; }

QRect TimelineView::lockRect(int track) const {
    return {kHeaderWidth - 28, trackTop(track) + (kTrackHeight - 16) / 2, 14, 16};
}

int TimelineView::trackTop(int index) const { return height() - (index + 1) * kTrackHeight; }

int TimelineView::trackAtY(qreal y) const {
    if (y < kRulerHeight) {
        return -1;
    }
    const int fromBottom = static_cast<int>((height() - y) / kTrackHeight);
    return std::min(fromBottom, m_editor.timeline().trackCount());
}

int TimelineView::requiredHeight() const {
    return kRulerHeight + kAddTrackRowHeight + m_editor.timeline().trackCount() * kTrackHeight;
}

qreal TimelineView::xFor(std::int64_t positionUs) const {
    return kHeaderWidth - m_scrollX +
           static_cast<double>(positionUs) / Timecode::kMicrosecondsPerSecond * m_pixelsPerSecond;
}

std::int64_t TimelineView::positionFor(qreal x) const {
    const double seconds = (x - kHeaderWidth + m_scrollX) / m_pixelsPerSecond;
    return std::max<std::int64_t>(static_cast<std::int64_t>(seconds * Timecode::kMicrosecondsPerSecond), 0);
}

std::int64_t TimelineView::snapped(std::int64_t positionUs, const QSet<ClipId>& ignore,
                                   Qt::KeyboardModifiers modifiers, bool toPlayhead) const {
    // Snapping is on by default; Ctrl while dragging toggles it.
    if (modifiers & Qt::ControlModifier) {
        return positionUs;
    }
    QVector<std::int64_t> targets{0};
    if (toPlayhead) {
        targets << m_editor.playheadUs() << m_editor.range().startUs << m_editor.range().endUs;
    }
    const Timeline& timeline = m_editor.timeline();
    for (const ClipId id : timeline.clipIds()) {
        if (!ignore.contains(id)) {
            const Clip* clip = timeline.clip(id);
            targets << clip->startUs << clip->endUs();
        }
    }
    const auto threshold = static_cast<std::int64_t>(kSnapPx / m_pixelsPerSecond * Timecode::kMicrosecondsPerSecond);
    return Snapping::snap(positionUs, targets, threshold);
}

} // namespace clipforge
