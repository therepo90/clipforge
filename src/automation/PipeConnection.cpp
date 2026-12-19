#include "automation/PipeConnection.h"

#include <QDeadlineTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QThread>

namespace clipforge {

namespace {

constexpr int kRetryMs = 250;

} // namespace

PipeConnection::PipeConnection(QString pipeName, QString appPath, Timeouts timeouts)
    : m_pipeName(std::move(pipeName)), m_appPath(std::move(appPath)), m_timeouts(timeouts) {}

QString PipeConnection::connect() {
    if (m_socket.state() == QLocalSocket::ConnectedState) {
        return {};
    }
    m_buffer.clear();
    m_socket.connectToServer(m_pipeName);
    if (m_socket.waitForConnected(m_timeouts.connectMs)) {
        return {};
    }
    if (m_appPath.isEmpty() || !QFileInfo::exists(m_appPath)) {
        return QStringLiteral("SillyClipforge is not running and was not found at %1").arg(m_appPath);
    }
    if (!QProcess::startDetached(m_appPath, {})) {
        return QStringLiteral("Could not start %1").arg(m_appPath);
    }
    const QDeadlineTimer deadline(m_timeouts.startMs);
    while (!deadline.hasExpired()) {
        m_socket.abort();
        m_socket.connectToServer(m_pipeName);
        if (m_socket.waitForConnected(m_timeouts.connectMs)) {
            return {};
        }
        QThread::msleep(kRetryMs);
    }
    return QStringLiteral("Started SillyClipforge, but it did not open its automation pipe in time");
}

AutomationResult PipeConnection::call(const QString& tool, const QJsonObject& arguments) {
    if (const QString error = connect(); !error.isEmpty()) {
        return AutomationResult::failure(error);
    }
    const qint64 id = m_nextId++;
    const QJsonObject request{{AutomationKeys::kId, id}, {AutomationKeys::kTool, tool}, {AutomationKeys::kArguments, arguments}};
    m_socket.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
    if (!m_socket.waitForBytesWritten(m_timeouts.callMs)) {
        m_socket.abort();
        return AutomationResult::failure(QStringLiteral("Lost the connection to SillyClipforge"));
    }
    const QDeadlineTimer deadline(tool == QLatin1String("produce") ? m_timeouts.produceMs : m_timeouts.callMs);
    while (true) {
        const qsizetype end = m_buffer.indexOf('\n');
        if (end >= 0) {
            const QJsonObject reply = QJsonDocument::fromJson(m_buffer.left(end)).object();
            m_buffer.remove(0, end + 1);
            // A reply to an earlier call that timed out is skipped.
            if (reply[AutomationKeys::kId].toInteger() != id) {
                continue;
            }
            if (reply.contains(AutomationKeys::kError)) {
                return AutomationResult::failure(reply[AutomationKeys::kError].toString());
            }
            return {reply[AutomationKeys::kResult].toObject(), {}};
        }
        if (deadline.hasExpired() || m_socket.state() != QLocalSocket::ConnectedState) {
            const bool lost = m_socket.state() != QLocalSocket::ConnectedState;
            return AutomationResult::failure(lost ? QStringLiteral("SillyClipforge closed the connection")
                                                  : QStringLiteral("SillyClipforge did not answer in time"));
        }
        if (m_socket.waitForReadyRead(static_cast<int>(std::min<qint64>(deadline.remainingTime(), 1'000)))) {
            m_buffer += m_socket.readAll();
        }
    }
}

} // namespace clipforge
