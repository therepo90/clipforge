#include "ui/TimelineView.h"

#include "core/AudioEnvelope.h"
#include "core/Snapping.h"
#include "core/Timecode.h"
#include "core/TimelineEditor.h"
#include "media/ThumbnailCache.h"
#include "media/WaveformCache.h"
#include "ui/Icons.h"
#include "ui/Theme.h"

#include <QDataStream>
#include <QFileInfo>
#include <QFontMetrics>
#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QInputDialog>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolButton>
#include <QToolTip>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <utility>

namespace clipforge {

namespace {

constexpr int kHeaderWidth = 130;
// Time 0 sits this far right of the headers, so the playhead and its green handle are whole at the start.
constexpr int kContentPadding = 16;
constexpr int kRulerHeight = 40;
constexpr int kAddTrackRowHeight = 34;
// Track height at the default zoom and below; zooming in makes tracks taller (more room for waveforms and the
// volume line), up to kMaxTrackHeight.
constexpr int kBaseTrackHeight = 96;
constexpr int kMaxTrackHeight = 200;
// The most a track grows to fill a tall timeline panel.
constexpr int kMaxFillTrackHeight = 320;
constexpr double kBasePixelsPerSecond = 12.0;
// Each doubling of the zoom past the default adds this share of the base height.
constexpr double kTrackGrowthPerZoomDoubling = 0.4;
constexpr int kClipInset = 5;
constexpr int kClipTitleHeight = 17;
constexpr double kClipRadius = 5.0;
constexpr int kEdgeGrabPx = 6;
// How close (on screen) an edge must come to a target to snap.
constexpr int kSnapPx = 12;
constexpr int kDragThresholdPx = 3;
constexpr int kMinLabelSpacingPx = 110;
constexpr int kMinorTicksPerMajor = 5;
// Share of a video clip's body given to its sound.
constexpr double kAudioStripShare = 0.5;
// Audio mode: the volume line spans 0 % (strip bottom) to this volume (strip top); 100 % sits in the middle.
constexpr double kVolumeDisplayMax = 2.0;
constexpr double kAudioPointRadius = 4.5;
constexpr int kVolumeLineGrabPx = 5;
constexpr int kVolumeStripMargin = 4;// Space after the last clip, and the least the ruler shows on an empty project.
constexpr std::int64_t kTrailingSpaceUs = 30 * Timecode::kMicrosecondsPerSecond;
constexpr std::int64_t kMinVisibleUs = 180 * Timecode::kMicrosecondsPerSecond;
// Ruler label steps in seconds; the smallest one that keeps labels kMinLabelSpacingPx apart wins.
constexpr std::array kMajorTickSeconds{1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1800, 3600};

// Playhead geometry in the ruler.
constexpr double kHeadWidth = 14.0;
constexpr double kHeadTop = 4.0;
constexpr double kHeadBody = 15.0;
constexpr double kHeadPoint = 7.0;
constexpr double kHandleWidth = 9.0;
constexpr double kHandleHeight = 15.0;

const QColor kRowA(0x1c, 0x1d, 0x21);
const QColor kRowB(0x20, 0x21, 0x25);

QColor clipColor(const Clip& clip) {
    if (clip.kind == ClipKind::Callout) {
        return Colors::calloutClip;
    }
    return clip.hasVideo ? Colors::videoClip : Colors::audioClip;
}

IconKind clipIcon(const Clip& clip) {
    if (clip.kind == ClipKind::Callout) {
        return IconKind::Text;
    }
    return clip.hasVideo ? IconKind::Film : IconKind::Speaker;
}

std::pair<QString, qint64> readPayload(const QMimeData* mime) {
    QByteArray payload = mime->data(QString::fromLatin1(TimelineView::kMediaMimeType));
    QDataStream stream(&payload, QIODevice::ReadOnly);
    QString path;
    qint64 duration = 0;
    stream >> path >> duration;
    return {path, duration};
}

QStringList localFiles(const QMimeData* mime) {
    QStringList files;
    for (const QUrl& url : mime->urls()) {
        if (url.isLocalFile() && QFileInfo(url.toLocalFile()).isFile()) {
            files.append(url.toLocalFile());
        }
    }
    return files;
}

} // namespace

TimelineView::TimelineView(TimelineEditor& editor, QWidget* parent)
    : QWidget(parent), m_editor(editor), m_addTrackButton(new QToolButton(this)) {
    m_addTrackButton->setObjectName(QStringLiteral("addTrackButton"));
    m_addTrackButton->setText(QStringLiteral("+"));
    m_addTrackButton->setToolTip(tr("Add a track on top"));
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

void TimelineView::setThumbnails(const ThumbnailCache* thumbnails) {
    m_thumbnails = thumbnails;
    connect(thumbnails, &ThumbnailCache::ready, this, qOverload<>(&QWidget::update));
    update();
}

void TimelineView::setPixelsPerSecond(double pixelsPerSecond) {
    m_pixelsPerSecond = pixelsPerSecond;
    // Track heights follow the zoom.
    updateGeometry();
    m_scrollY = std::clamp(m_scrollY, 0, maxScrollY());
    placeAddTrackButton();
    emit contentWidthChanged();
    emit verticalRangeChanged();
    update();
}

int TimelineView::trackHeight() const {
    // Tracks share the room the panel has (a timeline dragged taller makes everything on it larger), and grow
    // with the zoom when that is more.
    const int tracks = std::max(m_editor.timeline().trackCount(), 1);
    const int filling = (height() - kRulerHeight - kAddTrackRowHeight) / tracks;
    return std::max(zoomTrackHeight(), std::min(filling, kMaxFillTrackHeight));
}

int TimelineView::zoomTrackHeight() const {
    if (m_pixelsPerSecond <= kBasePixelsPerSecond) {
        return kBaseTrackHeight;
    }
    const double growth = 1.0 + kTrackGrowthPerZoomDoubling * std::log2(m_pixelsPerSecond / kBasePixelsPerSecond);
    return std::min(kMaxTrackHeight, static_cast<int>(std::lround(kBaseTrackHeight * growth)));
}

void TimelineView::setSnapping(bool enabled, bool toClipEdges, bool toPlayhead) {
    m_snapping = enabled;
    m_snapToEdges = toClipEdges;
    m_snapToPlayhead = toPlayhead;
}

void TimelineView::setScrollX(int scrollX) {
    m_scrollX = scrollX;
    update();
}

void TimelineView::setScrollY(int scrollY) {
    const int clamped = std::clamp(scrollY, 0, maxScrollY());
    if (clamped != m_scrollY) {
        m_scrollY = clamped;
        placeAddTrackButton();
        update();
    }
}

int TimelineView::maxScrollY() const { return std::max(requiredHeight() - height(), 0); }

void TimelineView::setClipMenuActions(const QList<QAction*>& actions) { m_clipMenuActions = actions; }

QMenu* TimelineView::trackMenu(int track) {
    auto* menu = new QMenu(this);
    const Track& shown = m_editor.timeline().track(track);
    menu->addAction(tr("Insert track above"), this, [this, track] { m_editor.insertTrack(track + 1); });
    menu->addAction(tr("Insert track below"), this, [this, track] { m_editor.insertTrack(track); });
    menu->addAction(tr("Remove track"), this, [this, track] { m_editor.removeTrack(track); });
    menu->addAction(tr("Remove all empty tracks"), this, [this] { m_editor.removeEmptyTracks(); });
    menu->addSeparator();
    menu->addAction(tr("Rename track..."), this, [this, track] { renameTrack(track); });
    menu->addAction(tr("Select all media on track"), this, [this, track] { m_editor.selectTrack(track); })
        ->setEnabled(!shown.clips.isEmpty() && !shown.locked);
    menu->addSeparator();
    menu->addAction(shown.locked ? tr("Unlock track") : tr("Lock track"), this,
                    [this, track, locked = shown.locked] { m_editor.setTrackLocked(track, !locked); });
    menu->addAction(shown.enabled ? tr("Disable track") : tr("Enable track"), this,
                    [this, track, enabled = shown.enabled] { m_editor.setTrackEnabled(track, !enabled); });
    return menu;
}

QMenu* TimelineView::clipMenu(ClipId id) {
    auto* menu = new QMenu(this);
    for (QAction* action : m_clipMenuActions) {
        if (action == nullptr) {
            menu->addSeparator();
        } else {
            menu->addAction(action);
        }
    }
    if (!m_clipMenuActions.isEmpty()) {
        menu->addSeparator();
    }
    const int track = m_editor.timeline().trackOf(id);
    menu->addAction(tr("Select all media on track"), this, [this, track] { m_editor.selectTrack(track); });
    return menu;
}

void TimelineView::renameTrack(int track) {
    bool accepted = false;
    const QString name = QInputDialog::getText(this, tr("Rename track"), tr("Track name:"), QLineEdit::Normal,
                                               m_editor.timeline().trackName(track), &accepted);
    if (accepted) {
        m_editor.renameTrack(track, name);
    }
}

void TimelineView::contextMenuEvent(QContextMenuEvent* event) {
    const QPointF position = event->pos();
    const int track = trackAtY(position.y());
    if (track < 0 || track >= m_editor.timeline().trackCount()) {
        return;
    }
    QMenu* menu = nullptr;
    int clipTrack = -1;
    const ClipId id = position.x() >= kHeaderWidth ? clipAt(position, &clipTrack) : 0;
    if (id != 0 && !m_editor.timeline().track(clipTrack).locked) {
        // Right-clicking a clip outside the selection selects it, as in the reference editor.
        if (!m_editor.selection().contains(id)) {
            m_editor.selectClip(id, SelectMode::Replace);
        }
        menu = clipMenu(id);
        if (m_audioMode && m_editor.timeline().clip(id)->hasAudio) {
            menu->addSeparator();
            const int point = audioPointAt(position, id);
            if (point >= 0) {
                menu->addAction(tr("Remove audio point"), this, [this, id, point] { m_editor.removeAudioPoint(id, point); });
            }
            menu->addAction(tr("Add audio point here"), this,
                            [this, id, at = positionFor(position.x())] { m_editor.addAudioPoint(id, at); });
            menu->addAction(tr("Remove all audio points"), this, [this, id] { m_editor.removeAudioPoints({id}); })
                ->setEnabled(!m_editor.timeline().clip(id)->audio.points.isEmpty());
        }
    } else {
        menu = trackMenu(track);
    }
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->popup(event->globalPos());
}

int TimelineView::contentWidth() const {
    const std::int64_t shownUs = std::max(m_editor.timeline().durationUs() + kTrailingSpaceUs, kMinVisibleUs);
    return contentX(shownUs) + kContentPadding;
}

int TimelineView::visibleContentWidth() const { return std::max(width() - kHeaderWidth, 0); }

int TimelineView::contentX(std::int64_t positionUs) const {
    return static_cast<int>(std::lround(static_cast<double>(positionUs) / Timecode::kMicrosecondsPerSecond *
                                        m_pixelsPerSecond));
}

QPoint TimelineView::trackPoint(std::int64_t positionUs, int track) const {
    return {qRound(xFor(positionUs)), trackTop(track) + trackHeight() / 2};
}

QPoint TimelineView::rulerPoint(std::int64_t positionUs) const { return {qRound(xFor(positionUs)), kRulerHeight - 6}; }

// From the base height: the filled height depends on the widget's own height.
QSize TimelineView::sizeHint() const {
    return {800, kRulerHeight + kAddTrackRowHeight + m_editor.timeline().trackCount() * zoomTrackHeight()};
}

// The ruler, the add-track row and one track; more tracks scroll under the ruler.
QSize TimelineView::minimumSizeHint() const { return {kHeaderWidth + 100, kRulerHeight + kAddTrackRowHeight + trackHeight()}; }

void TimelineView::onEditorChanged() {
    updateGeometry();
    m_scrollY = std::clamp(m_scrollY, 0, maxScrollY());
    placeAddTrackButton();
    emit contentWidthChanged();
    emit verticalRangeChanged();
    update();
}

bool TimelineView::event(QEvent* event) {
    if (event->type() == QEvent::ToolTip) {
        auto* help = static_cast<QHelpEvent*>(event);
        const QString text = toolTipAt(help->pos());
        if (text.isEmpty()) {
            QToolTip::hideText();
            event->ignore();
        } else {
            QToolTip::showText(help->globalPos(), text, this);
        }
        return true;
    }
    return QWidget::event(event);
}

QString TimelineView::toolTipAt(QPointF position) const {
    if (inHandleRect().contains(position)) {
        return tr("<b>In point</b> (green): drag to start a playhead selection<br>Shift+Left moves it left");
    }
    if (outHandleRect().contains(position)) {
        return tr("<b>Out point</b> (red): drag to end a playhead selection<br>Shift+Right moves it right");
    }
    if (position.y() < kRulerHeight) {
        return position.x() >= kHeaderWidth ? tr("Click or drag to move the playhead") : QString();
    }
    const int track = trackAtY(position.y());
    if (position.x() < kHeaderWidth) {
        if (track >= 0 && track < m_editor.timeline().trackCount() && lockRect(track).contains(position.toPoint())) {
            return m_editor.timeline().track(track).locked ? tr("Unlock track") : tr("Lock track: edits leave it alone");
        }
        if (track >= 0 && track < m_editor.timeline().trackCount() && eyeRect(track).contains(position.toPoint())) {
            return m_editor.timeline().track(track).enabled ? tr("Disable track: leave it out of the preview, sound and production")
                                                            : tr("Enable track");
        }
        return {};
    }
    int clipTrack = -1;
    const ClipId id = clipAt(position, &clipTrack);
    if (id == 0) {
        return {};
    }
    const Clip* clip = m_editor.timeline().clip(id);
    constexpr int fps = TimelineEditor::kFramesPerSecond;
    QString kind = clip->kind == ClipKind::Callout ? tr("Callout") : clip->hasVideo ? tr("Video") : tr("Audio");
    if (m_audioMode && clip->hasAudio) {
        const int volume = qRound(100 * AudioEnvelope::volumeAt(clip->audio.points, TimelineEditor::sourceAt(*clip, positionFor(position.x()))));
        if (audioPointAt(position, id) >= 0) {
            return tr("<b>Audio point</b>: volume %1 %<br>Drag to change · right-click to remove").arg(volume);
        }
        if (onVolumeLine(position, id)) {
            return tr("<b>Volume</b> %1 %<br>Double-click to add an audio point · drag to move the whole line").arg(volume);
        }
    }
    if (edgeAt(position, id)) {
        return tr("Drag to trim · Shift: ripple trim");
    }
    return tr("<b>%1</b> (%2)<br>%3 – %4, length %5<br><span style='color:#a3a8b0'>Drag to move · Ctrl: no snapping · "
              "Shift: ripple move</span>")
        .arg(clip->name.toHtmlEscaped(), kind, Timecode::format(clip->startUs, fps), Timecode::format(clip->endUs(), fps),
             Timecode::format(clip->durationUs, fps));
}

void TimelineView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), Colors::deep);
    paintTracks(painter);
    paintDropGhost(painter);
    if (m_snapGuideUs && (m_dragStarted || m_dropActive)) {
        const qreal x = xFor(*m_snapGuideUs);
        painter.setPen(QPen(Colors::selection, 1.5, Qt::DashLine));
        painter.drawLine(QPointF(x, kRulerHeight), QPointF(x, height()));
    }
    if (m_drag == DragMode::Marquee && m_dragStarted) {
        QColor fill = Colors::selection;
        fill.setAlpha(40);
        painter.setPen(QPen(Colors::selection, 1));
        painter.setBrush(fill);
        painter.drawRect(marqueeRect().intersected(QRectF(kHeaderWidth, kRulerHeight, width(), height())));
    }
    paintRuler(painter);
    paintPlayhead(painter);
}

