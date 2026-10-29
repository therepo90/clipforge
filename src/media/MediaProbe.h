#pragma once

#include "media/MediaModels.h"

namespace clipforge {

// Reads what a media file contains (duration, best video and audio stream) with libavformat.
class MediaProbe final {
public:
    ProbeResult probe(const QString& path) const;
};

} // namespace clipforge
