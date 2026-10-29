#include "core/Playback.h"

namespace clipforge {

Playback::Playback(QObject* parent) : QObject(parent) {
    m_timer.setInterval(kTickMs);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &Playback::tick);
}

void Playback::play(std::int64_t fromUs, std::int64_t endUs, std::function<std::int64_t()> elapsedUs) {
    m_fromUs = fromUs;
    m_endUs = endUs;
    m_elapsedUs = std::move(elapsedUs);
    m_clock.start();
    m_timer.start();
    emit playingChanged(true);
}

void Playback::stop() {
    if (m_timer.isActive()) {
        m_timer.stop();
        emit playingChanged(false);
    }
}

void Playback::tick() {
    const std::int64_t position = m_fromUs + (m_elapsedUs ? m_elapsedUs() : m_clock.nsecsElapsed() / 1000);
    if (position >= m_endUs) {
        emit positionChanged(m_endUs);
        stop();
        return;
    }
    emit positionChanged(position);
}

} // namespace clipforge