void TimelineView::paintRuler(QPainter& painter) const {
    QLinearGradient background(0, 0, 0, kRulerHeight);
    background.setColorAt(0, Colors::raised);
    background.setColorAt(1, Colors::window);
    painter.fillRect(0, 0, width(), kRulerHeight, background);
    painter.setPen(Colors::shadow);
    painter.drawLine(0, kRulerHeight - 1, width(), kRulerHeight - 1);

    // The playhead selection shows as a band on the ruler too.
    const TimeRange range = m_editor.range();
    if (!range.isEmpty()) {
        QColor band = Colors::accent;
        band.setAlpha(70);
        painter.fillRect(QRectF(xFor(range.startUs), 0, xFor(range.endUs) - xFor(range.startUs), kRulerHeight - 1), band);
    }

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
    font.setPixelSize(10);
    painter.setFont(font);
    for (std::int64_t tick = firstUs; tick <= lastUs; tick += minorUs) {
        const int x = qRound(xFor(tick));
        const bool major = tick % majorUs == 0;
        painter.setPen(major ? Colors::textMuted : Colors::textDim);
        painter.drawLine(x, major ? kRulerHeight - 11 : kRulerHeight - 5, x, kRulerHeight - 2);
        if (major) {
            painter.setPen(Colors::textMuted);
            painter.drawText(x + 4, kRulerHeight - 14, Timecode::format(tick, TimelineEditor::kFramesPerSecond));
        }
    }
    painter.restore();

    painter.fillRect(0, 0, kHeaderWidth, kRulerHeight, background);
    painter.setPen(Colors::textDim);
    QFont label = painter.font();
    label.setPixelSize(10);
    label.setBold(true);
    painter.setFont(label);
    painter.drawText(QRect(14, 0, kHeaderWidth - 14, kRulerHeight), Qt::AlignVCenter | Qt::AlignLeft, tr("TIMELINE"));
    painter.setPen(Colors::shadow);
    painter.drawLine(kHeaderWidth - 1, 0, kHeaderWidth - 1, kRulerHeight);
}

