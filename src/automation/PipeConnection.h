#pragma once

#include "automation/McpServer.h"

#include <QLocalSocket>

namespace clipforge {

// sillyclipforge-mcp's link to the app over the automation pipe. Blocking, for a bridge that has nothing else to do.
// When no app answers it starts one (appPath) and waits for its pipe.
class PipeConnection final : public AppConnection {
public:
    struct Timeouts {
        int connectMs = 1'000;
        // How long a just-started app may take to open its pipe.
        int startMs = 20'000;
        int callMs = 120'000;
        // produce renders the whole timeline.
        int produceMs = 60 * 60'000;
    };

    PipeConnection(QString pipeName, QString appPath, Timeouts timeouts);
    PipeConnection(QString pipeName, QString appPath) : PipeConnection(std::move(pipeName), std::move(appPath), Timeouts{}) {}

    AutomationResult call(const QString& tool, const QJsonObject& arguments) override;

private:
    // Returns an error, empty when connected.
    QString connect();

    QString m_pipeName;
    QString m_appPath;
    Timeouts m_timeouts;
    QLocalSocket m_socket;
    QByteArray m_buffer;
    qint64 m_nextId = 1;
};

} // namespace clipforge
