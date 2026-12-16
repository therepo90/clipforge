#include "core/AppLog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QThread>

#include <mutex>

namespace clipforge {

namespace {

std::mutex g_mutex;
QFile* g_file = nullptr;
QString g_path;
QtMessageHandler g_previous = nullptr;

char levelLetter(QtMsgType type) {
    switch (type) {
    case QtDebugMsg:
        return 'D';
    case QtInfoMsg:
        return 'I';
    case QtWarningMsg:
        return 'W';
    case QtCriticalMsg:
        return 'E';
    case QtFatalMsg:
        return 'F';
    }
    return '?';
}

quint64 currentThreadId() { return reinterpret_cast<quint64>(QThread::currentThreadId()); }

// Caller holds g_mutex.
void rotateIfNeeded() {
    if (g_file == nullptr || g_file->size() < AppLog::kMaxBytes) {
        return;
    }
    const QString previous = QFileInfo(g_path).dir().filePath(QLatin1String(AppLog::kPreviousFileName));
    g_file->close();
    QFile::remove(previous);
    QFile::rename(g_path, previous);
    g_file->setFileName(g_path);
    // If it cannot be reopened, logging stops; appendLine checks isOpen().
    static_cast<void>(g_file->open(QIODevice::Append | QIODevice::Text));
}

void appendLine(QtMsgType type, const QString& message) {
    const std::lock_guard lock(g_mutex);
    if (g_file == nullptr || !g_file->isOpen()) {
        return;
    }
    rotateIfNeeded();
    g_file->write(AppLog::formatLine(type, QDateTime::currentDateTime(), currentThreadId(), message).toUtf8());
    g_file->write("\n");
    g_file->flush();
}

void handler(QtMsgType type, const QMessageLogContext& context, const QString& message) {
    QString text = message;
    if (context.file != nullptr && type >= QtWarningMsg) {
        text += QStringLiteral(" (%1:%2)").arg(QString::fromUtf8(context.file)).arg(context.line);
    }
    appendLine(type, text);
    if (g_previous != nullptr) {
        g_previous(type, context, message);
    }
}

} // namespace

QString AppLog::install(const QString& folder) {
    {
        const std::lock_guard lock(g_mutex);
        if (g_file != nullptr) {
            return {};
        }
        QDir().mkpath(folder);
        g_path = QDir(folder).filePath(QLatin1String(kFileName));
        auto* file = new QFile(g_path);
        if (!file->open(QIODevice::Append | QIODevice::Text)) {
            const QString error = file->errorString();
            delete file;
            return QStringLiteral("Cannot open the log %1: %2").arg(g_path, error);
        }
        g_file = file;
        rotateIfNeeded();
    }
    g_previous = qInstallMessageHandler(handler);
    return {};
}

void AppLog::uninstall() {
    qInstallMessageHandler(g_previous);
    g_previous = nullptr;
    const std::lock_guard lock(g_mutex);
    delete g_file;
    g_file = nullptr;
}

QString AppLog::filePath() {
    const std::lock_guard lock(g_mutex);
    return g_path;
}

void AppLog::write(QtMsgType type, const QString& message) { appendLine(type, message); }

QString AppLog::formatLine(QtMsgType type, const QDateTime& time, quint64 threadId, const QString& message) {
    return QStringLiteral("%1 %2 [%3] %4")
        .arg(time.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")))
        .arg(QLatin1Char(levelLetter(type)))
        .arg(threadId, 0, 16)
        .arg(message);
}

} // namespace clipforge
