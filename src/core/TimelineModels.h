#pragma once

#include <QColor>
#include <QRectF>
#include <QString>
#include <QVector>
#include <QtGlobal>

#include <cstdint>

namespace clipforge {

using ClipId = quint64;

enum class ClipKind {
    Media,
    // A shape, text or effect drawn over the video (Camtasia's callouts); has no media file.
    Callout,
};

// The callout tools of the reference editor: shapes with text, arrows, sketch motion (drawn on as it plays),
// keystrokes and the special effects.
enum class CalloutShape {
    Text,
    Rectangle,
    Ellipse,
    SpeechBubble,
    ThoughtBubble,
    Arrow,
    SketchArrow,
    SketchCircle,
    SketchRectangle,
    Highlight,
    Spotlight,
    Blur,
    Keystroke,
};

struct CalloutStyle {
    CalloutShape shape = CalloutShape::Text;
    // Where on the canvas, as fractions of its width and height, so it keeps its place at any output size.
    // An arrow runs from the rectangle's bottom-left to its top-right corner (flipped by the flags).
    QRectF rect{0.15, 0.42, 0.7, 0.16};
    bool flipX = false;
    bool flipY = false;
    QString fontFamily = QStringLiteral("Segoe UI");
    // Text height as a fraction of the canvas height.
    double fontSize = 0.05;
    bool bold = true;
    bool italic = false;
    QColor textColor{Qt::white};
    QColor fillColor{0, 0, 0, 170};
    QColor borderColor{0, 0, 0, 0};
    // Border (or arrow) thickness as a fraction of the canvas's shorter side.
    double borderWidth = 0.0;
    // 0..1: how strongly Blur blurs and Spotlight darkens.
    double strength = 0.6;
    std::int64_t fadeInUs = 0;
    std::int64_t fadeOutUs = 0;
    // A soft drop shadow, and a glossy gradient fill (the reference editor's look).
    bool shadow = false;
    bool gradient = false;
    // Where a speech or thought bubble's tail points, in units of the callout's own width and height from its
    // top-left corner (so it moves and scales with the callout).
    QPointF tail{0.2, 1.55};
};

// A colour set the Callouts tab applies in one click.
struct CalloutTheme {
    QString name;
    QColor fill;
    QColor border;
    QColor text;
};

// One point of a clip's volume line (the reference editor's audio points). Placed in the media's own time, so it
// stays with its sound when the clip moves, is trimmed or split.
struct AudioPoint {
    std::int64_t sourceUs = 0;
    // 1 = as recorded, 0 = silent, up to AudioEnvelope::kMaxVolume.
    double volume = 1.0;

    bool operator==(const AudioPoint&) const = default;
};

// The Audio tab's "Enable volume leveling": how much the loudness may vary (High evens it out most).
enum class VolumeLeveling { Off, Low, Medium, High };

struct ClipAudio {
    // Sorted by sourceUs. Between points the volume changes in a straight line; before the first and after the
    // last it stays at their volume. No points = full volume throughout.
    QVector<AudioPoint> points;
    VolumeLeveling leveling = VolumeLeveling::Off;
    bool noiseRemoval = false;
    // 0..1: how much counts as noise (higher removes more).
    double noiseSensitivity = 0.5;

    bool operator==(const ClipAudio&) const = default;
};

struct Clip {
    ClipId id = 0;
    ClipKind kind = ClipKind::Media;
    // The callout's text (empty for media and for effects without text) and its look.
    QString text;
    CalloutStyle callout;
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
    // Volume line and enhancements of the clip's sound (Audio tab).
    ClipAudio audio;

    std::int64_t endUs() const { return startUs + durationUs; }
    bool covers(std::int64_t positionUs) const { return positionUs >= startUs && positionUs < endUs(); }
};

struct Track {
    // The user's name for the track; empty shows as "Track N".
    QString name;
    bool locked = false;
    // A disabled track takes no part in the scene: not in the preview, the sound or a production.
    bool enabled = true;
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