void TimelineView::paintTracks(QPainter& painter) const {
    const Timeline& timeline = m_editor.timeline();
    const TimeRange range = m_editor.range();

    for (int index = 0; index < timeline.trackCount(); ++index) {
        const Track& track = timeline.track(index);
        const int top = trackTop(index);
        painter.fillRect(kHeaderWidth, top, width() - kHeaderWidth, trackHeight(), index % 2 == 0 ? kRowA : kRowB);
        if (track.locked) {
            // Hatching shows the track is out of reach of edits.
            painter.save();
            painter.setClipRect(kHeaderWidth, top, width() - kHeaderWidth, trackHeight());
            painter.setPen(QPen(QColor(255, 255, 255, 14), 6));
            for (int x = kHeaderWidth - trackHeight(); x < width(); x += 18) {
                painter.drawLine(x, top + trackHeight(), x + trackHeight(), top);
            }
            painter.restore();
        }
        painter.setPen(Colors::shadow);
        painter.drawLine(0, top, width(), top);

        painter.save();
        painter.setClipRect(kHeaderWidth, top, width() - kHeaderWidth, trackHeight());
        // A disabled track's clips stay visible but faded: they are out of the scene.
        painter.setOpacity(track.enabled ? 1.0 : 0.35);
        for (const Clip& clip : track.clips) {
            paintClip(painter, clip, index, clip.startUs, clip.durationUs, false);
        }
        painter.restore();

        paintTrackHeader(painter, index);
    }

    const int addRowTop = trackTop(timeline.trackCount() - 1) - kAddTrackRowHeight;
    painter.setPen(QPen(Colors::border, 1, Qt::DashLine));
    painter.drawLine(kHeaderWidth, addRowTop + kAddTrackRowHeight - 1, width(), addRowTop + kAddTrackRowHeight - 1);

    if (timeline.clipIds().isEmpty()) {
        painter.setPen(Colors::textDim);
        const QRect area(kHeaderWidth, kRulerHeight, width() - kHeaderWidth, height() - kRulerHeight);
        painter.drawText(area, Qt::AlignCenter, tr("Drag clips here from the Clip Bin, or drop media files"));
    }

    if (!range.isEmpty()) {
        QColor shade = Colors::accent;
        shade.setAlpha(38);
        const int top = trackTop(timeline.trackCount() - 1);
        painter.fillRect(QRectF(xFor(range.startUs), top, xFor(range.endUs) - xFor(range.startUs), height() - top)
                             .intersected(QRectF(kHeaderWidth, 0, width(), height())),
                         shade);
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
}

void TimelineView::paintTrackHeader(QPainter& painter, int index) const {
    const Track& track = m_editor.timeline().track(index);
    const int top = trackTop(index);
    QLinearGradient background(0, 0, kHeaderWidth, 0);
    background.setColorAt(0, Colors::raised);
    background.setColorAt(1, Colors::window);
    painter.fillRect(0, top, kHeaderWidth, trackHeight(), background);
    painter.setPen(Colors::shadow);
    painter.drawLine(0, top, kHeaderWidth, top);
    painter.drawLine(kHeaderWidth - 1, top, kHeaderWidth - 1, top + trackHeight());

    QFont font = painter.font();
    font.setPixelSize(12);
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(track.locked || !track.enabled ? Colors::textDim : Colors::text);
    const QRect nameRect(14, top, kHeaderWidth - 74, trackHeight());
    painter.drawText(nameRect, Qt::AlignVCenter | Qt::AlignLeft,
                     QFontMetrics(font).elidedText(m_editor.timeline().trackName(index), Qt::ElideRight, nameRect.width()));

    // Eye: closed when the track is left out of the scene.
    Icons::paint(painter, track.enabled ? IconKind::Eye : IconKind::EyeOff, QRectF(eyeRect(index)),
                 track.enabled ? Colors::textDim : Colors::outPoint);

    // Padlock: closed and highlighted when locked.
    const QRect lock = lockRect(index);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor color = track.locked ? Colors::selection : Colors::textDim;
    painter.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(track.locked ? color : Qt::transparent);
    const QRectF body(lock.left() + 1, lock.top() + 7, lock.width() - 2, lock.height() - 7);
    painter.drawRoundedRect(body, 2, 2);
    QPainterPath shackle;
    const qreal left = body.left() + 3;
    const qreal right = body.right() - 3;
    shackle.moveTo(left, body.top());
    shackle.lineTo(left, lock.top() + 4);
    shackle.arcTo(QRectF(left, lock.top(), right - left, 8), 180, -180);
    shackle.lineTo(right, track.locked ? body.top() : lock.top() + 3);
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(shackle);
    painter.restore();
}

void TimelineView::paintClip(QPainter& painter, const Clip& clip, int track, std::int64_t startUs,
                             std::int64_t durationUs, bool ghost) const {
    const QRectF box(xFor(startUs), trackTop(track) + kClipInset,
                     static_cast<double>(durationUs) / Timecode::kMicrosecondsPerSecond * m_pixelsPerSecond,
                     trackHeight() - 2 * kClipInset);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(box, kClipRadius, kClipRadius);

    if (ghost) {
        QColor fill = Colors::accent;
        fill.setAlpha(70);
        painter.setPen(QPen(Qt::white, 1.2, Qt::DashLine));
        painter.setBrush(fill);
        painter.drawPath(shape);
        painter.restore();
        return;
    }

    const QColor base = clipColor(clip);
    const bool selected = m_editor.selection().contains(clip.id);
    if (selected) {
        // A soft glow around the selection.
        QColor glow = Colors::selection;
        glow.setAlpha(70);
        painter.setPen(QPen(glow, 6));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(shape);
    }

    painter.setClipPath(shape, Qt::IntersectClip);
    QLinearGradient fill(box.topLeft(), box.bottomLeft());
    fill.setColorAt(0, base.lighter(selected ? 135 : 118));
    fill.setColorAt(1, base.darker(115));
    painter.fillRect(box, fill);

    const QRectF title(box.left(), box.top(), box.width(), kClipTitleHeight);
    const QRectF body = box.adjusted(0, kClipTitleHeight, 0, 0);
    QRectF picture = body;
    if (clip.hasAudio) {
        const QRectF strip = audioStrip(clip, track);
        picture.setBottom(strip.top());
        painter.fillRect(strip, Colors::audioClip.darker(150));
        paintWaveform(painter, clip, strip.adjusted(0, 2, 0, -2));
        if (m_audioMode) {
            paintVolumeLine(painter, clip, strip);
        }
    }
    if (clip.hasVideo && picture.height() > 4) {
        paintThumbnails(painter, clip, picture);
    }
    if (clip.kind == ClipKind::Callout) {
        QFont font = painter.font();
        font.setPixelSize(12);
        font.setItalic(true);
        painter.setFont(font);
        painter.setPen(QColor(255, 255, 255, 200));
        painter.drawText(body.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft,
                         QFontMetrics(font).elidedText(QStringLiteral("“%1”").arg(clip.text), Qt::ElideRight,
                                                       qMax(0, qRound(body.width() - 16))));
    }

    painter.fillRect(title, QColor(0, 0, 0, 90));
    const double iconSize = 11;
    const double visibleLeft = std::max(title.left(), static_cast<double>(kHeaderWidth));
    if (title.width() > 26) {
        Icons::paint(painter, clipIcon(clip), QRectF(visibleLeft + 5, title.top() + 3, iconSize, iconSize), Qt::white);
        QFont font = painter.font();
        font.setPixelSize(11);
        font.setItalic(false);
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(Qt::white);
        const QRectF text(visibleLeft + 20, title.top(), title.right() - visibleLeft - 24, title.height());
        painter.drawText(text, Qt::AlignVCenter | Qt::AlignLeft,
                         QFontMetrics(font).elidedText(clip.name, Qt::ElideRight, qMax(0, qRound(text.width()))));
    }

    painter.setClipping(false);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(selected ? QPen(Colors::selection, 2) : QPen(base.lighter(160), 1));
    painter.drawPath(shape);
    painter.restore();
}

void TimelineView::setAudioMode(bool on) {
    if (m_audioMode != on) {
        m_audioMode = on;
        update();
    }
}

QRectF TimelineView::audioStrip(const Clip& clip, int track) const {
    const QRectF body(xFor(clip.startUs), trackTop(track) + kClipInset + kClipTitleHeight,
                      static_cast<double>(clip.durationUs) / Timecode::kMicrosecondsPerSecond * m_pixelsPerSecond,
                      trackHeight() - 2 * kClipInset - kClipTitleHeight);
    // In audio mode the sound takes the whole clip, so the line has room to be dragged.
    const double height = clip.hasVideo && !m_audioMode ? body.height() * kAudioStripShare : body.height();
    return {body.left(), body.bottom() - height, body.width(), height};
}

double TimelineView::yForVolume(const QRectF& strip, double volume) const {
    const double top = strip.top() + kVolumeStripMargin;
    const double bottom = strip.bottom() - kVolumeStripMargin;
    return bottom - std::clamp(volume / kVolumeDisplayMax, 0.0, 1.0) * (bottom - top);
}

double TimelineView::volumeForY(const QRectF& strip, double y) const {
    const double top = strip.top() + kVolumeStripMargin;
    const double bottom = strip.bottom() - kVolumeStripMargin;
    return std::clamp((bottom - y) / std::max(bottom - top, 1.0), 0.0, 1.0) * kVolumeDisplayMax;
}

const QVector<AudioPoint>& TimelineView::shownPoints(const Clip& clip) const {
    const bool dragging = m_drag == DragMode::AudioPoint || m_drag == DragMode::AudioLine;
    return dragging && m_dragStarted && clip.id == m_dragClip ? m_dragPoints : clip.audio.points;
}

QPoint TimelineView::volumeLinePoint(ClipId id, std::int64_t positionUs) const {
    const Clip* clip = m_editor.timeline().clip(id);
    if (clip == nullptr) {
        return {};
    }
    const QRectF strip = audioStrip(*clip, m_editor.timeline().trackOf(id));
    const double volume = AudioEnvelope::volumeAt(shownPoints(*clip), TimelineEditor::sourceAt(*clip, positionUs));
    return {qRound(xFor(positionUs)), qRound(yForVolume(strip, volume))};
}

QPoint TimelineView::audioPointPosition(ClipId id, int index) const {
    const Clip* clip = m_editor.timeline().clip(id);
    if (clip == nullptr || index < 0 || index >= shownPoints(*clip).size()) {
        return {};
    }
    const AudioPoint& point = shownPoints(*clip).at(index);
    return volumeLinePoint(id, clip->startUs + point.sourceUs - clip->sourceInUs);
}

void TimelineView::paintVolumeLine(QPainter& painter, const Clip& clip, const QRectF& strip) const {
    const QVector<AudioPoint>& points = shownPoints(clip);
    const auto at = [&](std::int64_t sourceUs) {
        const double x = xFor(clip.startUs + sourceUs - clip.sourceInUs);
        return QPointF(x, yForVolume(strip, AudioEnvelope::volumeAt(points, sourceUs)));
    };
    const std::int64_t first = clip.sourceInUs;
    const std::int64_t last = clip.sourceInUs + clip.durationUs;
    QPolygonF line{at(first)};
    for (const AudioPoint& point : points) {
        if (point.sourceUs > first && point.sourceUs < last) {
            line.append(at(point.sourceUs));
        }
    }
    line.append(at(last));
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    // A faint band under the line shows the volume as an area, as the reference editor's audio editing does.
    QPolygonF area = line;
    area.append(QPointF(line.last().x(), strip.bottom()));
    area.append(QPointF(line.first().x(), strip.bottom()));
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(Colors::volumeLine.red(), Colors::volumeLine.green(), Colors::volumeLine.blue(), 40));
    painter.drawPolygon(area);
    painter.setPen(QPen(Colors::volumeLine, 2));
    painter.setBrush(Qt::NoBrush);
    painter.drawPolyline(line);
    painter.setPen(QPen(Qt::white, 1.5));
    painter.setBrush(Colors::volumeLine);
    for (const AudioPoint& point : points) {
        if (point.sourceUs >= first && point.sourceUs <= last) {
            painter.drawEllipse(at(point.sourceUs), kAudioPointRadius, kAudioPointRadius);
        }
    }
    painter.restore();
}

