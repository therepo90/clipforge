#pragma once

#include "core/Timeline.h"
#include "media/MediaModels.h"

#include <QList>
#include <QPair>
#include <QString>

namespace clipforge {

// One section of the Keyboard Shortcuts window: rows of (what it does, keys or gesture).
struct ShortcutGroup {
    QString title;
    QList<QPair<QString, QString>> rows;
};

// A Clip Bin clip shown in the preview on its own (double-click in the Clip Bin), as a one-clip timeline so
// the preview, playback and sound work exactly as for the project.
struct SourcePreview {
    MediaInfo media;
    Timeline timeline;
    std::int64_t positionUs = 0;
};

} // namespace clipforge
