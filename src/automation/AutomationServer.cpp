#include "automation/AutomationServer.h"

#include <QJsonDocument>
#include <QLocalServer>
#include <QLocalSocket>

namespace clipforge {

namespace {

constexpr int kProbeMs = 200;

} // namespace

AutomationServer::AutomationServer(Handler handler, QObject* parent)
    : QObject(parent), m_handler(std::move(handler)), m_server(new QLocalServer(this)) {
    // Only the user who runs the app may drive it.
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    connect(m_server, &QLocalServer::newConnection, this, &AutomationServer::accept);
}

AutomationServer::~AutomationServer() = default;

QString AutomationServer::listen(const QString& name) {
    // Windows lets a second process open more instances of the same pipe name, so check for a SillyClipforge that
    // already answers instead of relying on listen() to fail.
    QLocalSocket probe;
    probe.connectToServer(name);
    if (probe.waitForConnected(kProbeMs)) {
        probe.abort();
        return QStringLiteral("Another SillyClipforge already listens on %1").arg(name);
    }
    if (m_server->listen(name)) {
        return {};
    }
    // Elsewhere a crashed app leaves its socket file behind; nobody answered on it, so it is stale.
#if !defined(Q_OS_WIN)
    QLocalServer::removeServer(name);
    if (m_server->listen(name)) {
        return {};
    }
#endif
    return m_server->errorString();
}

void AutomationServer::accept() {
    while (QLocalSocket* socket = m_server->nextPendingConnection()) {
        connect(socket, &QLocalSocket::readyRead, this, [this, socket] { read(socket); });
        connect(socket, &QLocalSocket::disconnected, this, [this, socket] {
            m_buffers.remove(socket);
            socket->deleteLater();
        });
    }
}

void AutomationServer::read(QLocalSocket* socket) {
    QByteArray& buffer = m_buffers[socket];
    buffer += socket->readAll();
    qsizetype end = 0;
    while ((end = buffer.indexOf('\n')) >= 0) {
        const QByteArray line = buffer.left(end).trimmed();
        buffer.remove(0, end + 1);
        if (!line.isEmpty()) {
            socket->write(respond(line) + '\n');
            socket->flush();
        }
    }
}

QByteArray AutomationServer::respond(const QByteArray& line) const {
    QJsonParseError parseError;
    const QJsonDocument request = QJsonDocument::fromJson(line, &parseError);
    QJsonObject response;
    if (!request.isObject()) {
        response.insert(AutomationKeys::kId, QJsonValue::Null);
        response.insert(AutomationKeys::kError, QStringLiteral("Not a JSON object: %1").arg(parseError.errorString()));
    } else {
        const QJsonObject object = request.object();
        response.insert(AutomationKeys::kId, object[AutomationKeys::kId]);
        const AutomationResult result =
            m_handler(object[AutomationKeys::kTool].toString(), object[AutomationKeys::kArguments].toObject());
        if (result.ok()) {
            response.insert(AutomationKeys::kResult, result.value);
        } else {
            response.insert(AutomationKeys::kError, result.error);
        }
    }
    return QJsonDocument(response).toJson(QJsonDocument::Compact);
}

} // namespace clipforge
