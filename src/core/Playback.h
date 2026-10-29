#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <cstdint>
#include <functional>

namespace clipforge {

// The playback clock: moves a position forward in real time from where playback started until the end.
class Playback final : public QObject {
    Q_OBJECT

public:
    // How often the position is announced; about the display refresh rate.
    static constexpr int kTickMs = 15;

    explicit Playback(QObject* parent = nullptr);

    bool isPlaying() const { return m_timer.isActive(); }
    // Where the current or last playback started (Stop returns there).
    std::int64_t startedAtUs() const { return m_fromUs; }

    // elapsedUs, when given, is the clock (time played since start, e.g. by the audio device); without it the
    // wall clock is used.
    void play(std::int64_t fromUs, std::int64_t endUs, std::function<std::int64_t()> elapsedUs = {});
    void stop();

signals:
    void positionChanged(std::int64_t positionUs);
    void playingChanged(bool playing);

private:
    void tick();

    QTimer m_timer;
    QElapsedTimer m_clock;
    std::function<std::int64_t()> m_elapsedUs;
    std::int64_t m_fromUs = 0;
    std::int64_t m_endUs = 0;
};

} // namespace clipforge
