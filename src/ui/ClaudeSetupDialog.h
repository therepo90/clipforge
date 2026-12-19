#pragma once

#include <QDialog>
#include <QStringList>

class QLabel;
class QPushButton;

namespace clipforge {

// Help › Edit with Claude (MCP): how to drive SillyClipforge by writing in Claude Desktop (or Claude Code), with a button
// that adds sillyclipforge-mcp to Claude Desktop's configuration, buttons that copy the configuration or the Claude Code
// command, and example requests.
class ClaudeSetupDialog final : public QDialog {
    Q_OBJECT

public:
    // mcpPath: sillyclipforge-mcp next to the app; configPaths: Claude Desktop's config files (tests pass a temp file).
    ClaudeSetupDialog(const QString& mcpPath, const QStringList& configPaths, QWidget* parent = nullptr);

    // What the Add button does; returns an error, empty on success.
    QString addToClaudeDesktop();
    bool isSetUp() const;

private:
    void updateStatus();

    QString m_mcpPath;
    QStringList m_configPaths;
    QLabel* m_status = nullptr;
    QPushButton* m_add = nullptr;
};

} // namespace clipforge
