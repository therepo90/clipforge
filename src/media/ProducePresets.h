#pragma once

#include "media/MediaModels.h"

#include <QList>

#include <optional>

namespace clipforge {

// What each Produce preset makes: its name in the Production Wizard, its id for automation, and the export
// settings it gives for a project's canvas.
class ProducePresets final {
public:
    // YouTube's recommended rate for 1080p uploads at 30 fps.
    static constexpr std::int64_t kYouTubeBitRate = 12'000'000;

    static QList<ProducePreset> all();
    static QString name(ProducePreset preset);
    // A short id such as "youtube_short" (automation's `preset` argument).
    static QString id(ProducePreset preset);
    static std::optional<ProducePreset> fromId(const QString& id);
    // custom is the frame size for ProducePreset::Custom (ignored otherwise).
    static ExportSettings settings(ProducePreset preset, QSize canvas, const QString& path, QSize custom = {});
};

} // namespace clipforge
