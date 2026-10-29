#pragma once

#include "core/TimelineModels.h"

#include <optional>

namespace clipforge {

// The volume line of a clip and the Audio tab's edits on it, as pure functions of the points. Times are in the
// media's own time (AudioPoint::sourceUs).
class AudioEnvelope final {
public:
    // Volume up / Volume down change the volume by these factors (+25 % / −20 %, so one undoes the other).
    static constexpr double kVolumeUpFactor = 1.25;
    static constexpr double kVolumeDownFactor = 0.8;
    // 400 %: the loudest a point can be.
    static constexpr double kMaxVolume = 4.0;
    // Volume changes inside a selection ramp in and out over this long, so they do not click.
    static constexpr std::int64_t kRampUs = 20'000;
    // Fade in / Fade out on a whole clip (no playhead selection) last this long (or half the clip if shorter).
    static constexpr std::int64_t kDefaultFadeUs = 1'000'000;

    static double volumeAt(const QVector<AudioPoint>& points, std::int64_t sourceUs);
    // Multiplies the volume between fromUs and toUs (Volume up/down; factor 0 = Silence), ramping at the edges.
    static QVector<AudioPoint> scaled(const QVector<AudioPoint>& points, std::int64_t fromUs, std::int64_t toUs,
                                      double factor);
    // From silence at fromUs up to the volume at toUs (Fade in), or from the volume at fromUs down to silence at toUs.
    static QVector<AudioPoint> faded(const QVector<AudioPoint>& points, std::int64_t fromUs, std::int64_t toUs, bool fadeIn);
    // Adds a point (or replaces the one at the same time); the volume is clamped to 0..kMaxVolume.
    static QVector<AudioPoint> withPoint(const QVector<AudioPoint>& points, AudioPoint point);
    // Sorted by time, one point per time, volumes clamped.
    static QVector<AudioPoint> normalized(QVector<AudioPoint> points);

    static QString levelingName(VolumeLeveling leveling);
    static std::optional<VolumeLeveling> levelingFromName(const QString& name);
    static QList<VolumeLeveling> levelings();
};

} // namespace clipforge