int TimelineView::audioPointAt(QPointF position, ClipId id) const {
    const Clip* clip = m_editor.timeline().clip(id);
    if (clip == nullptr || !clip->hasAudio) {
        return -1;
    }
    for (int index = 0; index < clip->audio.points.size(); ++index) {
        const QPoint point = audioPointPosition(id, index);
        if (QLineF(position, point).length() <= kAudioPointRadius + 3) {
            return index;
        }
    }
    return -1;
}

bool TimelineView::onVolumeLine(QPointF position, ClipId id) const {
    const Clip* clip = m_editor.timeline().clip(id);
    if (clip == nullptr || !clip->hasAudio || !audioStrip(*clip, m_editor.timeline().trackOf(id)).contains(position)) {
        return false;
    }
    return std::abs(position.y() - volumeLinePoint(id, positionFor(position.x())).y()) <= kVolumeLineGrabPx;
}

bool TimelineView::pressOnVolumeLine(QPointF position, ClipId id) {
    const Clip* clip = m_editor.timeline().clip(id);
    if (clip == nullptr || !clip->hasAudio || m_editor.timeline().track(m_editor.timeline().trackOf(id)).locked) {
        return false;
    }
    const int index = audioPointAt(position, id);
    if (index < 0 && !onVolumeLine(position, id)) {
        return false;
    }
    m_dragClip = id;
    m_dragPoints = clip->audio.points;
    m_dragPointIndex = index;
    m_drag = index >= 0 ? DragMode::AudioPoint : DragMode::AudioLine;
    m_dragBasePoints = clip->audio.points.isEmpty() ? QVector<AudioPoint>{{clip->sourceInUs, 1.0}} : clip->audio.points;
    m_dragStartVolume = AudioEnvelope::volumeAt(clip->audio.points, TimelineEditor::sourceAt(*clip, positionFor(position.x())));
    if (!m_editor.selection().contains(id)) {
        m_editor.selectClip(id, SelectMode::Replace);
    }
    return true;
}

