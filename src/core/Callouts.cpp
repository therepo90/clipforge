#include "core/Callouts.h"

#include <algorithm>

namespace clipforge {

CalloutStyle Callouts::defaults(CalloutShape shape) {
    CalloutStyle style;
    style.shape = shape;
    style.fadeInUs = kDefaultFadeUs;
    style.fadeOutUs = kDefaultFadeUs;
    switch (shape) {
    case CalloutShape::Text:
        break;
    case CalloutShape::Rectangle:
        style.rect = {0.25, 0.35, 0.5, 0.3};
        style.fillColor = QColor(0x3b, 0x8e, 0xea, 220);
        style.borderColor = Qt::white;
        style.borderWidth = 0.006;
        break;
    case CalloutShape::Ellipse:
        style.rect = {0.3, 0.33, 0.4, 0.34};
        style.fillColor = QColor(0xe5, 0x48, 0x4d, 220);
        style.borderColor = Qt::white;
        style.borderWidth = 0.006;
        break;
    case CalloutShape::Arrow:
        style.rect = {0.3, 0.35, 0.3, 0.25};
        style.fillColor = QColor(0xe5, 0x48, 0x4d);
        style.borderWidth = 0.014;
        break;
    case CalloutShape::Highlight:
        style.rect = {0.25, 0.4, 0.5, 0.12};
        style.fillColor = QColor(0xff, 0xe1, 0x3a, 100);
        break;
    case CalloutShape::Spotlight:
        style.rect = {0.3, 0.3, 0.4, 0.4};
        style.strength = 0.65;
        break;
    case CalloutShape::Blur:
        style.rect = {0.35, 0.35, 0.3, 0.3};
        style.strength = 0.6;
        style.fadeInUs = 0;
        style.fadeOutUs = 0;
        break;
    }
    return style;
}

QString Callouts::name(CalloutShape shape) {
    switch (shape) {
    case CalloutShape::Text:
        return QStringLiteral("Text");
    case CalloutShape::Rectangle:
        return QStringLiteral("Rectangle");
    case CalloutShape::Ellipse:
        return QStringLiteral("Ellipse");
    case CalloutShape::Arrow:
        return QStringLiteral("Arrow");
    case CalloutShape::Highlight:
        return QStringLiteral("Highlight");
    case CalloutShape::Spotlight:
        return QStringLiteral("Spotlight");
    case CalloutShape::Blur:
        return QStringLiteral("Blur");
    }
    return {};
}

std::optional<CalloutShape> Callouts::fromName(const QString& name) {
    for (const CalloutShape shape : all()) {
        if (Callouts::name(shape).compare(name, Qt::CaseInsensitive) == 0) {
            return shape;
        }
    }
    return std::nullopt;
}

QList<CalloutShape> Callouts::all() {
    return {CalloutShape::Text,      CalloutShape::Rectangle, CalloutShape::Ellipse, CalloutShape::Arrow,
            CalloutShape::Highlight, CalloutShape::Spotlight, CalloutShape::Blur};
}

bool Callouts::hasText(CalloutShape shape) {
    return shape == CalloutShape::Text || shape == CalloutShape::Rectangle || shape == CalloutShape::Ellipse;
}

double Callouts::opacityAt(const Clip& callout, std::int64_t positionUs) {
    const std::int64_t fromStart = positionUs - callout.startUs;
    const std::int64_t toEnd = callout.endUs() - positionUs;
    double opacity = 1.0;
    if (callout.callout.fadeInUs > 0) {
        opacity = std::min(opacity, static_cast<double>(fromStart) / callout.callout.fadeInUs);
    }
    if (callout.callout.fadeOutUs > 0) {
        opacity = std::min(opacity, static_cast<double>(toEnd) / callout.callout.fadeOutUs);
    }
    return std::clamp(opacity, 0.0, 1.0);
}

} // namespace clipforge
