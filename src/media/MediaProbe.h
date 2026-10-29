#pragma once

#include "media/MediaModels.h"

namespace clipforge {

// Reads what a media file contains (duration, best video and audio stream) with libavformat.
class MediaProbe final {
public:
    ProbeResult probe(const QString& path) const;
    // A picture has video but no length; a video has both; anything else with sound is audio.
    static MediaType typeOf(const MediaInfo& media);
};

} // namespace clipforge
