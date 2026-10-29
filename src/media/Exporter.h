#pragma once

#include "core/Timeline.h"
#include "media/MediaModels.h"

#include <functional>

namespace clipforge {

// Produce: renders the whole timeline (picture through the Compositor, sound through the AudioMixer) into an
// MP4 file with H.264 video and AAC audio. Runs on the calling thread; call it from a worker.
class Exporter final {
public:
    // Called after every frame with the share done (0..1); returning false cancels.
    using Progress = std::function<bool(double)>;

    static ExportResult run(const Timeline& timeline, const ExportSettings& settings, const Progress& progress);

    // The canvas scaled down so its shorter side is at most maxShorterSide, with even dimensions.
    static QSize outputSize(QSize canvas, int maxShorterSide);
};

} // namespace clipforge
