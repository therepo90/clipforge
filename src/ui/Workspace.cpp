#include "ui/Workspace.h"

#include <QDir>

namespace clipforge {

QString Workspace::folder() {
    const QString path = QDir::home().filePath(QStringLiteral("Clipforge"));
    QDir().mkpath(path);
    return path;
}

} // namespace clipforge
