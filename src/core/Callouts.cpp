#include "core/Callouts.h"

#include <QObject>

#include <algorithm>

namespace clipforge {

namespace {

// The reference editor's callouts come in strong colours with white or dark outlines.
const QColor kRed(0xe5, 0x3e, 0x36);
const QColor kBlue(0x2c, 0x7b, 0xd8);
const QColor kInk(0x26, 0x28, 0x2c);

// Shape callouts: glossy fill, white outline, shadow, white bold text.
CalloutStyle shapeStyle(CalloutShape shape, const QColor& fill) {
    CalloutStyle style;
    style.shape = shape;
    style.fillColor = fill;
    style.borderColor = Qt::white;
    style.borderWidth = 0.004;
    style.textColor = Qt::white;
    style.shadow = true;
    style.gradient = true;
    return style;
}

} // namespace

CalloutStyle Callouts::defaults(CalloutShape shape) {
    CalloutStyle style;
    switch (shape) {
    case CalloutShape::Text:
        // Text alone, readable over any picture thanks to its shadow.
        style.shape = shape;
        style.rect = {0.15, 0.42, 0.7, 0.16};
        style.fillColor = QColor(0, 0, 0, 0);
        style.fontSize = 0.07;
        style.shadow = true;
        break;
    case CalloutShape::Rectangle:
        style = shapeStyle(shape, kBlue);
        style.rect = {0.3, 0.38, 0.4, 0.2};
        break;
    case CalloutShape::Ellipse:
        style = shapeStyle(shape, kRed);
        style.rect = {0.33, 0.34, 0.34, 0.3};
        break;
    case CalloutShape::SpeechBubble:
    case CalloutShape::ThoughtBubble:
        // The classic white bubble with a dark outline and dark text.
        style = shapeStyle(shape, QColor(0xfd, 0xfd, 0xfd));
        style.rect = shape == CalloutShape::SpeechBubble ? QRectF(0.12, 0.12, 0.36, 0.2) : QRectF(0.12, 0.1, 0.36, 0.24);
        style.borderColor = kInk;
        style.borderWidth = 0.003;
        style.textColor = kInk;
        style.tail = shape == CalloutShape::SpeechBubble ? QPointF(0.22, 1.6) : QPointF(0.25, 1.75);
        break;
    case CalloutShape::Arrow:
        style = shapeStyle(shape, kRed);
        style.rect = {0.3, 0.35, 0.3, 0.25};
        // The shaft's thickness.
        style.borderWidth = 0.03;
        break;
    case CalloutShape::SketchArrow:
    case CalloutShape::SketchCircle:
    case CalloutShape::SketchRectangle:
        style.shape = shape;
        style.fillColor = kRed;
        style.borderWidth = shape == CalloutShape::SketchArrow ? 0.009 : 0.008;
        style.rect = shape == CalloutShape::SketchArrow ? QRectF(0.3, 0.35, 0.3, 0.25) : QRectF(0.3, 0.3, 0.4, 0.4);
        style.shadow = true;
        break;
    case CalloutShape::Highlight:
        style.shape = shape;
        style.rect = {0.25, 0.4, 0.5, 0.12};
        style.fillColor = QColor(0xff, 0xe1, 0x3a, 100);
        break;
    case CalloutShape::Spotlight:
        style.shape = shape;
        style.rect = {0.3, 0.3, 0.4, 0.4};
        style.strength = 0.65;
        break;
    case CalloutShape::Blur:
        style.shape = shape;
        style.rect = {0.35, 0.35, 0.3, 0.3};
        style.strength = 0.6;
        break;
    case CalloutShape::Keystroke:
        // Key caps: light keys, dark letters.
        style = shapeStyle(shape, QColor(0xf4, 0xf5, 0xf7));
        style.rect = {0.3, 0.76, 0.4, 0.13};
        style.borderColor = QColor(0x8e, 0x93, 0x9b);
        style.borderWidth = 0.002;
        style.textColor = kInk;
        style.fontSize = 0.05;
        break;
    }
    // Effects appear and go at once; everything else fades.
    const bool fades = shape != CalloutShape::Blur && !isSketch(shape);
    style.fadeInUs = fades ? kDefaultFadeUs : 0;
    style.fadeOutUs = shape == CalloutShape::Blur ? 0 : kDefaultFadeUs;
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
    case CalloutShape::SpeechBubble:
        return QStringLiteral("Speech bubble");
    case CalloutShape::ThoughtBubble:
        return QStringLiteral("Thought bubble");
    case CalloutShape::Arrow:
        return QStringLiteral("Arrow");
    case CalloutShape::SketchArrow:
        return QStringLiteral("Sketch arrow");
    case CalloutShape::SketchCircle:
        return QStringLiteral("Sketch circle");
    case CalloutShape::SketchRectangle:
        return QStringLiteral("Sketch rectangle");
    case CalloutShape::Highlight:
        return QStringLiteral("Highlight");
    case CalloutShape::Spotlight:
        return QStringLiteral("Spotlight");
    case CalloutShape::Blur:
        return QStringLiteral("Blur");
    case CalloutShape::Keystroke:
        return QStringLiteral("Keystroke");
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
    QList<CalloutShape> shapes;
    for (const auto& [section, tools] : gallery()) {
        shapes.append(tools);
    }
    return shapes;
}

QList<QPair<QString, QList<CalloutShape>>> Callouts::gallery() {
    return {
        {QObject::tr("Shapes with text"),
         {CalloutShape::Text, CalloutShape::SpeechBubble, CalloutShape::ThoughtBubble, CalloutShape::Rectangle,
          CalloutShape::Ellipse}},
        {QObject::tr("Arrows and sketch motion"),
         {CalloutShape::Arrow, CalloutShape::SketchArrow, CalloutShape::SketchCircle, CalloutShape::SketchRectangle}},
        {QObject::tr("Special"),
         {CalloutShape::Highlight, CalloutShape::Spotlight, CalloutShape::Blur, CalloutShape::Keystroke}},
    };
}

QString Callouts::defaultText(CalloutShape shape) {
    switch (shape) {
    case CalloutShape::Keystroke:
        return QStringLiteral("Ctrl + C");
    case CalloutShape::Text:
    case CalloutShape::Rectangle:
    case CalloutShape::Ellipse:
    case CalloutShape::SpeechBubble:
    case CalloutShape::ThoughtBubble:
        return QObject::tr("Your text here");
    default:
        return {};
    }
}

bool Callouts::hasText(CalloutShape shape) { return !defaultText(shape).isEmpty(); }

bool Callouts::isLine(CalloutShape shape) { return shape == CalloutShape::Arrow || shape == CalloutShape::SketchArrow; }

bool Callouts::isSketch(CalloutShape shape) {
    return shape == CalloutShape::SketchArrow || shape == CalloutShape::SketchCircle || shape == CalloutShape::SketchRectangle;
}

bool Callouts::hasTail(CalloutShape shape) {
    return shape == CalloutShape::SpeechBubble || shape == CalloutShape::ThoughtBubble;
}

bool Callouts::usesFill(CalloutShape shape) {
    return shape != CalloutShape::Spotlight && shape != CalloutShape::Blur;
}

bool Callouts::usesBorder(CalloutShape shape) {
    return shape == CalloutShape::Rectangle || shape == CalloutShape::Ellipse || shape == CalloutShape::SpeechBubble ||
           shape == CalloutShape::ThoughtBubble || shape == CalloutShape::Arrow || shape == CalloutShape::Keystroke ||
           shape == CalloutShape::Text;
}

bool Callouts::usesThickness(CalloutShape shape) {
    return usesBorder(shape) || isSketch(shape);
}

bool Callouts::usesStrength(CalloutShape shape) { return shape == CalloutShape::Spotlight || shape == CalloutShape::Blur; }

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

double Callouts::drawProgress(const Clip& callout, std::int64_t positionUs) {
    if (!isSketch(callout.callout.shape)) {
        return 1.0;
    }
    const double drawn = static_cast<double>(positionUs - callout.startUs) / kSketchDrawUs;
    return std::clamp(drawn, 0.0, 1.0);
}

QList<CalloutTheme> Callouts::themes() {
    return {
        {QObject::tr("Red"), kRed, Qt::white, Qt::white},
        {QObject::tr("Blue"), kBlue, Qt::white, Qt::white},
        {QObject::tr("Green"), QColor(0x2f, 0xa8, 0x4f), Qt::white, Qt::white},
        {QObject::tr("Orange"), QColor(0xf2, 0x8c, 0x1c), Qt::white, Qt::white},
        {QObject::tr("Purple"), QColor(0x7b, 0x4f, 0xd6), Qt::white, Qt::white},
        {QObject::tr("Yellow"), QColor(0xff, 0xd4, 0x2a), kInk, kInk},
        {QObject::tr("White"), QColor(0xfd, 0xfd, 0xfd), kInk, kInk},
        {QObject::tr("Black"), QColor(0x1f, 0x21, 0x25), Qt::white, Qt::white},
    };
}

void Callouts::applyTheme(CalloutStyle& style, const CalloutTheme& theme) {
    // A highlight keeps its see-through fill.
    QColor fill = theme.fill;
    if (style.shape == CalloutShape::Highlight) {
        fill.setAlpha(style.fillColor.alpha());
    }
    style.fillColor = fill;
    if (style.borderColor.alpha() > 0) {
        style.borderColor = theme.border;
    }
    style.textColor = style.shape == CalloutShape::Text ? theme.fill : theme.text;
}

} // namespace clipforge
