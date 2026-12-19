#include "core/TimelineEditor.h"

#include "core/AudioEnvelope.h"
#include "core/Callouts.h"
#include "core/Compositor.h"
#include "core/EditingDimensions.h"
#include "core/Timecode.h"

#include <QFileInfo>
#include <QMap>

#include <algorithm>

namespace clipforge {

TimelineEditor::TimelineEditor(QObject* parent) : QObject(parent) {}

void TimelineEditor::loadTimeline(const Timeline& timeline) {
    m_timeline = timeline;
    m_history.clear();
    m_selection.clear();
    m_playheadUs = m_inUs = m_outUs = 0;
    ++m_revision;
    emit changed();
}

Clip TimelineEditor::clipFor(const MediaInfo& media) {
    Clip clip;
    clip.mediaPath = media.path;
    clip.name = QFileInfo(media.path).completeBaseName();
    clip.durationUs = media.durationUs > 0 ? media.durationUs : Timeline::kDefaultStillDurationUs;
    clip.mediaDurationUs = media.durationUs;
    clip.hasVideo = media.video.has_value();
    clip.hasAudio = media.audio.has_value();
    return clip;
}

ClipId TimelineEditor::addMedia(const MediaInfo& media, int track, std::int64_t startUs) {
    Clip clip = clipFor(media);
    clip.startUs = std::max<std::int64_t>(startUs, 0);

    Timeline next = m_timeline;
    if (next.canvasSize().isEmpty() && media.video && media.video->width > 0 && media.video->height > 0) {
        next.setCanvasSize({media.video->width, media.video->height});
    }
    if (track < 0 || track >= next.trackCount() || next.track(track).locked) {
        track = next.addTrack();
    }
    ClipId id = next.insertClip(track, clip);
    if (id == 0) {
        id = next.insertClip(next.addTrack(), clip);
    }
    m_selection = {id};
    commit(next);
    return id;
}

ClipId TimelineEditor::addMediaAtPlayhead(const MediaInfo& media) { return addMedia(media, 0, m_playheadUs); }

ClipId TimelineEditor::addCallout(const QString& text) { return addCallout(Callouts::defaults(CalloutShape::Text), text); }

ClipId TimelineEditor::addCallout(const CalloutStyle& style, const QString& text) {
    Clip clip;
    clip.kind = ClipKind::Callout;
    clip.callout = style;
    clip.text = Callouts::hasText(style.shape) ? text : QString();
    clip.name = clip.text.isEmpty() ? Callouts::name(style.shape) : clip.text;
    clip.startUs = m_playheadUs;
    clip.durationUs = kDefaultCalloutDurationUs;
    clip.hasVideo = false;
    clip.hasAudio = false;

    Timeline next = m_timeline;
    ClipId id = 0;
    for (int track = 1; track < next.trackCount() && id == 0; ++track) {
        if (!next.track(track).locked) {
            id = next.insertClip(track, clip);
        }
    }
    if (id == 0) {
        id = next.insertClip(next.addTrack(), clip);
    }
    m_selection = {id};
    commit(next);
    return id;
}

void TimelineEditor::setEditingDimensions(QSize size, const QColor& background, QSize picture) {
    const QSize valid = EditingDimensions::valid(size);
    if (valid == m_timeline.canvasSize() && background == m_timeline.background()) {
        return;
    }
    Timeline next = m_timeline;
    next.setCanvasSize(valid);
    next.setBackground(background.isValid() ? background : QColor(Qt::black));
    // Callouts are stored in canvas fractions; a canvas of another shape would stretch them. They follow the picture
    // instead: mapped from where the picture sits in the old canvas to where it sits in the new one (both fitted and
    // centred), so going back to the old size puts them back.
    const QSize old = m_timeline.canvasSize();
    if (!old.isEmpty() && old != valid) {
        const QSizeF shape = picture.isEmpty() ? QSizeF(old) : QSizeF(picture);
        const QRectF oldPicture = Compositor::fit(shape, QRectF(QPointF(0, 0), QSizeF(old)));
        const QRectF newPicture = Compositor::fit(shape, QRectF(QPointF(0, 0), QSizeF(valid)));
        const double scale = newPicture.width() / oldPicture.width();
        for (const ClipId id : next.clipIds()) {
            const Clip* clip = next.clip(id);
            if (clip->kind != ClipKind::Callout) {
                continue;
            }
            CalloutStyle style = clip->callout;
            const QRectF pixels(style.rect.x() * old.width(), style.rect.y() * old.height(), style.rect.width() * old.width(),
                                style.rect.height() * old.height());
            const QPointF topLeft = newPicture.center() + (pixels.topLeft() - oldPicture.center()) * scale;
            style.rect = QRectF(topLeft.x() / valid.width(), topLeft.y() / valid.height(), pixels.width() * scale / valid.width(),
                                pixels.height() * scale / valid.height());
            style.fontSize = style.fontSize * old.height() * scale / valid.height();
            style.borderWidth = style.borderWidth * std::min(old.width(), old.height()) * scale / std::min(valid.width(), valid.height());
            Clip changed = *clip;
            changed.callout = style;
            const int track = next.trackOf(id);
            next.removeClip(id);
            next.placeClip(track, changed);
        }
    }
    commit(next);
}

void TimelineEditor::setCalloutStyle(ClipId id, const CalloutStyle& style) {
    const Clip* current = m_timeline.clip(id);
    if (current == nullptr || current->kind != ClipKind::Callout || isLocked(id)) {
        return;
    }
    Timeline next = m_timeline;
    Clip changed = *current;
    changed.callout = style;
    if (!Callouts::hasText(style.shape)) {
        changed.text.clear();
        changed.name = Callouts::name(style.shape);
    }
    const int track = next.trackOf(id);
    next.removeClip(id);
    next.placeClip(track, changed);
    commit(next);
}
void TimelineEditor::setCalloutText(ClipId id, const QString& text) {
    const Clip* current = m_timeline.clip(id);
    if (current == nullptr || current->kind != ClipKind::Callout || current->text == text) {
        return;
    }
    Timeline next = m_timeline;
    Clip changed = *current;
    changed.text = text;
    changed.name = text.isEmpty() ? Callouts::name(changed.callout.shape) : text;
    const int track = next.trackOf(id);
    next.removeClip(id);
    next.placeClip(track, changed);
    commit(next);
}

void TimelineEditor::addTrack() {
    Timeline next = m_timeline;
    next.addTrack();
    commit(next);
}

void TimelineEditor::insertTrack(int index) {
    Timeline next = m_timeline;
    next.insertTrack(index);
    commit(next);
}

void TimelineEditor::removeTrack(int index) {
    if (index < 0 || index >= m_timeline.trackCount()) {
        return;
    }
    Timeline next = m_timeline;
    next.removeTrack(index);
    commit(next);
}

void TimelineEditor::removeEmptyTracks() {
    Timeline next = m_timeline;
    for (int index = next.trackCount() - 1; index >= 0 && next.trackCount() > 1; --index) {
        if (next.track(index).clips.isEmpty()) {
            next.removeTrack(index);
        }
    }
    if (next.trackCount() != m_timeline.trackCount()) {
        commit(next);
    }
}

void TimelineEditor::renameTrack(int index, const QString& name) {
    if (index < 0 || index >= m_timeline.trackCount() || m_timeline.track(index).name == name.trimmed()) {
        return;
    }
    Timeline next = m_timeline;
    next.setTrackName(index, name);
    commit(next);
}

void TimelineEditor::setTrackLocked(int track, bool locked) {
    // Locking is a view setting in the reference editor, not an edit, so it bypasses undo.
    m_timeline.setTrackLocked(track, locked);
    ++m_revision;
    pruneSelection();
    emit changed();
}

void TimelineEditor::setTrackEnabled(int track, bool enabled) {
    // Like locking, a view of the scene rather than an edit: no undo step, but the project changes.
    m_timeline.setTrackEnabled(track, enabled);
    ++m_revision;
    emit changed();
}

void TimelineEditor::selectClip(ClipId id, SelectMode mode) {
    if (isLocked(id)) {
        return;
    }
    switch (mode) {
    case SelectMode::Replace:
        m_selection = {id};
        break;
    case SelectMode::Add:
        m_selection.insert(id);
        break;
    case SelectMode::Toggle:
        if (!m_selection.remove(id)) {
            m_selection.insert(id);
        }
        break;
    }
    emit changed();
}

void TimelineEditor::clearSelection() {
    m_selection.clear();
    emit changed();
}

void TimelineEditor::selectAll() {
    m_selection.clear();
    for (const ClipId id : m_timeline.clipIds()) {
        if (!isLocked(id)) {
            m_selection.insert(id);
        }
    }
    emit changed();
}

void TimelineEditor::setSelection(const QSet<ClipId>& ids) {
    QSet<ClipId> selection;
    for (const ClipId id : ids) {
        if (m_timeline.clip(id) != nullptr && !isLocked(id)) {
            selection.insert(id);
        }
    }
    if (selection != m_selection) {
        m_selection = selection;
        emit changed();
    }
}

void TimelineEditor::selectTrack(int track) {
    QSet<ClipId> ids;
    if (track >= 0 && track < m_timeline.trackCount()) {
        for (const Clip& clip : m_timeline.track(track).clips) {
            ids.insert(clip.id);
        }
    }
    setSelection(ids);
}

void TimelineEditor::selectAdjacentClip(bool next) {
    QVector<const Clip*> clips;
    for (const ClipId id : m_timeline.clipIds()) {
        if (!isLocked(id)) {
            clips.append(m_timeline.clip(id));
        }
    }
    std::sort(clips.begin(), clips.end(), [](const Clip* a, const Clip* b) { return a->startUs < b->startUs; });
    const Clip* target = nullptr;
    if (next) {
        const auto found = std::find_if(clips.begin(), clips.end(), [this](const Clip* c) { return c->startUs > m_playheadUs; });
        target = found == clips.end() ? nullptr : *found;
    } else {
        const auto found = std::find_if(clips.rbegin(), clips.rend(), [this](const Clip* c) { return c->startUs < m_playheadUs; });
        target = found == clips.rend() ? nullptr : *found;
    }
    if (target != nullptr) {
        m_selection = {target->id};
        setPlayhead(target->startUs);
    }
}

void TimelineEditor::setPlayhead(std::int64_t positionUs) {
    m_playheadUs = std::max<std::int64_t>(positionUs, 0);
    m_inUs = m_outUs = m_playheadUs;
    emit changed();
}

void TimelineEditor::movePlayhead(std::int64_t positionUs) {
    m_playheadUs = std::max<std::int64_t>(positionUs, 0);
    emit changed();
}

void TimelineEditor::setRangeIn(std::int64_t positionUs) {
    m_inUs = std::min(std::max<std::int64_t>(positionUs, 0), m_outUs);
    m_playheadUs = m_inUs;
    emit changed();
}

void TimelineEditor::setRangeOut(std::int64_t positionUs) {
    m_outUs = std::max(positionUs, m_inUs);
    m_playheadUs = m_outUs;
    emit changed();
}

// Like Camtasia: stepping (arrow keys) moves the playhead and keeps the playhead selection.
void TimelineEditor::stepFrames(int frames) { movePlayhead(frameStepUs(m_playheadUs, frames)); }

void TimelineEditor::extendRange(int frames) {
    if (frames < 0) {
        setRangeIn(frameStepUs(m_inUs, frames));
    } else {
        setRangeOut(frameStepUs(m_outUs, frames));
    }
}

void TimelineEditor::jumpToStart(bool select) {
    if (select) {
        m_outUs = std::max(m_outUs, m_playheadUs);
        m_inUs = 0;
        m_playheadUs = 0;
        emit changed();
    } else {
        setPlayhead(0);
    }
}

void TimelineEditor::jumpToEnd(bool select) {
    const std::int64_t end = m_timeline.durationUs();
    if (select) {
        m_inUs = std::min(m_inUs, end);
        m_outUs = end;
        m_playheadUs = end;
        emit changed();
    } else {
        setPlayhead(end);
    }
}

void TimelineEditor::jumpToAdjacentClip(bool next, bool select) {
    QVector<std::int64_t> points = m_timeline.clipStarts();
    points.append(m_timeline.durationUs());
    std::int64_t target = next ? m_timeline.durationUs() : 0;
    if (next) {
        const auto found = std::find_if(points.begin(), points.end(), [this](std::int64_t p) { return p > m_playheadUs; });
        target = found == points.end() ? target : *found;
    } else {
        const auto found = std::find_if(points.rbegin(), points.rend(), [this](std::int64_t p) { return p < m_playheadUs; });
        target = found == points.rend() ? target : *found;
    }
    if (select) {
        m_inUs = std::min(m_inUs, target);
        m_outUs = std::max(m_outUs, target);
        m_playheadUs = target;
        emit changed();
    } else {
        setPlayhead(target);
    }
}

void TimelineEditor::split() { splitTracks(!m_selection.isEmpty()); }

void TimelineEditor::splitAll() { splitTracks(false); }

void TimelineEditor::splitTracks(bool onlySelected) {
    Timeline next = m_timeline;
    bool changedAny = false;
    for (const ClipId id : m_timeline.clipIds()) {
        if (isLocked(id) || (onlySelected && !m_selection.contains(id))) {
            continue;
        }
        changedAny = next.splitClip(id, m_playheadUs) != 0 || changedAny;
    }
    if (changedAny) {
        commit(next);
    }
}

void TimelineEditor::deleteSelection() {
    Timeline next = m_timeline;
    if (!range().isEmpty()) {
        next.removeRange(range(), false);
        m_outUs = m_playheadUs = m_inUs;
    } else if (!m_selection.isEmpty()) {
        for (const ClipId id : m_selection) {
            next.removeClip(id);
        }
    } else {
        return;
    }
    commit(next);
}

void TimelineEditor::cut() {
    copy();
    Timeline next = m_timeline;
    if (!range().isEmpty()) {
        next.removeRange(range(), true);
        m_outUs = m_playheadUs = m_inUs;
    } else if (!m_selection.isEmpty()) {
        // Latest first, so closing one gap never moves a clip that is still to be removed.
        QVector<Clip> removed;
        for (const ClipId id : m_selection) {
            removed.append(*m_timeline.clip(id));
        }
        std::sort(removed.begin(), removed.end(), [](const Clip& a, const Clip& b) { return a.startUs > b.startUs; });
        for (const Clip& c : removed) {
            const int track = next.trackOf(c.id);
            next.removeClip(c.id);
            next.shiftClips(track, c.endUs(), -c.durationUs);
        }
    } else {
        return;
    }
    commit(next);
}

void TimelineEditor::copy() {
    const QVector<ClipboardItem> items = range().isEmpty() ? selectedClips() : m_timeline.copyRange(range());
    if (!items.isEmpty()) {
        m_clipboard = items;
        emit changed();
    }
}

void TimelineEditor::paste() {
    if (m_clipboard.isEmpty()) {
        return;
    }
    Timeline next = m_timeline;
    const bool fitsInPlace = std::all_of(m_clipboard.begin(), m_clipboard.end(), [&](const ClipboardItem& item) {
        return item.track < next.trackCount() && !next.track(item.track).locked &&
               next.fits(item.track, m_playheadUs + item.clip.startUs, item.clip.durationUs);
    });
    // Where the content does not fit, it goes on new tracks on top, keeping the tracks' order.
    QMap<int, int> targetTrack;
    for (const ClipboardItem& item : m_clipboard) {
        targetTrack.insert(item.track, item.track);
    }
    if (!fitsInPlace) {
        for (auto it = targetTrack.begin(); it != targetTrack.end(); ++it) {
            it.value() = next.addTrack();
        }
    }
    QSet<ClipId> pasted;
    for (const ClipboardItem& item : m_clipboard) {
        Clip clip = item.clip;
        clip.startUs += m_playheadUs;
        pasted.insert(next.insertClip(targetTrack.value(item.track), clip));
    }
    pasted.remove(0);
    m_selection = pasted;
    commit(next);
}

bool TimelineEditor::moveClips(const QSet<ClipId>& ids, int trackDelta, std::int64_t timeDeltaUs, bool ripple,
                               bool commitMove) {
    if (ids.isEmpty()) {
        return false;
    }
    QSet<ClipId> moving = ids;
    if (ripple) {
        // Everything after the earliest moved clip on each track moves along.
        QMap<int, std::int64_t> earliest;
        for (const ClipId id : ids) {
            const int track = m_timeline.trackOf(id);
            const std::int64_t start = m_timeline.clip(id)->startUs;
            earliest.insert(track, earliest.contains(track) ? std::min(earliest.value(track), start) : start);
        }
        for (auto it = earliest.begin(); it != earliest.end(); ++it) {
            for (const Clip& c : m_timeline.track(it.key()).clips) {
                if (c.startUs >= it.value()) {
                    moving.insert(c.id);
                }
            }
        }
    }

    Timeline next = m_timeline;
    QVector<QPair<int, Clip>> placed;
    for (const ClipId id : moving) {
        const Clip* c = m_timeline.clip(id);
        const int from = m_timeline.trackOf(id);
        const int to = from + trackDelta;
        if (c == nullptr || m_timeline.track(from).locked || to < 0 || to >= m_timeline.trackCount() ||
            m_timeline.track(to).locked) {
            return false;
        }
        Clip moved = *c;
        moved.startUs += timeDeltaUs;
        placed.append({to, moved});
        next.removeClip(id);
    }
    for (const auto& [track, clip] : placed) {
        if (!next.placeClip(track, clip)) {
            return false;
        }
    }
    if (commitMove && (trackDelta != 0 || timeDeltaUs != 0)) {
        commit(next);
    }
    return true;
}

bool TimelineEditor::trimClip(ClipId id, ClipEdge edge, std::int64_t positionUs, bool ripple, bool commitTrim) {
    const Clip* current = m_timeline.clip(id);
    if (current == nullptr || isLocked(id)) {
        return false;
    }
    Timeline next = m_timeline;
    if (!ripple) {
        const bool ok = edge == ClipEdge::Start ? next.trimClip(id, positionUs, current->endUs())
                                                : next.trimClip(id, current->startUs, positionUs);
        if (!ok) {
            return false;
        }
    } else {
        // The clip keeps its start; its length changes and later clips on the track follow the change.
        Clip trimmed = *current;
        std::int64_t lengthChange = 0;
        if (edge == ClipEdge::Start) {
            const std::int64_t delta = positionUs - current->startUs;
            trimmed.sourceInUs += delta;
            lengthChange = -delta;
        } else {
            lengthChange = positionUs - current->endUs();
        }
        trimmed.durationUs += lengthChange;
        const bool exceedsMedia =
            trimmed.mediaDurationUs > 0 && trimmed.sourceInUs + trimmed.durationUs > trimmed.mediaDurationUs;
        if (trimmed.sourceInUs < 0 || trimmed.durationUs <= 0 || exceedsMedia) {
            return false;
        }
        const int track = next.trackOf(id);
        next.removeClip(id);
        if (!next.shiftClips(track, current->endUs(), lengthChange) || !next.placeClip(track, trimmed)) {
            return false;
        }
    }
    if (commitTrim) {
        commit(next);
    }
    return true;
}

// Audio tab ------------------------------------------------------------------------------------------------------

QVector<ClipId> TimelineEditor::audioTargets(const QSet<ClipId>& clips, TimeRange range) const {
    QVector<ClipId> targets;
    for (const ClipId id : m_timeline.clipIds()) {
        const Clip* clip = m_timeline.clip(id);
        if (!clip->hasAudio || isLocked(id) || (!clips.isEmpty() && !clips.contains(id))) {
            continue;
        }
        if (!range.isEmpty() && (clip->endUs() <= range.startUs || clip->startUs >= range.endUs)) {
            continue;
        }
        // Without a selection of clips the edit needs a range to say where.
        if (clips.isEmpty() && range.isEmpty()) {
            continue;
        }
        targets.append(id);
    }
    return targets;
}

bool TimelineEditor::editAudio(const QSet<ClipId>& clips, TimeRange range,
                               const std::function<void(ClipAudio&, std::int64_t, std::int64_t)>& change) {
    const QVector<ClipId> targets = audioTargets(clips, range);
    if (targets.isEmpty()) {
        return false;
    }
    Timeline next = m_timeline;
    for (const ClipId id : targets) {
        const Clip& clip = *next.clip(id);
        const std::int64_t from = range.isEmpty() ? clip.startUs : std::max(range.startUs, clip.startUs);
        const std::int64_t to = range.isEmpty() ? clip.endUs() : std::min(range.endUs, clip.endUs());
        ClipAudio audio = clip.audio;
        change(audio, sourceAt(clip, from), sourceAt(clip, to));
        next.setClipAudio(id, audio);
    }
    commit(next);
    return true;
}

void TimelineEditor::editClipAudio(const QSet<ClipId>& ids, const std::function<void(ClipAudio&)>& change) {
    Timeline next = m_timeline;
    bool changed = false;
    for (const ClipId id : ids) {
        const Clip* clip = next.clip(id);
        if (clip == nullptr || !clip->hasAudio || isLocked(id)) {
            continue;
        }
        ClipAudio audio = clip->audio;
        change(audio);
        if (audio != clip->audio) {
            next.setClipAudio(id, audio);
            changed = true;
        }
    }
    if (changed) {
        commit(next);
    }
}

bool TimelineEditor::changeVolume(const QSet<ClipId>& clips, TimeRange range, double factor) {
    return editAudio(clips, range, [factor](ClipAudio& audio, std::int64_t from, std::int64_t to) {
        audio.points = AudioEnvelope::scaled(audio.points, from, to, factor);
    });
}

bool TimelineEditor::silenceAudio(const QSet<ClipId>& clips, TimeRange range) { return changeVolume(clips, range, 0.0); }

bool TimelineEditor::fadeAudio(const QSet<ClipId>& clips, TimeRange range, bool fadeIn) {
    const bool wholeClips = range.isEmpty();
    return editAudio(clips, range, [fadeIn, wholeClips](ClipAudio& audio, std::int64_t from, std::int64_t to) {
        if (wholeClips) {
            // A whole clip fades over its first (or last) second, or half of it when shorter.
            const std::int64_t length = std::min(AudioEnvelope::kDefaultFadeUs, (to - from) / 2);
            if (fadeIn) {
                to = from + length;
            } else {
                from = to - length;
            }
        }
        audio.points = AudioEnvelope::faded(audio.points, from, to, fadeIn);
    });
}

void TimelineEditor::setAudioPoints(ClipId id, const QVector<AudioPoint>& points) {
    editClipAudio({id}, [&](ClipAudio& audio) { audio.points = AudioEnvelope::normalized(points); });
}

void TimelineEditor::addAudioPoint(ClipId id, std::int64_t positionUs) {
    const Clip* clip = m_timeline.clip(id);
    if (clip == nullptr || !clip->covers(positionUs)) {
        return;
    }
    const std::int64_t source = sourceAt(*clip, positionUs);
    editClipAudio({id}, [source](ClipAudio& audio) {
        audio.points = AudioEnvelope::withPoint(audio.points, {source, AudioEnvelope::volumeAt(audio.points, source)});
    });
}

void TimelineEditor::removeAudioPoint(ClipId id, int index) {
    editClipAudio({id}, [index](ClipAudio& audio) {
        if (index >= 0 && index < audio.points.size()) {
            audio.points.removeAt(index);
        }
    });
}

void TimelineEditor::removeAudioPoints(const QSet<ClipId>& clips) {
    editClipAudio(clips, [](ClipAudio& audio) { audio.points.clear(); });
}

void TimelineEditor::setVolumeLeveling(const QSet<ClipId>& clips, VolumeLeveling leveling) {
    editClipAudio(clips, [leveling](ClipAudio& audio) { audio.leveling = leveling; });
}

void TimelineEditor::setNoiseRemoval(const QSet<ClipId>& clips, bool enabled, double sensitivity) {
    editClipAudio(clips, [enabled, sensitivity](ClipAudio& audio) {
        audio.noiseRemoval = enabled;
        audio.noiseSensitivity = std::clamp(sensitivity, 0.0, 1.0);
    });
}

void TimelineEditor::undo() {
    if (auto previous = m_history.undo(m_timeline)) {
        m_timeline = std::move(*previous);
        ++m_revision;
        pruneSelection();
        emit changed();
    }
}

void TimelineEditor::redo() {
    if (auto following = m_history.redo(m_timeline)) {
        m_timeline = std::move(*following);
        ++m_revision;
        pruneSelection();
        emit changed();
    }
}

void TimelineEditor::commit(const Timeline& next) {
    m_history.record(m_timeline);
    m_timeline = next;
    ++m_revision;
    pruneSelection();
    emit changed();
}

void TimelineEditor::pruneSelection() {
    for (auto it = m_selection.begin(); it != m_selection.end();) {
        it = m_timeline.clip(*it) == nullptr || isLocked(*it) ? m_selection.erase(it) : std::next(it);
    }
}

std::int64_t TimelineEditor::frameStepUs(std::int64_t fromUs, int frames) const {
    return Timecode::frameStart(Timecode::frameAt(fromUs, kFramesPerSecond) + frames, kFramesPerSecond);
}

QVector<ClipboardItem> TimelineEditor::selectedClips() const {
    QVector<ClipboardItem> items;
    std::int64_t anchor = -1;
    for (const ClipId id : m_selection) {
        const Clip* c = m_timeline.clip(id);
        anchor = anchor < 0 ? c->startUs : std::min(anchor, c->startUs);
        items.append(ClipboardItem{m_timeline.trackOf(id), *c});
    }
    for (ClipboardItem& item : items) {
        item.clip.startUs -= anchor;
    }
    return items;
}

bool TimelineEditor::isLocked(ClipId id) const {
    const int track = m_timeline.trackOf(id);
    return track < 0 || m_timeline.track(track).locked;
}

} // namespace clipforge