void TimelineView::updateVolumeDrag(QPointF position) {
    const Clip* clip = m_editor.timeline().clip(m_dragClip);
    if (clip == nullptr) {
        return;
    }
    const QRectF strip = audioStrip(*clip, m_editor.timeline().trackOf(m_dragClip));
    const double volume = volumeForY(strip, position.y());
    if (m_drag == DragMode::AudioPoint) {
        // A point moves between its neighbours and stays inside the clip.
        const QVector<AudioPoint>& base = clip->audio.points;
        std::int64_t earliest = clip->sourceInUs;
        std::int64_t latest = clip->sourceInUs + clip->durationUs;
        if (m_dragPointIndex > 0) {
            earliest = std::max(earliest, base.at(m_dragPointIndex - 1).sourceUs + 1);
        }
        if (m_dragPointIndex + 1 < base.size()) {
            latest = std::min(latest, base.at(m_dragPointIndex + 1).sourceUs - 1);
        }
        const std::int64_t source = std::clamp(TimelineEditor::sourceAt(*clip, positionFor(position.x())), earliest, std::max(earliest, latest));
        m_dragPoints = base;
        m_dragPoints[m_dragPointIndex] = {source, volume};
    } else {
        // The whole line moves up or down in proportion.
        const double factor = volume / std::max(m_dragStartVolume, 0.01);
        m_dragPoints.clear();
        for (const AudioPoint& point : m_dragBasePoints) {
            m_dragPoints.append({point.sourceUs, std::clamp(point.volume * factor, 0.0, AudioEnvelope::kMaxVolume)});
        }
    }
    update();
}

