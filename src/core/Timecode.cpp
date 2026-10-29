#include "core/Timecode.h"

#include <algorithm>

namespace clipforge {

QString Timecode::format(std::int64_t microseconds, int framesPerSecond) {
    const std::int64_t clamped = std::max<std::int64_t>(microseconds, 0);
    const std::int64_t totalSeconds = clamped / kMicrosecondsPerSecond;
    const std::int64_t frame =
        (clamped % kMicrosecondsPerSecond) * std::max(framesPerSecond, 1) / kMicrosecondsPerSecond;

    const auto twoDigits = [](std::int64_t value) { return QStringLiteral("%1").arg(value, 2, 10, QChar(u'0')); };
    return QStringLiteral("%1:%2:%3;%4")
        .arg(twoDigits(totalSeconds / 3600), twoDigits(totalSeconds / 60 % 60), twoDigits(totalSeconds % 60),
             twoDigits(frame));
}

std::int64_t Timecode::frameAt(std::int64_t microseconds, int framesPerSecond) {
    return std::max<std::int64_t>(microseconds, 0) * framesPerSecond / kMicrosecondsPerSecond;
}

std::int64_t Timecode::frameStart(std::int64_t frame, int framesPerSecond) {
    // Rounded up so that frameAt(frameStart(n)) == n despite the integer division.
    return (std::max<std::int64_t>(frame, 0) * kMicrosecondsPerSecond + framesPerSecond - 1) / framesPerSecond;
}

} // namespace clipforge
