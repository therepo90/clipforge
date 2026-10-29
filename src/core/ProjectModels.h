#pragma once

#include "core/Timeline.h"

#include <QStringList>
#include <QVector>

namespace clipforge {

// A group the user made in the Clip Bin (any media, in any order); files not in a group are "ungrouped".
struct ClipBinGroup {
    QString name;
    QStringList paths;
    bool collapsed = false;
};

// What a project file holds: the edit and the Clip Bin's media files (absolute paths) and groups.
struct ProjectData {
    Timeline timeline;
    QStringList clipBin;
    QVector<ClipBinGroup> groups;
};

} // namespace clipforge
