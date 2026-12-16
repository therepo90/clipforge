#pragma once

#include <QtGlobal>

#include <optional>

namespace clipforge {

// Notices when the UI thread stops answering: the UI thread calls beat() often, a watchdog thread calls
// check() and learns once when a hang starts (no beat for the threshold) and once when it ends. Times are
// milliseconds of any monotonic clock. Not thread-safe by itself: the watchdog guards it.
class HangDetector final {
public:
    enum class Event { Started, Ended };
    struct Report {
        Event event;
        qint64 stalledMs;
    };

    explicit HangDetector(qint64 thresholdMs) : m_thresholdMs(thresholdMs) {}

    void beat(qint64 nowMs);
    std::optional<Report> check(qint64 nowMs);
    bool hanging() const { return m_hanging; }

private:
    qint64 m_thresholdMs;
    qint64 m_lastBeatMs = -1;
    qint64 m_hangStartedAtBeatMs = -1;
    bool m_hanging = false;
    bool m_beatSinceHang = false;
    qint64 m_lastBeatBeforeRecovery = 0;
};

} // namespace clipforge
