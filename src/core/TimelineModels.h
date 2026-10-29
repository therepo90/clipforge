#pragma once

#include <QString>
#include <QVector>
#include <QtGlobal>

#include <cstdint>

namespace clipforge {

using ClipId = quint64;

enum class ClipKind {
    Media,
    // Text drawn over the video (Camtasia's callouts); has no media file.
    Callout,
};

struct Clip {
    ClipId id = 0;
    ClipKind kind = ClipKind::Media;
    // The callout's text; empty for media.
    QString text;
    QString mediaPath;
    QString name;
    // Position and length on the timeline.
    std::int64_t startUs = 0;
    std::int64_t durationUs = 0;
    // Where in the media the clip begins (trimming the start moves it).
    std::int64_t sourceInUs = 0;
    // Length of the media; 0 for stills, which can be stretched without limit.
    std::int64_t mediaDurationUs = 0;
    bool hasVideo = true;
    bool hasAudio = false;

    std::int64_t endUs() const { return startUs + durationUs; }
    bool covers(std::int64_t positionUs) const { return positionUs >= startUs && positionUs < endUs(); }
};

struct Track {
    bool locked = false;
    // Sorted by startUs, never overlapping.
    QVector<Clip> clips;
};

struct TimeRange {
    std::int64_t startUs = 0;
    std::int64_t endUs = 0;

    bool isEmpty() const { return endUs <= startUs; }
    std::int64_t durationUs() const { return endUs - startUs; }
};

// The video clip the preview shows at a position.
struct ClipAt {
    Clip clip;
    int track = -1;
    std::int64_t sourceUs = 0;
};

// One clip on the clipboard: its track and its start relative to the start of what was copied.
struct ClipboardItem {
    int track = 0;
    Clip clip;
};

enum class SelectMode { Replace, Add, Toggle };

enum class ClipEdge { Start, End };

} // namespace clipforge
