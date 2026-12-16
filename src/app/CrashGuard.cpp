#include "app/CrashGuard.h"

#include "core/AppLog.h"
#include "core/HangDetector.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>

#include <chrono>
#include <csignal>
#include <exception>
#include <mutex>

#if defined(Q_OS_WIN)
#include <windows.h>
// After windows.h.
#include <dbghelp.h>
#include <psapi.h>
#include <tlhelp32.h>
#endif

namespace clipforge {

namespace {

QString g_dumpFolder;
std::mutex g_dumpMutex;

qint64 steadyMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Keeps the newest kMaxDumps dumps: each can be hundreds of MB.
void pruneDumps() {
    QDir folder(g_dumpFolder);
    const QFileInfoList dumps = folder.entryInfoList({QStringLiteral("*.dmp")}, QDir::Files, QDir::Time);
    for (qsizetype index = CrashGuard::kMaxDumps; index < dumps.size(); ++index) {
        QFile::remove(dumps.at(index).absoluteFilePath());
    }
}

#if defined(Q_OS_WIN)

QString writeDumpWith(const QString& kind, EXCEPTION_POINTERS* exception) {
    const std::lock_guard lock(g_dumpMutex);
    if (g_dumpFolder.isEmpty()) {
        return {};
    }
    QDir().mkpath(g_dumpFolder);
    pruneDumps();
    const QString path = QDir(g_dumpFolder)
                             .filePath(QStringLiteral("%1-%2.dmp")
                                           .arg(kind, QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"))));
    const HANDLE file = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return {};
    }
    MINIDUMP_EXCEPTION_INFORMATION info{GetCurrentThreadId(), exception, FALSE};
    // Thread stacks and the memory they point at: enough to see where every thread was, without the whole heap.
    const auto type = static_cast<MINIDUMP_TYPE>(MiniDumpWithThreadInfo | MiniDumpWithIndirectlyReferencedMemory |
                                                 MiniDumpWithUnloadedModules | MiniDumpWithHandleData);
    const BOOL written = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, type,
                                           exception != nullptr ? &info : nullptr, nullptr, nullptr);
    CloseHandle(file);
    return written ? path : QString();
}

LONG WINAPI onUnhandledException(EXCEPTION_POINTERS* exception) {
    const auto* record = exception->ExceptionRecord;
    AppLog::write(QtCriticalMsg, QStringLiteral("CRASH: unhandled exception 0x%1 at address 0x%2")
                                     .arg(record->ExceptionCode, 8, 16, QLatin1Char('0'))
                                     .arg(reinterpret_cast<quintptr>(record->ExceptionAddress), 0, 16));
    const QString dump = writeDumpWith(QStringLiteral("crash"), exception);
    AppLog::write(QtCriticalMsg, dump.isEmpty() ? QStringLiteral("CRASH: no dump written") : QStringLiteral("CRASH: dump %1").arg(dump));
    return EXCEPTION_CONTINUE_SEARCH;
}

void onAbort(int) {
    AppLog::write(QtCriticalMsg, QStringLiteral("CRASH: abort() called"));
    const QString dump = writeDumpWith(QStringLiteral("abort"), nullptr);
    AppLog::write(QtCriticalMsg, QStringLiteral("CRASH: dump %1").arg(dump));
}

void onTerminate() {
    QString what = QStringLiteral("unknown");
    if (const std::exception_ptr current = std::current_exception()) {
        try {
            std::rethrow_exception(current);
        } catch (const std::exception& error) {
            what = QString::fromUtf8(error.what());
        } catch (...) {
        }
    }
    AppLog::write(QtCriticalMsg, QStringLiteral("CRASH: std::terminate (%1)").arg(what));
    writeDumpWith(QStringLiteral("terminate"), nullptr);
    std::_Exit(3);
}

void onPureCall() {
    AppLog::write(QtCriticalMsg, QStringLiteral("CRASH: pure virtual function call"));
    writeDumpWith(QStringLiteral("purecall"), nullptr);
    std::_Exit(3);
}

QString processStatus() {
    PROCESS_MEMORY_COUNTERS_EX memory{};
    GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof memory);
    DWORD handles = 0;
    GetProcessHandleCount(GetCurrentProcess(), &handles);
    int threads = 0;
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot != INVALID_HANDLE_VALUE) {
        THREADENTRY32 entry{};
        entry.dwSize = sizeof entry;
        for (BOOL ok = Thread32First(snapshot, &entry); ok; ok = Thread32Next(snapshot, &entry)) {
            threads += entry.th32OwnerProcessID == GetCurrentProcessId() ? 1 : 0;
        }
        CloseHandle(snapshot);
    }
    return QStringLiteral("memory %1 MB (peak %2 MB), %3 threads, %4 handles")
        .arg(memory.PrivateUsage >> 20)
        .arg(memory.PeakPagefileUsage >> 20)
        .arg(threads)
        .arg(handles);
}

#else

QString writeDumpWith(const QString&, void*) { return {}; }
QString processStatus() { return {}; }

#endif

} // namespace

CrashGuard::CrashGuard(const QString& logFolder, QObject* parent) : QObject(parent) {
    g_dumpFolder = QDir(logFolder).filePath(QStringLiteral("dumps"));
#if defined(Q_OS_WIN)
    SetUnhandledExceptionFilter(onUnhandledException);
    std::signal(SIGABRT, onAbort);
    std::set_terminate(onTerminate);
    _set_purecall_handler(onPureCall);
#endif
    m_lastBeatMs = steadyMs();
    m_beat.setInterval(kBeatMs);
    connect(&m_beat, &QTimer::timeout, this, [this] { m_lastBeatMs = steadyMs(); });
    m_beat.start();
    m_watchdog = std::thread([this] { watch(); });
}

CrashGuard::~CrashGuard() {
    m_stop = true;
    if (m_watchdog.joinable()) {
        m_watchdog.join();
    }
}

QString CrashGuard::writeDump(const QString& kind) { return writeDumpWith(kind, nullptr); }

void CrashGuard::watch() {
    HangDetector detector(kHangMs);
    qint64 nextStatus = steadyMs();
    qint64 seenBeat = -1;
    while (!m_stop) {
        std::this_thread::sleep_for(std::chrono::milliseconds(kBeatMs));
        const qint64 now = steadyMs();
        const qint64 beat = m_lastBeatMs;
        if (beat != seenBeat) {
            detector.beat(beat);
            seenBeat = beat;
        }
        if (const auto report = detector.check(now)) {
            if (report->event == HangDetector::Event::Started) {
                AppLog::write(QtCriticalMsg, QStringLiteral("HANG: the UI thread has not responded for %1 s; %2")
                                                 .arg(report->stalledMs / 1000.0, 0, 'f', 1)
                                                 .arg(processStatus()));
                const QString dump = writeDump(QStringLiteral("hang"));
                AppLog::write(QtCriticalMsg, dump.isEmpty() ? QStringLiteral("HANG: no dump written")
                                                            : QStringLiteral("HANG: dump with all thread stacks: %1").arg(dump));
            } else {
                AppLog::write(QtWarningMsg, QStringLiteral("HANG over: the UI thread was blocked for %1 s")
                                                .arg(report->stalledMs / 1000.0, 0, 'f', 1));
            }
        }
        if (now >= nextStatus) {
            AppLog::write(QtInfoMsg, QStringLiteral("status: %1").arg(processStatus()));
            nextStatus = now + kStatusMs;
        }
    }
}

} // namespace clipforge
