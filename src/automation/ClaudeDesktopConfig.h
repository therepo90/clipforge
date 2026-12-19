#pragma once

#include <QString>
#include <QStringList>

namespace clipforge {

// Claude Desktop's MCP configuration (claude_desktop_config.json, key "mcpServers"): Help › Edit with Claude adds
// sillyclipforge-mcp there so the user can edit by writing in Claude Desktop (ADR 0016).
class ClaudeDesktopConfig final {
public:
    static constexpr const char* kServerName = "sillyclipforge";

    // The config files Claude Desktop reads here: %APPDATA%\Claude\claude_desktop_config.json (macOS:
    // ~/Library/Application Support/Claude/...), plus the Microsoft Store package's own copy where one exists.
    static QStringList configPaths();
    // Adds or replaces mcpServers.<name> = {"command": command}; everything else in the file stays. A file that
    // exists is copied to <file>.bak first; a missing one is created. Returns an error, empty on success.
    static QString addServer(const QString& configPath, const QString& name, const QString& command);
    // Whether the file names that server with that command.
    static bool hasServer(const QString& configPath, const QString& name, const QString& command);
    // The JSON to paste by hand: {"mcpServers": {"sillyclipforge": {"command": "..."}}}.
    static QString snippet(const QString& name, const QString& command);
};

} // namespace clipforge
