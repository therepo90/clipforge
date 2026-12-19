#pragma once

#include <QJsonArray>
#include <QString>

namespace clipforge {

// The tools an agent can call (through the MCP bridge) to drive a running SillyClipforge: their names, descriptions and
// JSON input schemas. One list for the bridge (tools/list) and the app (which runs them).
class AutomationTools final {
public:
    // MCP tool definitions: [{name, description, inputSchema}].
    static QJsonArray definitions();
    // The name of the local pipe a running SillyClipforge listens on for this user.
    static QString defaultPipeName();
};

} // namespace clipforge
