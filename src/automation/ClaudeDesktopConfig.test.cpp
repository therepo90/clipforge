#include "automation/ClaudeDesktopConfig.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

using namespace clipforge;

namespace {

QJsonObject read(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}

void write(const QString& path, const QByteArray& content) {
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(content);
}

// mcpServers.<name>.command in a config.
QString commandOf(const QJsonObject& root, const QString& name) {
    return root.value(QStringLiteral("mcpServers")).toObject().value(name).toObject().value(QStringLiteral("command")).toString();
}

const QString kCommand = QStringLiteral("C:/Apps/Clipforge/clipforge-mcp.exe");

} // namespace

class ClaudeDesktopConfigTest final : public QObject {
    Q_OBJECT

private slots:
    void createsAMissingFileWithTheServer() {
        QTemporaryDir folder;
        const QString path = folder.filePath(QStringLiteral("Claude/claude_desktop_config.json"));

        QVERIFY(ClaudeDesktopConfig::addServer(path, QStringLiteral("clipforge"), kCommand).isEmpty());

        QCOMPARE(commandOf(read(path), QStringLiteral("clipforge")), kCommand);
        QVERIFY(ClaudeDesktopConfig::hasServer(path, QStringLiteral("clipforge"), kCommand));
    }

    void keepsOtherServersAndSettings() {
        QTemporaryDir folder;
        const QString path = folder.filePath(QStringLiteral("claude_desktop_config.json"));
        write(path, R"({"mcpServers": {"files": {"command": "npx", "args": ["x"]}}, "theme": "dark"})");

        QVERIFY(ClaudeDesktopConfig::addServer(path, QStringLiteral("clipforge"), kCommand).isEmpty());

        const QJsonObject root = read(path);
        QCOMPARE(root.value(QStringLiteral("theme")).toString(), QStringLiteral("dark"));
        QCOMPARE(commandOf(root, QStringLiteral("files")), QStringLiteral("npx"));
        QCOMPARE(commandOf(root, QStringLiteral("clipforge")), kCommand);
        QVERIFY(QFile::exists(path + QStringLiteral(".bak")));
    }

    void leavesAFileItCannotReadAlone() {
        QTemporaryDir folder;
        const QString path = folder.filePath(QStringLiteral("claude_desktop_config.json"));
        write(path, "{ not json");

        QVERIFY(!ClaudeDesktopConfig::addServer(path, QStringLiteral("clipforge"), kCommand).isEmpty());

        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("{ not json"));
    }

    void givesASnippetToPasteByHand() {
        const QJsonObject root = QJsonDocument::fromJson(ClaudeDesktopConfig::snippet(QStringLiteral("clipforge"), kCommand).toUtf8()).object();

        QCOMPARE(commandOf(root, QStringLiteral("clipforge")), kCommand);
    }
};

QTEST_GUILESS_MAIN(ClaudeDesktopConfigTest)
#include "ClaudeDesktopConfig.test.moc"