void TimelineView::mouseDoubleClickEvent(QMouseEvent* event) {
    const QPointF position = event->position();
    int track = -1;
    const ClipId id = m_audioMode && position.x() >= kHeaderWidth ? clipAt(position, &track) : 0;
    const Clip* clip = id != 0 ? m_editor.timeline().clip(id) : nullptr;
    if (clip != nullptr && clip->hasAudio && !m_editor.timeline().track(track).locked && audioStrip(*clip, track).contains(position)) {
        m_drag = DragMode::None;
        m_editor.addAudioPoint(id, positionFor(position.x()));
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}
void TimelineView::paintThumbnails(QPainter& painter, const Clip& clip, const QRectF& area) const {
    const Thumbnails* thumbnails = m_thumbnails != nullptr ? m_thumbnails->thumbnails(clip.mediaPath) : nullptr;
    if (thumbnails == nullptr || thumbnails->frames.isEmpty()) {
        return;
    }
    const QImage& sample = thumbnails->frames.first();
    const double tileWidth = std::max(8.0, area.height() * sample.width() / std::max(1, sample.height()));
    const double visibleLeft = std::max(area.left(), static_cast<double>(kHeaderWidth));
    // Tiles stay put relative to the clip while scrolling.
    double x = area.left() + std::floor((visibleLeft - area.left()) / tileWidth) * tileWidth;
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    for (; x < std::min(area.right(), static_cast<double>(width())); x += tileWidth) {
        const double sourceUs = clip.sourceInUs + (x - area.left()) / m_pixelsPerSecond * Timecode::kMicrosecondsPerSecond;
        const auto index = std::clamp<qsizetype>(static_cast<qsizetype>(sourceUs / std::max<std::int64_t>(thumbnails->intervalUs, 1)), 0,
                                                 thumbnails->frames.size() - 1);
        painter.drawImage(QRectF(x, area.top(), tileWidth, area.height()), thumbnails->frames.at(index));
    }
    // A thin shade keeps the title and the waveform readable over bright pictures.
    QLinearGradient shade(area.topLeft(), area.bottomLeft());
    shade.setColorAt(0, QColor(0, 0, 0, 40));
    shade.setColorAt(1, QColor(0, 0, 0, 0));
    painter.fillRect(area, shade);
}

void TimelineView::paintWaveform(QPainter& painter, const Clip& clip, const QRectF& area) const {
    const Waveform* waveform = m_waveforms != nullptr ? m_waveforms->waveform(clip.mediaPath) : nullptr;
    if (waveform == nullptr || waveform->peaks.isEmpty()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(Colors::waveform);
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
        // The waveform follows the volume line, so fades and silenced parts show.
        const double volume = AudioEnvelope::volumeAt(shownPoints(clip), static_cast<std::int64_t>(fromUs));
        const double extent = std::clamp(std::sqrt(peak) * halfHeight * volume, 0.5, halfHeight);
        painter.drawLine(QPointF(x, centre - extent), QPointF(x, centre + extent));
    }
    painter.restore();
}

void TimelineView::paintPlayhead(QPainter& painter) const {
    const TimeRange range = m_editor.range();
    painter.save();
    painter.setClipRect(kHeaderWidth, 0, width() - kHeaderWidth, height());
    painter.setRenderHint(QPainter::Antialiasing);

    const qreal inX = xFor(range.startUs);
    const qreal outX = xFor(range.endUs);
    const qreal headX = xFor(m_editor.playheadUs());
    if (!range.isEmpty()) {
        QColor in = Colors::inPoint;
        QColor out = Colors::outPoint;
        in.setAlpha(170);
        out.setAlpha(170);
        painter.setPen(QPen(in, 1));
        painter.drawLine(QPointF(inX, kRulerHeight), QPointF(inX, height()));
        painter.setPen(QPen(out, 1));
        painter.drawLine(QPointF(outX, kRulerHeight), QPointF(outX, height()));
    }

    // The playhead line, with a dark edge so it reads over light clips.
    painter.setPen(QPen(QColor(0, 0, 0, 120), 3));
    painter.drawLine(QPointF(headX, kHeadTop + kHeadBody), QPointF(headX, height()));
    painter.setPen(QPen(Colors::text, 1.2));
    painter.drawLine(QPointF(headX, kHeadTop + kHeadBody), QPointF(headX, height()));

    // The in (green) and out (red) handles sit at the foot of the head, at the ends of the selection.
    const auto handle = [&painter](const QRectF& rect, const QColor& color) {
        QPainterPath path;
        path.addRoundedRect(rect, 3, 3);
        QLinearGradient fill(rect.topLeft(), rect.bottomLeft());
        fill.setColorAt(0, color.lighter(125));
        fill.setColorAt(1, color.darker(115));
        painter.setPen(QPen(QColor(255, 255, 255, 210), 1));
        painter.setBrush(fill);
        painter.drawPath(path);
    };
    handle(inHandleRect(), Colors::inPoint);
    handle(outHandleRect(), Colors::outPoint);

    // The head: a rounded tab pointing down at the timeline.
    QPainterPath head;
    const double half = kHeadWidth / 2;
    head.moveTo(headX - half + 3, kHeadTop);
    head.lineTo(headX + half - 3, kHeadTop);
    head.quadTo(headX + half, kHeadTop, headX + half, kHeadTop + 3);
    head.lineTo(headX + half, kHeadTop + kHeadBody - 4);
    head.lineTo(headX, kHeadTop + kHeadBody + kHeadPoint - 4);
    head.lineTo(headX - half, kHeadTop + kHeadBody - 4);
    head.lineTo(headX - half, kHeadTop + 3);
    head.quadTo(headX - half, kHeadTop, headX - half + 3, kHeadTop);
    QLinearGradient headFill(0, kHeadTop, 0, kHeadTop + kHeadBody);
    headFill.setColorAt(0, QColor(0xf7, 0xf8, 0xfa));
    headFill.setColorAt(1, QColor(0xc4, 0xc9, 0xd1));
    painter.setPen(QPen(Colors::shadow, 1));
    painter.setBrush(headFill);
    painter.drawPath(head);
    painter.setPen(QPen(QColor(0x7a, 0x80, 0x8a), 1));
    for (const double y : {kHeadTop + 5.0, kHeadTop + 8.0}) {
        painter.drawLine(QPointF(headX - 3, y), QPointF(headX + 3, y));
    }
    painter.restore();
}

void TimelineView::paintDropGhost(QPainter& painter) const {
    if (!m_dropActive) {
        return;
    }
    const bool newTrack = m_dropTrack >= m_editor.timeline().trackCount();
    const int top = newTrack ? trackTop(m_editor.timeline().trackCount() - 1) - kAddTrackRowHeight : trackTop(m_dropTrack);
    const int rowHeight = newTrack ? kAddTrackRowHeight : trackHeight();
    const QRectF box(xFor(m_dropStartUs), top + kClipInset,
                     static_cast<double>(m_dropDurationUs) / Timecode::kMicrosecondsPerSecond * m_pixelsPerSecond,
                     rowHeight - 2 * kClipInset);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setClipRect(kHeaderWidth, kRulerHeight, width() - kHeaderWidth, height());
    QColor fill = Colors::accent;
    fill.setAlpha(80);
    painter.setPen(QPen(Colors::accentLight, 1.5, Qt::DashLine));
    painter.setBrush(fill);
    painter.drawRoundedRect(box, kClipRadius, kClipRadius);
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

    if (inHandleRect().contains(position)) {
        m_drag = DragMode::RangeIn;
        return;
    }
    if (outHandleRect().contains(position)) {
        m_drag = DragMode::RangeOut;
        return;
    }
    if (position.y() < kRulerHeight) {
        if (position.x() >= kHeaderWidth) {
            m_drag = DragMode::Playhead;
            // Like Camtasia: moving the playhead keeps the playhead selection (green to red handle).
            m_editor.movePlayhead(positionFor(position.x()));
            emit userSeeked();
        }
        return;
    }

    const int track = trackAtY(position.y());
    if (position.x() < kHeaderWidth) {
        if (track >= 0 && track < m_editor.timeline().trackCount() && lockRect(track).contains(position.toPoint())) {
            m_editor.setTrackLocked(track, !m_editor.timeline().track(track).locked);
        } else if (track >= 0 && track < m_editor.timeline().trackCount() && eyeRect(track).contains(position.toPoint())) {
            m_editor.setTrackEnabled(track, !m_editor.timeline().track(track).enabled);
        }
        return;
    }

    int clipTrack = -1;
    const ClipId id = clipAt(position, &clipTrack);
    if (id != 0) {
        // In audio mode the volume line and its points come before moving and trimming the clip.
        if (m_audioMode && pressOnVolumeLine(position, id)) {
            return;
        }
        pressOnClip(event, id, clipTrack);
        return;
    }
    // Empty space: a click moves the playhead there, a drag draws a selection box. Ctrl/Shift add to the selection.
    m_drag = DragMode::Marquee;
    m_marqueeEnd = position;
    const bool adding = (event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) != 0;
    m_marqueeBase = adding ? m_editor.selection() : QSet<ClipId>{};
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
        // The playhead snaps to clip edges and the selection's ends (Ctrl: no snapping).
        m_editor.movePlayhead(snapped(positionFor(position.x()), {}, event->modifiers(), false, true));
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
    case DragMode::Marquee:
        updateMarquee(position);
        break;
    case DragMode::AudioPoint:
    case DragMode::AudioLine:
        updateVolumeDrag(position);
        break;
    case DragMode::None:
        break;
    }
}

