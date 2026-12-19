#include "automation/McpServer.h"

#include "automation/AutomationTools.h"

#include <QJsonArray>
#include <QJsonDocument>

namespace clipforge {

namespace {

// JSON-RPC 2.0 error codes.
constexpr int kParseError = -32700;
constexpr int kInvalidRequest = -32600;
constexpr int kMethodNotFound = -32601;
constexpr int kInvalidParams = -32602;

const QString kInstructions = QStringLiteral(
    "Drives the SillyClipforge video editor that is open on the user's screen (it is started when needed); every edit "
    "shows live and can be undone. Call get_state first to see tracks, clip ids and the Clip Bin; times are in "
    "seconds, track 0 is the bottom track. Use snapshot to look at a frame and produce to render an MP4.");

QJsonObject response(const QJsonValue& id, const QJsonObject& result) {
    return {{"jsonrpc", "2.0"}, {"id", id}, {"result", result}};
}

QJsonObject errorResponse(const QJsonValue& id, int code, const QString& message) {
    return {{"jsonrpc", "2.0"}, {"id", id}, {"error", QJsonObject{{"code", code}, {"message", message}}}};
}

QJsonObject textContent(const QString& text) { return {{"type", "text"}, {"text", text}}; }

bool isKnownTool(const QString& name) {
    for (const QJsonValue& tool : AutomationTools::definitions()) {
        if (tool["name"].toString() == name) {
            return true;
        }
    }
    return false;
}

} // namespace

McpServer::McpServer(AppConnection& app) : m_app(app) {}

std::optional<QByteArray> McpServer::handleLine(const QByteArray& line) {
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(line, &parseError);
    std::optional<QJsonObject> reply;
    if (parseError.error != QJsonParseError::NoError) {
        reply = errorResponse(QJsonValue::Null, kParseError, parseError.errorString());
    } else if (!document.isObject()) {
        reply = errorResponse(QJsonValue::Null, kInvalidRequest, QStringLiteral("Expected a JSON-RPC object"));
    } else {
        reply = handle(document.object());
    }
    if (!reply) {
        return std::nullopt;
    }
    return QJsonDocument(*reply).toJson(QJsonDocument::Compact);
}

std::optional<QJsonObject> McpServer::handle(const QJsonObject& message) {
    const QString method = message["method"].toString();
    // Notifications (no id) get no answer: notifications/initialized, notifications/cancelled, ...
    if (!message.contains("id")) {
        return std::nullopt;
    }
    const QJsonValue id = message["id"];
    const QJsonObject params = message["params"].toObject();
    if (method == "initialize") {
        const QString version = params["protocolVersion"].toString(QLatin1String(kDefaultProtocolVersion));
        return response(id, {{"protocolVersion", version},
                             {"capabilities", QJsonObject{{"tools", QJsonObject{{"listChanged", false}}}}},
                             {"serverInfo", QJsonObject{{"name", "sillyclipforge"}, {"version", "0.1.0"}}},
                             {"instructions", kInstructions}});
    }
    if (method == "ping") {
        return response(id, {});
    }
    if (method == "tools/list") {
        return response(id, {{"tools", AutomationTools::definitions()}});
    }
    if (method == "tools/call") {
        if (!isKnownTool(params["name"].toString())) {
            return errorResponse(id, kInvalidParams, QStringLiteral("Unknown tool: %1").arg(params["name"].toString()));
        }
        return response(id, callTool(params));
    }
    return errorResponse(id, kMethodNotFound, QStringLiteral("Method not found: %1").arg(method));
}

QJsonObject McpServer::callTool(const QJsonObject& params) {
    const AutomationResult result = m_app.call(params["name"].toString(), params["arguments"].toObject());
    if (!result.ok()) {
        // Tool failures go back to the agent as a result it can read and react to, not as a protocol error.
        return {{"content", QJsonArray{textContent(result.error)}}, {"isError", true}};
    }
    QJsonObject value = result.value;
    QJsonArray content;
    if (value.contains(AutomationKeys::kImage)) {
        content.append(QJsonObject{{"type", "image"}, {"data", value.take(AutomationKeys::kImage)}, {"mimeType", "image/png"}});
    }
    content.append(textContent(QString::fromUtf8(QJsonDocument(value).toJson(QJsonDocument::Compact))));
    return {{"content", content}, {"isError", false}};
}

} // namespace clipforge
