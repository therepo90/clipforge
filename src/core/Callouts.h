#pragma once

#include "core/TimelineModels.h"

#include <QList>

#include <optional>

namespace clipforge {

// What each callout tool starts with, and the names the UI and the automation use for the tools.
class Callouts final {
public:
    static constexpr std::int64_t kDefaultFadeUs = 300'000;

    static CalloutStyle defaults(CalloutShape shape);
    static QString name(CalloutShape shape);
    // The shape for a name (as name() returns it, case-insensitive); nullopt for an unknown name.
    static std::optional<CalloutShape> fromName(const QString& name);
    static QList<CalloutShape> all();
    // Whether the tool shows text (the effects Highlight, Spotlight and Blur do not).
    static bool hasText(CalloutShape shape);
    // How visible the callout is at a position: fades in and out at its ends (0..1).
    static double opacityAt(const Clip& callout, std::int64_t positionUs);
};

} // namespace clipforge
