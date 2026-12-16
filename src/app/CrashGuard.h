#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

#include <atomic>
#include <memory>
#include <thread>

namespace clipforge {

// What the app leaves behind when something goes wrong, so problems can be found afterwards:
// - a crash (unhandled exception, abort, std::terminate, pure call) writes a line to the log and a minidump
//   (dumps/crash-*.dmp next to the log);
// - the UI thread not answering for kHangMs writes a line and one minidump with every thread's stack
//   (dumps/hang-*.dmp), and another line when it answers again;
// - every kStatusMs the process's memory, threads and handles go to the log (leaks show as a growing line).
// Windows only; elsewhere it only logs.
class CrashGuard final : public QObject {
    Q_OBJECT

public:
    static constexpr int kHangMs = 5000;
    static constexpr int kBeatMs = 250;
    static constexpr int kStatusMs = 5 * 60 * 1000;
    static constexpr int kMaxDumps = 10;

    // Call on the UI thread after the log is installed.
    explicit CrashGuard(const QString& logFolder, QObject* parent = nullptr);
    ~CrashGuard() override;

    // Writes a minidump of this process now; returns its path (empty on failure).
    static QString writeDump(const QString& kind);

private:
    void watch();

    QTimer m_beat;
    std::atomic<qint64> m_lastBeatMs{0};
    std::atomic<bool> m_stop{false};
    std::thread m_watchdog;
};

} // namespace clipforge
