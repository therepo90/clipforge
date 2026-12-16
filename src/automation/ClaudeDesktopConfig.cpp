#include "automation/ClaudeDesktopConfig.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace clipforge {

namespace {

constexpr const char* kFileName = "claude_desktop_config.json";
constexpr const char* kServersKey = "mcpServers";

QJsonObject serverEntry(const QString& command) { return {{QStringLiteral("command"), command}}; }

} // namespace

QStringList ClaudeDesktopConfig::configPaths() {
    QStringList paths;
#if defined(Q_OS_WIN)
    const QString roaming = qEnvironmentVariable("APPDATA");
    paths.append(QDir(roaming).filePath(QStringLiteral("Claude/") + QLatin1String(kFileName)));
    // The Store version may keep its own copy under its package folder; update that one too when it exists.
    const QDir packages(QDir(qEnvironmentVariable("LOCALAPPDATA")).filePath(QStringLiteral("Packages")));
    for (const QString& package : packages.entryList({QStringLiteral("Claude_*")}, QDir::Dirs)) {
        const QString path = packages.filePath(package + QStringLiteral("/LocalCache/Roaming/Claude/") + QLatin1String(kFileName));
        if (QFileInfo::exists(path)) {
            paths.append(path);
        }
    }
#elif defined(Q_OS_MACOS)
    paths.append(QDir::home().filePath(QStringLiteral("Library/Application Support/Claude/") + QLatin1String(kFileName)));
#else
    paths.append(QDir(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)).filePath(QStringLiteral("Claude/") + QLatin1String(kFileName)));
#endif
    return paths;
}

QString ClaudeDesktopConfig::addServer(const QString& configPath, const QString& name, const QString& command) {
    QJsonObject root;
    if (QFileInfo::exists(configPath)) {
        QFile file(configPath);
        if (!file.open(QIODevice::ReadOnly)) {
            return QStringLiteral("Cannot read %1: %2").arg(QDir::toNativeSeparators(configPath), file.errorString());
        }
        const QByteArray content = file.readAll();
        file.close();
        if (!content.trimmed().isEmpty()) {
            QJsonParseError error{};
            const QJsonDocument document = QJsonDocument::fromJson(content, &error);
            if (error.error != QJsonParseError::NoError || !document.isObject()) {
                // Never overwrite a file we do not understand.
                return QStringLiteral("%1 is not valid JSON (%2); fix it or add the server by hand")
                    .arg(QDir::toNativeSeparators(configPath), error.errorString());
            }
            root = document.object();
        }
        const QString backup = configPath + QStringLiteral(".bak");
        QFile::remove(backup);
        if (!QFile::copy(configPath, backup)) {
            return QStringLiteral("Cannot back up %1").arg(QDir::toNativeSeparators(configPath));
        }
    }
    QJsonObject servers = root.value(QLatin1String(kServersKey)).toObject();
    servers.insert(name, serverEntry(command));
    root.insert(QLatin1String(kServersKey), servers);

    QDir().mkpath(QFileInfo(configPath).absolutePath());
    QSaveFile out(configPath);
    if (!out.open(QIODevice::WriteOnly) || out.write(QJsonDocument(root).toJson(QJsonDocument::Indented)) < 0 || !out.commit()) {
        return QStringLiteral("Cannot write %1: %2").arg(QDir::toNativeSeparators(configPath), out.errorString());
    }
    return {};
}

bool ClaudeDesktopConfig::hasServer(const QString& configPath, const QString& name, const QString& command) {
    QFile file(configPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QJsonObject server = QJsonDocument::fromJson(file.readAll()).object().value(QLatin1String(kServersKey)).toObject().value(name).toObject();
    const auto normal = [](const QString& path) { return QDir::cleanPath(QDir::fromNativeSeparators(path)); };
    return normal(server.value(QStringLiteral("command")).toString()).compare(normal(command), Qt::CaseInsensitive) == 0;
}

QString ClaudeDesktopConfig::snippet(const QString& name, const QString& command) {
    const QJsonObject root{{QLatin1String(kServersKey), QJsonObject{{name, serverEntry(command)}}}};
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

} // namespace clipforge
