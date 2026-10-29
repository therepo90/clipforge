#include "core/AudioEnvelope.h"

#include <algorithm>

namespace clipforge {

double AudioEnvelope::volumeAt(const QVector<AudioPoint>& points, std::int64_t sourceUs) {
    if (points.isEmpty()) {
        return 1.0;
    }
    if (sourceUs <= points.first().sourceUs) {
        return points.first().volume;
    }
    if (sourceUs >= points.last().sourceUs) {
        return points.last().volume;
    }
    const auto after = std::upper_bound(points.begin(), points.end(), sourceUs,
                                        [](std::int64_t us, const AudioPoint& p) { return us < p.sourceUs; });
    const AudioPoint& b = *after;
    const AudioPoint& a = *(after - 1);
    const double t = static_cast<double>(sourceUs - a.sourceUs) / static_cast<double>(b.sourceUs - a.sourceUs);
    return a.volume + (b.volume - a.volume) * t;
}

QVector<AudioPoint> AudioEnvelope::scaled(const QVector<AudioPoint>& points, std::int64_t fromUs, std::int64_t toUs,
                                          double factor) {
    if (toUs <= fromUs) {
        return points;
    }
    const std::int64_t ramp = std::min(kRampUs, (toUs - fromUs) / 4);
    QVector<AudioPoint> result;
    for (const AudioPoint& point : points) {
        if (point.sourceUs < fromUs || point.sourceUs > toUs) {
            result.append(point);
        } else if (point.sourceUs > fromUs + ramp && point.sourceUs < toUs - ramp) {
            result.append({point.sourceUs, point.volume * factor});
        }
    }
    // The edges keep the old volume and ramp to the new one just inside the selection.
    result.append({fromUs, volumeAt(points, fromUs)});
    result.append({toUs, volumeAt(points, toUs)});
    if (ramp > 0) {
        result.append({fromUs + ramp, volumeAt(points, fromUs + ramp) * factor});
        result.append({toUs - ramp, volumeAt(points, toUs - ramp) * factor});
    }
    return normalized(result);
}

QVector<AudioPoint> AudioEnvelope::faded(const QVector<AudioPoint>& points, std::int64_t fromUs, std::int64_t toUs,
                                         bool fadeIn) {
    if (toUs <= fromUs) {
        return points;
    }
    const double before = volumeAt(points, fromUs);
    const double after = volumeAt(points, toUs);
    QVector<AudioPoint> result;
    for (const AudioPoint& point : points) {
        if (point.sourceUs < fromUs || point.sourceUs > toUs) {
            result.append(point);
        }
    }
    if (fadeIn) {
        // What comes before the fade keeps its volume (the line drops to silence only where the fade starts).
        if (fromUs > 0) {
            result.append({fromUs - 1, before});
        }
        result.append({fromUs, 0.0});
        result.append({toUs, after});
    } else {
        result.append({fromUs, before});
        result.append({toUs, 0.0});
        result.append({toUs + 1, after});
    }
    return normalized(result);
}

QVector<AudioPoint> AudioEnvelope::withPoint(const QVector<AudioPoint>& points, AudioPoint point) {
    QVector<AudioPoint> result = points;
    result.removeIf([&](const AudioPoint& p) { return p.sourceUs == point.sourceUs; });
    result.append(point);
    return normalized(result);
}

QVector<AudioPoint> AudioEnvelope::normalized(QVector<AudioPoint> points) {
    // Stable, so of two points at one time the one added last wins.
    std::stable_sort(points.begin(), points.end(), [](const AudioPoint& a, const AudioPoint& b) { return a.sourceUs < b.sourceUs; });
    QVector<AudioPoint> result;
    for (AudioPoint point : points) {
        point.volume = std::clamp(point.volume, 0.0, kMaxVolume);
        if (!result.isEmpty() && result.last().sourceUs == point.sourceUs) {
            result.last() = point;
        } else {
            result.append(point);
        }
    }
    return result;
}

QString AudioEnvelope::levelingName(VolumeLeveling leveling) {
    switch (leveling) {
    case VolumeLeveling::Off:
        return QStringLiteral("off");
    case VolumeLeveling::Low:
        return QStringLiteral("low");
    case VolumeLeveling::Medium:
        return QStringLiteral("medium");
    case VolumeLeveling::High:
        return QStringLiteral("high");
    }
    return {};
}

std::optional<VolumeLeveling> AudioEnvelope::levelingFromName(const QString& name) {
    for (const VolumeLeveling leveling : levelings()) {
        if (levelingName(leveling).compare(name, Qt::CaseInsensitive) == 0) {
            return leveling;
        }
    }
    return std::nullopt;
}

QList<VolumeLeveling> AudioEnvelope::levelings() {
    return {VolumeLeveling::Off, VolumeLeveling::Low, VolumeLeveling::Medium, VolumeLeveling::High};
}

} // namespace clipforge
