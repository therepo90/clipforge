#pragma once

#include "automation/McpServer.h"

#include <QList>
#include <QPair>

namespace clipforge {

// Stands in for the running app: records the calls and answers with a preset result.
class FakeAppConnection final : public AppConnection {
public:
    AutomationResult call(const QString& tool, const QJsonObject& arguments) override {
        calls.append({tool, arguments});
        return answer;
    }

    AutomationResult answer;
    QList<QPair<QString, QJsonObject>> calls;
};

} // namespace clipforge