QRectF TimelineView::marqueeRect() const { return QRectF(m_pressPosition, m_marqueeEnd).normalized(); }

void TimelineView::updateMarquee(QPointF position) {
    m_marqueeEnd = position;
    const QRectF area = marqueeRect();
    QSet<ClipId> touched = m_marqueeBase;
    const Timeline& timeline = m_editor.timeline();
    for (int index = 0; index < timeline.trackCount(); ++index) {
        const QRectF row(kHeaderWidth, trackTop(index), width() - kHeaderWidth, trackHeight());
        if (!row.intersects(area)) {
            continue;
        }
        for (const Clip& clip : timeline.track(index).clips) {
            if (xFor(clip.startUs) < area.right() && xFor(clip.endUs()) > area.left()) {
                touched.insert(clip.id);
            }
        }
    }
    m_editor.setSelection(touched);
    update();
}

void TimelineView::updateMove(QPointF position, Qt::KeyboardModifiers modifiers) {
    const Timeline& timeline = m_editor.timeline();
    m_ripple = (modifiers & Qt::ShiftModifier) != 0;

    // Every start and end of the dragged clips can snap (not only the clip under the mouse): the closest one wins.
    std::int64_t delta = positionFor(position.x()) - positionFor(m_pressPosition.x());
    std::int64_t earliest = std::numeric_limits<std::int64_t>::max();
    QVector<std::int64_t> edges;
    for (const ClipId id : m_dragClips) {
        const Clip* clip = timeline.clip(id);
        earliest = std::min(earliest, clip->startUs);
        edges << clip->startUs << clip->endUs();
    }
    const std::optional<QVector<std::int64_t>> targets = snapTargets(m_dragClips, modifiers, true, false);
    if (targets) {
        QVector<std::int64_t> moved;
        for (const std::int64_t edge : edges) {
            moved << edge + delta;
        }
        if (const auto snap = Snapping::snapEdges(moved, *targets, snapThresholdUs())) {
            delta += snap->offsetUs;
        }
    }
    delta = std::max(delta, -earliest);

    int trackDelta = 0;
    const int hovered = trackAtY(position.y());
    if (hovered >= 0) {
        trackDelta = std::clamp(hovered, 0, timeline.trackCount() - 1) - m_dragTrack;
    }
    // Where the move would collide, the clips slide as far as they can: they stop touching the neighbour in the way.
    if (m_editor.moveClips(m_dragClips, trackDelta, delta, m_ripple, false)) {
        m_moveTrackDelta = trackDelta;
        m_moveTimeDelta = delta;
    } else {
        const int track = m_moveTrackDelta;
        m_moveTimeDelta = Snapping::reachable(m_moveTimeDelta, delta, [&](std::int64_t d) {
            return m_editor.moveClips(m_dragClips, track, d, m_ripple, false);
        });
    }
    // The guide shows the edge that sits on a target now (snapped, or stopped at a neighbour).
    m_snapGuideUs.reset();
    if (targets) {
        for (const std::int64_t edge : edges) {
            if (targets->contains(edge + m_moveTimeDelta)) {
                m_snapGuideUs = edge + m_moveTimeDelta;
                break;
            }
        }
    }
    update();
}

void TimelineView::updateTrim(QPointF position, Qt::KeyboardModifiers modifiers) {
    m_ripple = (modifiers & Qt::ShiftModifier) != 0;
    const std::int64_t target = snapped(positionFor(position.x()), {m_dragClip}, modifiers);
    const ClipEdge edge = m_drag == DragMode::TrimStart ? ClipEdge::Start : ClipEdge::End;
    // Past a neighbour or the end of the media the edge stops right there instead of where the mouse last was valid.
    m_trimUs = Snapping::reachable(m_trimUs, target, [&](std::int64_t at) {
        return m_editor.trimClip(m_dragClip, edge, at, m_ripple, false);
    });
    update();
}
void TimelineView::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        return;
    }
    const DragMode drag = std::exchange(m_drag, DragMode::None);
    m_snapGuideUs.reset();
    if (!m_dragStarted) {
        if (drag == DragMode::Move && m_selectOnRelease) {
            m_editor.selectClip(m_dragClip, SelectMode::Replace);
        } else if (drag == DragMode::Marquee) {
            if (m_marqueeBase.isEmpty()) {
                m_editor.clearSelection();
            }
            m_editor.setPlayhead(positionFor(event->position().x()));
            emit userSeeked();
        }
        return;
    }
    m_dragStarted = false;
    if (drag == DragMode::AudioPoint || drag == DragMode::AudioLine) {
        m_editor.setAudioPoints(m_dragClip, m_dragPoints);
    } else if (drag == DragMode::Move) {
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
    } else if (maxScrollY() > 0) {
        emit verticalScrollRequested(steps * trackHeight() / 2);
        event->accept();
    } else {
        event->ignore();
    }
}

void TimelineView::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasFormat(QString::fromLatin1(kMediaMimeType)) || !localFiles(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
    }
}

