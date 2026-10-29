#include "core/Timeline.h"

#include <algorithm>

namespace clipforge {

Timeline::Timeline() { addTrack(); }

int Timeline::addTrack() {
    m_tracks.append(Track{});
    return trackCount() - 1;
}

void Timeline::insertTrack(int index) { m_tracks.insert(std::clamp(index, 0, trackCount()), Track{}); }

void Timeline::removeTrack(int index) {
    if (trackCount() == 1) {
        m_tracks[0].clips.clear();
        return;
    }
    m_tracks.removeAt(index);
}

void Timeline::setTrackName(int index, const QString& name) { m_tracks[index].name = name.trimmed(); }

QString Timeline::trackName(int index) const {
    return m_tracks[index].name.isEmpty() ? QStringLiteral("Track %1").arg(index + 1) : m_tracks[index].name;
}

void Timeline::setTrackLocked(int index, bool locked) { m_tracks[index].locked = locked; }

void Timeline::setTrackEnabled(int index, bool enabled) { m_tracks[index].enabled = enabled; }

bool Timeline::fits(int track, std::int64_t startUs, std::int64_t durationUs, ClipId ignore) const {
    if (track < 0 || track >= trackCount() || startUs < 0 || durationUs <= 0) {
        return false;
    }
    const std::int64_t endUs = startUs + durationUs;
    return std::none_of(m_tracks[track].clips.begin(), m_tracks[track].clips.end(), [&](const Clip& other) {
        return other.id != ignore && startUs < other.endUs() && other.startUs < endUs;
    });
}

ClipId Timeline::insertClip(int track, Clip clip) {
    clip.id = m_nextId;
    // placeClip advances m_nextId past the id it placed.
    return placeClip(track, clip) ? clip.id : 0;
}

bool Timeline::placeClip(int track, const Clip& clip) {
    if (clip.id == 0 || !fits(track, clip.startUs, clip.durationUs)) {
        return false;
    }
    m_tracks[track].clips.append(clip);
    sortTrack(track);
    m_nextId = std::max(m_nextId, clip.id + 1);
    return true;
}

bool Timeline::removeClip(ClipId id) {
    int trackIndex = -1;
    if (find(id, &trackIndex) == nullptr) {
        return false;
    }
    QVector<Clip>& clips = m_tracks[trackIndex].clips;
    clips.erase(std::remove_if(clips.begin(), clips.end(), [id](const Clip& c) { return c.id == id; }), clips.end());
    return true;
}

bool Timeline::moveClip(ClipId id, int track, std::int64_t startUs) {
    const Clip* current = clip(id);
    if (current == nullptr || !fits(track, startUs, current->durationUs, id)) {
        return false;
    }
    Clip moved = *current;
    moved.startUs = startUs;
    removeClip(id);
    return placeClip(track, moved);
}

ClipId Timeline::splitClip(ClipId id, std::int64_t atUs) {
    int trackIndex = -1;
    Clip* left = find(id, &trackIndex);
    if (left == nullptr || atUs <= left->startUs || atUs >= left->endUs()) {
        return 0;
    }
    Clip right = *left;
    const std::int64_t leftDuration = atUs - left->startUs;
    left->durationUs = leftDuration;
    right.startUs = atUs;
    right.sourceInUs += leftDuration;
    right.durationUs -= leftDuration;
    return insertClip(trackIndex, right);
}

bool Timeline::setClipAudio(ClipId id, const ClipAudio& audio) {
    Clip* clip = find(id);
    if (clip == nullptr) {
        return false;
    }
    clip->audio = audio;
    return true;
}

bool Timeline::trimClip(ClipId id, std::int64_t startUs, std::int64_t endUs) {
    Clip* target = find(id);
    if (target == nullptr || startUs < 0 || endUs <= startUs) {
        return false;
    }
    const std::int64_t sourceIn = target->sourceInUs + (startUs - target->startUs);
    const bool exceedsMedia = target->mediaDurationUs > 0 && sourceIn + (endUs - startUs) > target->mediaDurationUs;
    if (sourceIn < 0 || exceedsMedia || !fits(trackOf(id), startUs, endUs - startUs, id)) {
        return false;
    }
    target->sourceInUs = sourceIn;
    target->startUs = startUs;
    target->durationUs = endUs - startUs;
    return true;
}

void Timeline::removeRange(TimeRange range, bool closeGap) {
    if (range.isEmpty()) {
        return;
    }
    for (int trackIndex = 0; trackIndex < trackCount(); ++trackIndex) {
        if (m_tracks[trackIndex].locked) {
            continue;
        }
        // Cut clips at the range edges first, so every clip is then either inside or outside the range.
        for (const Clip& c : QVector<Clip>(m_tracks[trackIndex].clips)) {
            const ClipId right = splitClip(c.id, range.startUs);
            splitClip(right != 0 ? right : c.id, range.endUs);
        }
        QVector<Clip>& clips = m_tracks[trackIndex].clips;
        clips.erase(std::remove_if(clips.begin(), clips.end(),
                                   [&](const Clip& c) { return c.startUs >= range.startUs && c.endUs() <= range.endUs; }),
                    clips.end());
        if (closeGap) {
            for (Clip& c : clips) {
                if (c.startUs >= range.endUs) {
                    c.startUs -= range.durationUs();
                }
            }
        }
    }
}

QVector<ClipboardItem> Timeline::copyRange(TimeRange range) const {
    QVector<ClipboardItem> items;
    if (range.isEmpty()) {
        return items;
    }
    for (int trackIndex = 0; trackIndex < trackCount(); ++trackIndex) {
        if (m_tracks[trackIndex].locked) {
            continue;
        }
        for (const Clip& c : m_tracks[trackIndex].clips) {
            const std::int64_t start = std::max(c.startUs, range.startUs);
            const std::int64_t end = std::min(c.endUs(), range.endUs);
            if (end <= start) {
                continue;
            }
            Clip part = c;
            part.sourceInUs += start - c.startUs;
            part.startUs = start - range.startUs;
            part.durationUs = end - start;
            items.append(ClipboardItem{trackIndex, part});
        }
    }
    return items;
}

bool Timeline::shiftClips(int track, std::int64_t fromUs, std::int64_t deltaUs) {
    // Shifted clips keep their order, so only the first one can collide with a clip that stays.
    QVector<Clip> shifted = m_tracks[track].clips;
    std::int64_t staticEnd = 0;
    std::int64_t firstMovedStart = -1;
    for (Clip& c : shifted) {
        if (c.startUs >= fromUs) {
            c.startUs += deltaUs;
            if (firstMovedStart < 0) {
                firstMovedStart = c.startUs;
            }
        } else {
            staticEnd = std::max(staticEnd, c.endUs());
        }
    }
    if (firstMovedStart < 0) {
        return true;
    }
    if (firstMovedStart < staticEnd || firstMovedStart < 0) {
        return false;
    }
    m_tracks[track].clips = shifted;
    sortTrack(track);
    return true;
}

const Clip* Timeline::clip(ClipId id) const { return const_cast<Timeline*>(this)->find(id); }

int Timeline::trackOf(ClipId id) const {
    int trackIndex = -1;
    const_cast<Timeline*>(this)->find(id, &trackIndex);
    return trackIndex;
}

QVector<ClipId> Timeline::clipIds() const {
    QVector<ClipId> ids;
    for (const Track& t : m_tracks) {
        for (const Clip& c : t.clips) {
            ids.append(c.id);
        }
    }
    return ids;
}

std::optional<ClipAt> Timeline::videoClipAt(std::int64_t positionUs) const {
    for (int trackIndex = trackCount() - 1; trackIndex >= 0; --trackIndex) {
        if (!m_tracks[trackIndex].enabled) {
            continue;
        }
        for (const Clip& c : m_tracks[trackIndex].clips) {
            if (c.hasVideo && c.covers(positionUs)) {
                return ClipAt{c, trackIndex, c.sourceInUs + (positionUs - c.startUs)};
            }
        }
    }
    return std::nullopt;
}

QVector<Clip> Timeline::calloutsAt(std::int64_t positionUs) const {
    QVector<Clip> callouts;
    for (const Track& track : m_tracks) {
        if (!track.enabled) {
            continue;
        }
        for (const Clip& c : track.clips) {
            if (c.kind == ClipKind::Callout && c.covers(positionUs)) {
                callouts.append(c);
            }
        }
    }
    return callouts;
}

QVector<std::int64_t> Timeline::clipStarts() const {
    QVector<std::int64_t> starts;
    for (const Track& t : m_tracks) {
        for (const Clip& c : t.clips) {
            starts.append(c.startUs);
        }
    }
    std::sort(starts.begin(), starts.end());
    starts.erase(std::unique(starts.begin(), starts.end()), starts.end());
    return starts;
}

QVector<std::int64_t> Timeline::clipEdges(ClipId ignore) const {
    QVector<std::int64_t> edges;
    for (const Track& t : m_tracks) {
        for (const Clip& c : t.clips) {
            if (c.id != ignore) {
                edges << c.startUs << c.endUs();
            }
        }
    }
    return edges;
}

std::int64_t Timeline::durationUs() const {
    std::int64_t end = 0;
    for (const Track& t : m_tracks) {
        if (!t.clips.isEmpty()) {
            end = std::max(end, t.clips.constLast().endUs());
        }
    }
    return end;
}

Clip* Timeline::find(ClipId id, int* trackIndex) {
    for (int index = 0; index < trackCount(); ++index) {
        for (Clip& c : m_tracks[index].clips) {
            if (c.id == id) {
                if (trackIndex != nullptr) {
                    *trackIndex = index;
                }
                return &c;
            }
        }
    }
    return nullptr;
}

void Timeline::sortTrack(int index) {
    QVector<Clip>& clips = m_tracks[index].clips;
    std::sort(clips.begin(), clips.end(), [](const Clip& a, const Clip& b) { return a.startUs < b.startUs; });
}

} // namespace clipforge
