#pragma once

#include "core/Timeline.h"

#include <QStringList>

namespace clipforge {

// What a project file holds: the edit and the Clip Bin's media files (absolute paths).
struct ProjectData {
    Timeline timeline;
    QStringList clipBin;
};

} // namespace clipforge