void TimelineView::dragMoveEvent(QDragMoveEvent* event) {
    const QMimeData* mime = event->mimeData();
    // Files from the file manager are not probed yet; their ghost has the length of a still.
    const qint64 duration = mime->hasFormat(QString::fromLatin1(kMediaMimeType)) ? readPayload(mime).second : 0;
    m_dropActive = true;
    m_dropDurationUs = duration > 0 ? duration : Timeline::kDefaultStillDurationUs;
    m_dropTrack = std::max(trackAtY(event->position().y()), 0);
    // Either end of the clip being dropped snaps.
    std::int64_t start = positionFor(event->position().x());
    m_snapGuideUs.reset();
    if (const auto targets = snapTargets({}, event->modifiers(), true, false)) {
        if (const auto snap = Snapping::snapEdges({start, start + m_dropDurationUs}, *targets, snapThresholdUs())) {
            start += snap->offsetUs;
            m_snapGuideUs = snap->targetUs;
        }
    }
    m_dropStartUs = std::max<std::int64_t>(start, 0);
    event->acceptProposedAction();
    update();
}

void TimelineView::dragLeaveEvent(QDragLeaveEvent*) {
    m_dropActive = false;
    m_snapGuideUs.reset();
    update();
}

void TimelineView::dropEvent(QDropEvent* event) {
    const QMimeData* mime = event->mimeData();
    m_dropActive = false;
    m_snapGuideUs.reset();
    event->acceptProposedAction();
    update();
    if (mime->hasFormat(QString::fromLatin1(kMediaMimeType))) {
        emit mediaDropped(readPayload(mime).first, m_dropTrack, m_dropStartUs);
    } else {
        emit filesDropped(localFiles(mime), m_dropTrack, m_dropStartUs);
    }
}

void TimelineView::resizeEvent(QResizeEvent*) {
    update();
    m_scrollY = std::clamp(m_scrollY, 0, maxScrollY());
    placeAddTrackButton();
    emit contentWidthChanged();
    emit verticalRangeChanged();
}

void TimelineView::updateCursor(QPointF position) {
    if (inHandleRect().contains(position) || outHandleRect().contains(position)) {
        setCursor(Qt::SizeHorCursor);
        return;
    }
    const ClipId id = position.y() >= kRulerHeight && position.x() >= kHeaderWidth ? clipAt(position) : 0;
    if (id != 0 && m_audioMode && audioPointAt(position, id) >= 0) {
        setCursor(Qt::SizeAllCursor);
    } else if (id != 0 && m_audioMode && onVolumeLine(position, id)) {
        setCursor(Qt::SizeVerCursor);
    } else if (id != 0) {
        setCursor(edgeAt(position, id) ? Qt::SizeHorCursor : Qt::OpenHandCursor);
    } else {
        setCursor(Qt::ArrowCursor);
    }
}

void TimelineView::placeAddTrackButton() {
    const int rowTop = trackTop(m_editor.timeline().trackCount() - 1) - kAddTrackRowHeight;
    const int side = kAddTrackRowHeight - 10;
    m_addTrackButton->setGeometry(kHeaderWidth - side - 12, rowTop + 5, side, side);
    // Scrolled under the ruler, it is out of reach.
    m_addTrackButton->setVisible(rowTop + 5 >= kRulerHeight);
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
    return {xFor(m_editor.range().startUs) - kHandleWidth - 1, kRulerHeight - kHandleHeight - 2, kHandleWidth, kHandleHeight};
}

QRectF TimelineView::outHandleRect() const {
    return {xFor(m_editor.range().endUs) + 1, kRulerHeight - kHandleHeight - 2, kHandleWidth, kHandleHeight};
}

QRect TimelineView::eyeRect(int track) const { return {kHeaderWidth - 56, trackTop(track) + (trackHeight() - 18) / 2, 18, 18}; }

QRect TimelineView::lockRect(int track) const {
    return {kHeaderWidth - 32, trackTop(track) + (trackHeight() - 18) / 2, 14, 18};
}

int TimelineView::trackTop(int index) const { return height() + m_scrollY - (index + 1) * trackHeight(); }

int TimelineView::trackAtY(qreal y) const {
    if (y < kRulerHeight) {
        return -1;
    }
    const int fromBottom = static_cast<int>((height() + m_scrollY - y) / trackHeight());
    return std::min(fromBottom, m_editor.timeline().trackCount());
}

int TimelineView::requiredHeight() const {
    return kRulerHeight + kAddTrackRowHeight + m_editor.timeline().trackCount() * trackHeight();
}

qreal TimelineView::xFor(std::int64_t positionUs) const {
    return kHeaderWidth + kContentPadding - m_scrollX +
           static_cast<double>(positionUs) / Timecode::kMicrosecondsPerSecond * m_pixelsPerSecond;
}

std::int64_t TimelineView::positionFor(qreal x) const {
    const double seconds = (x - kHeaderWidth - kContentPadding + m_scrollX) / m_pixelsPerSecond;
    return std::max<std::int64_t>(static_cast<std::int64_t>(seconds * Timecode::kMicrosecondsPerSecond), 0);
}

std::optional<QVector<std::int64_t>> TimelineView::snapTargets(const QSet<ClipId>& ignore, Qt::KeyboardModifiers modifiers,
                                                               bool toPlayhead, bool toRangeEnds) const {
    // Ctrl inverts the snapping setting for the drag at hand.
    const bool active = m_snapping != ((modifiers & Qt::ControlModifier) != 0);
    if (!active) {
        return std::nullopt;
    }
    QVector<std::int64_t> targets{0};
    if (toPlayhead && m_snapToPlayhead) {
        targets << m_editor.playheadUs() << m_editor.range().startUs << m_editor.range().endUs;
    } else if (toRangeEnds && m_snapToPlayhead && !m_editor.range().isEmpty()) {
        targets << m_editor.range().startUs << m_editor.range().endUs;
    }
    if (m_snapToEdges) {
        const Timeline& timeline = m_editor.timeline();
        for (const ClipId id : timeline.clipIds()) {
            if (!ignore.contains(id)) {
                const Clip* clip = timeline.clip(id);
                targets << clip->startUs << clip->endUs();
            }
        }
    }
    return targets;
}

std::int64_t TimelineView::snapThresholdUs() const {
    return static_cast<std::int64_t>(kSnapPx / m_pixelsPerSecond * Timecode::kMicrosecondsPerSecond);
}

std::int64_t TimelineView::snapped(std::int64_t positionUs, const QSet<ClipId>& ignore, Qt::KeyboardModifiers modifiers,
                                   bool toPlayhead, bool toRangeEnds) const {
    const auto targets = snapTargets(ignore, modifiers, toPlayhead, toRangeEnds);
    if (!targets) {
        m_snapGuideUs.reset();
        return positionUs;
    }
    const std::int64_t result = Snapping::snap(positionUs, *targets, snapThresholdUs());
    m_snapGuideUs = result != positionUs ? std::optional(result) : std::nullopt;
    return result;
}
} // namespace clipforge
