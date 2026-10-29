#pragma once

#include "core/TimelineModels.h"

#include <QList>
#include <QPair>

#include <optional>

namespace clipforge {

// What each callout tool starts with, and the names the UI, project files and automation use for the tools.
class Callouts final {
public:
    // Every new callout fades in and out over this long.
    static constexpr std::int64_t kDefaultFadeUs = 500'000;
    // How long a sketch-motion callout takes to draw itself on.
    static constexpr std::int64_t kSketchDrawUs = 700'000;

    static CalloutStyle defaults(CalloutShape shape);
    static QString name(CalloutShape shape);
    // The shape for a name (as name() returns it, case-insensitive); nullopt for an unknown name.
    static std::optional<CalloutShape> fromName(const QString& name);
    static QList<CalloutShape> all();
    // The gallery's sections, in the reference editor's order.
    static QList<QPair<QString, QList<CalloutShape>>> gallery();
    // What a new callout of the tool says.
    static QString defaultText(CalloutShape shape);
    // Whether the tool shows text (the effects, arrows and sketches do not).
    static bool hasText(CalloutShape shape);
    // Tools drawn from one corner of their rectangle to the other (flips choose which).
    static bool isLine(CalloutShape shape);
    static bool isSketch(CalloutShape shape);
    // Bubbles with a tail that can be dragged.
    static bool hasTail(CalloutShape shape);
    // Which of fill, border, thickness and strength the tool uses (the Callouts tab hides the rest).
    static bool usesFill(CalloutShape shape);
    static bool usesBorder(CalloutShape shape);
    static bool usesThickness(CalloutShape shape);
    static bool usesStrength(CalloutShape shape);
    // How visible the callout is at a position: fades in and out at its ends (0..1).
    static double opacityAt(const Clip& callout, std::int64_t positionUs);
    // How much of a sketch-motion callout is drawn at a position (0..1); 1 for other tools.
    static double drawProgress(const Clip& callout, std::int64_t positionUs);

    static QList<CalloutTheme> themes();
    static void applyTheme(CalloutStyle& style, const CalloutTheme& theme);
};

} // namespace clipforge
