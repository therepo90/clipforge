#pragma once

#include "core/Timeline.h"

#include <QElapsedTimer>
#include <QObject>

#include <atomic>
#include <cstdint>
#include <memory>

class QThread;

namespace clipforge {

// Plays the timeline's mixed audio on the default output device. The device's progress is the playback
// clock while it plays, so the picture follows what is heard.
//
// Everything that talks to the Windows audio service (opening the device, starting, stopping, reading its
// position) and the mixing itself run on a thread of their own: a stalled audio service once froze the whole
// window ("AppHangXProcB1 ... svchost.exe:AudioClientRpc", 2026-12-15). The UI thread only posts requests and
// reads atomics, so it never waits on the device.
class AudioOutput final : public QObject {
    Q_OBJECT

public:
    // Without word from the device after this long, the clock falls back to the wall clock.
    static constexpr int kStartTimeoutMs = 400;

    explicit AudioOutput(QObject* parent = nullptr);
    ~AudioOutput() override;

    // Starts from positionUs; returns at once. If the device cannot play, failed() follows and the clock runs on
    // the wall clock.
    void start(const Timeline& timeline, std::int64_t positionUs);
    void stop();
    bool isActive() const { return m_active; }
    // Time heard since start(): what the device has played, not what was handed to it.
    std::int64_t playedUs() const;

signals:
    void failed(const QString& reason);

private:
    class Worker;
    struct Clock;

    // Shared with the worker, which keeps it alive if its thread has to be left behind on exit.
    std::shared_ptr<Clock> m_clock;
    QThread* m_thread = nullptr;
    Worker* m_worker = nullptr;
    bool m_active = false;
    quint64 m_generation = 0;
    QElapsedTimer m_wallClock;
};

} // namespace clipforge
