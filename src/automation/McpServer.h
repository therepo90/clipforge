#pragma once

#include "automation/AutomationModels.h"

#include <QByteArray>
#include <QJsonObject>

#include <optional>

namespace clipforge {

// The running app as the MCP server sees it: runs one tool and returns its result.
class AppConnection {
public:
    virtual ~AppConnection() = default;
    virtual AutomationResult call(const QString& tool, const QJsonObject& arguments) = 0;
};

// The Model Context Protocol (JSON-RPC 2.0 over stdio, one message per line) for sillyclipforge-mcp: answers
// initialize, ping and tools/list itself and passes tools/call to the app.
class McpServer final {
public:
    static constexpr char kDefaultProtocolVersion[] = "2025-06-18";

    explicit McpServer(AppConnection& app);

    // The response to one line, or nothing for a notification.
    std::optional<QByteArray> handleLine(const QByteArray& line);
    std::optional<QJsonObject> handle(const QJsonObject& message);

private:
    QJsonObject callTool(const QJsonObject& params);

    AppConnection& m_app;
};

} // namespace clipforge
