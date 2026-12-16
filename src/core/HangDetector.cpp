#include "core/HangDetector.h"

namespace clipforge {

void HangDetector::beat(qint64 nowMs) {
    if (m_hanging && !m_beatSinceHang) {
        m_beatSinceHang = true;
        m_lastBeatBeforeRecovery = nowMs;
    }
    m_lastBeatMs = nowMs;
}

std::optional<HangDetector::Report> HangDetector::check(qint64 nowMs) {
    if (m_lastBeatMs < 0) {
        return std::nullopt;
    }
    if (m_hanging) {
        if (!m_beatSinceHang) {
            return std::nullopt;
        }
        m_hanging = false;
        m_beatSinceHang = false;
        return Report{Event::Ended, m_lastBeatBeforeRecovery - m_hangStartedAtBeatMs};
    }
    const qint64 stalled = nowMs - m_lastBeatMs;
    if (stalled < m_thresholdMs) {
        return std::nullopt;
    }
    m_hanging = true;
    m_beatSinceHang = false;
    m_hangStartedAtBeatMs = m_lastBeatMs;
    return Report{Event::Started, stalled};
}

} // namespace clipforge
