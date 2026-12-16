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
    // Export audio as (Ctrl+D): the timeline's mix alone, as .wav (16-bit PCM) or .m4a (AAC) by the path's extension.
    static ExportResult exportAudio(const Timeline& timeline, const QString& path, const Progress& progress);

    // The canvas scaled down so its shorter side is at most maxShorterSide, with even dimensions.
    static QSize outputSize(QSize canvas, int maxShorterSide);
    // The video bit rate used when the settings name none: 0.12 bits per pixel per frame (~7.5 Mbit/s at 1080p30).
    static std::int64_t automaticVideoBitRate(QSize size, int framesPerSecond);
};

} // namespace clipforge
