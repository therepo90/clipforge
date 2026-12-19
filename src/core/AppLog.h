#pragma once

#include <QDateTime>
#include <QString>
#include <QtGlobal>

namespace clipforge {

// The application's log file: every Qt message (qInfo/qWarning/qCritical/qFatal) goes to
// <folder>/sillyclipforge.log as one line, flushed at once so a crash loses nothing. The file is rotated to
// sillyclipforge.1.log when it grows past kMaxBytes. Thread-safe; the hang watchdog writes from its own thread.
class AppLog final {
public:
    static constexpr qint64 kMaxBytes = 5 * 1024 * 1024;
    static constexpr const char* kFileName = "sillyclipforge.log";
    static constexpr const char* kPreviousFileName = "sillyclipforge.1.log";

    // Opens (creates) the log in folder and installs the message handler. Returns an error text, empty on success.
    static QString install(const QString& folder);
    // Restores the previous handler and closes the file (tests).
    static void uninstall();
    static QString filePath();
    // Appends one line directly, without going through Qt (safe in crash handlers and other threads).
    static void write(QtMsgType type, const QString& message);
    // One log line: "2026-12-15 23:35:05.123 W [1a2c] message".
    static QString formatLine(QtMsgType type, const QDateTime& time, quint64 threadId, const QString& message);
};

} // namespace clipforge
