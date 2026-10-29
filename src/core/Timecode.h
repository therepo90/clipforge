#pragma once

#include <QString>

#include <cstdint>

namespace clipforge {

// Positions on the timeline are integer microseconds so that arithmetic stays exact;
// frames appear only when a position is shown to the user.
class Timecode final {
public:
    static constexpr std::int64_t kMicrosecondsPerSecond = 1'000'000;

    // "HH:MM:SS;FF", the format of the editor's ruler and time display.
    static QString format(std::int64_t microseconds, int framesPerSecond);

    // Index of the frame shown at a position, and the position where a frame starts.
    static std::int64_t frameAt(std::int64_t microseconds, int framesPerSecond);
    static std::int64_t frameStart(std::int64_t frame, int framesPerSecond);
};

} // namespace clipforge
