#include "automation/McpServer.h"

#include "automation/AutomationTools.h"
#include "testing/FakeAppConnection.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QTest>

using namespace clipforge;

namespace {

QJsonObject request(const QString& method, const QJsonObject& params = {}, int id = 1) {
    return {{"jsonrpc", "2.0"}, {"id", id}, {"method", method}, {"params", params}};
}

QJsonObject toolCall(const QString& name, const QJsonObject& arguments = {}) {
    return request(QStringLiteral("tools/call"), {{"name", name}, {"arguments", arguments}});
}

} // namespace

class McpServerTest : public QObject {
    Q_OBJECT

private slots:
    void initializeEchoesTheClientsProtocolVersion() {
        FakeAppConnection app;
        McpServer server(app);

        const auto reply = server.handle(request(QStringLiteral("initialize"), {{"protocolVersion", "2025-03-26"}}));

        QVERIFY(reply.has_value());
        const QJsonObject result = (*reply)["result"].toObject();
        QCOMPARE(result["protocolVersion"].toString(), QStringLiteral("2025-03-26"));
        QVERIFY(result["capabilities"].toObject().contains("tools"));
        QCOMPARE(result["serverInfo"].toObject()["name"].toString(), QStringLiteral("sillyclipforge"));
        QCOMPARE((*reply)["id"].toInt(), 1);
    }

    void answersNoNotification() {
        FakeAppConnection app;
        McpServer server(app);

        QVERIFY(!server.handle({{"jsonrpc", "2.0"}, {"method", "notifications/initialized"}}).has_value());
    }

    void listsEveryAutomationTool() {
        FakeAppConnection app;
        McpServer server(app);

        const QJsonArray tools = (*server.handle(request(QStringLiteral("tools/list"))))["result"].toObject()["tools"].toArray();

        QCOMPARE(tools, AutomationTools::definitions());
        QSet<QString> names;
        for (const QJsonValue& tool : tools) {
            QVERIFY(!tool["description"].toString().isEmpty());
            QCOMPARE(tool["inputSchema"].toObject()["type"].toString(), QStringLiteral("object"));
            names.insert(tool["name"].toString());
        }
        QCOMPARE(names.size(), tools.size());
        // No tool plays the video: an agent must never make sound on the user's machine.
        QVERIFY(!names.contains(QStringLiteral("play")));
    }

    void passesToolCallsToTheApp() {
        FakeAppConnection app;
        app.answer = {{{"track", 2}}, {}};
        McpServer server(app);

        const QJsonObject result = (*server.handle(toolCall(QStringLiteral("set_track"), {{"track", 2}, {"enabled", false}})))["result"].toObject();

        QCOMPARE(app.calls.size(), 1);
        QCOMPARE(app.calls[0].first, QStringLiteral("set_track"));
        QCOMPARE(app.calls[0].second["enabled"].toBool(true), false);
        QCOMPARE(result["isError"].toBool(), false);
        const QJsonObject content = result["content"].toArray()[0].toObject();
        QCOMPARE(content["type"].toString(), QStringLiteral("text"));
        QCOMPARE(QJsonDocument::fromJson(content["text"].toString().toUtf8()).object()["track"].toInt(), 2);
    }

    void reportsToolFailuresAsErrorResults() {
        FakeAppConnection app;
        app.answer = AutomationResult::failure(QStringLiteral("No clip 7"));
        McpServer server(app);

        const QJsonObject result = (*server.handle(toolCall(QStringLiteral("split"))))["result"].toObject();

        QCOMPARE(result["isError"].toBool(), true);
        QCOMPARE(result["content"].toArray()[0].toObject()["text"].toString(), QStringLiteral("No clip 7"));
    }

    void returnsSnapshotsAsImages() {
        FakeAppConnection app;
        app.answer = {{{AutomationKeys::kImage, "iVBORw0KGgo="}, {"width", 960}}, {}};
        McpServer server(app);

        const QJsonArray content = (*server.handle(toolCall(QStringLiteral("snapshot"))))["result"].toObject()["content"].toArray();

        QCOMPARE(content.size(), 2);
        QCOMPARE(content[0].toObject()["type"].toString(), QStringLiteral("image"));
        QCOMPARE(content[0].toObject()["mimeType"].toString(), QStringLiteral("image/png"));
        QCOMPARE(content[0].toObject()["data"].toString(), QStringLiteral("iVBORw0KGgo="));
        QVERIFY(!content[1].toObject()["text"].toString().contains(QLatin1String(AutomationKeys::kImage)));
    }

    void rejectsUnknownToolsWithoutCallingTheApp() {
        FakeAppConnection app;
        McpServer server(app);

        const QJsonObject reply = *server.handle(toolCall(QStringLiteral("format_disk")));

        QCOMPARE(reply["error"].toObject()["code"].toInt(), -32602);
        QVERIFY(app.calls.isEmpty());
    }

    void rejectsUnknownMethods() {
        FakeAppConnection app;
        McpServer server(app);

        QCOMPARE((*server.handle(request(QStringLiteral("resources/list"))))["error"].toObject()["code"].toInt(), -32601);
    }

    void answersBrokenJsonWithAParseError() {
        FakeAppConnection app;
        McpServer server(app);

        const auto line = server.handleLine("{not json");

        QVERIFY(line.has_value());
        QCOMPARE(QJsonDocument::fromJson(*line).object()["error"].toObject()["code"].toInt(), -32700);
    }
};

QTEST_GUILESS_MAIN(McpServerTest)
#include "McpServer.test.moc"
