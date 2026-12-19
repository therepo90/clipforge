#include "ui/Workspace.h"

#include <QDir>

namespace clipforge {

QString Workspace::folder() {
    const QDir home = QDir::home();
    const QString path = home.filePath(QLatin1String(kFolderName));
    // Until the app was renamed (ADR 0018) the folder was ~/Clipforge; a user who has only that one keeps it, so
    // their projects, recent files and logs stay where they were.
    const QString legacy = home.filePath(QLatin1String(kLegacyFolderName));
    if (!QDir(path).exists() && QDir(legacy).exists()) {
        return legacy;
    }
    QDir().mkpath(path);
    return path;
}

} // namespace clipforge
