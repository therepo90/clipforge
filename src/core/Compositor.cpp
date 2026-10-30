#include "core/Compositor.h"

#include "core/Callouts.h"

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QTransform>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace clipforge {

namespace {

// Text boxes get this much room around the text, as a share of the text height.
constexpr double kTextPadding = 0.35;
// Rounded corners of rectangles and speech bubbles, as a share of the shorter side.
constexpr double kCornerShare = 0.22;
// Blur: the picture under the callout is shrunk by up to this factor and scaled back up, twice.
constexpr double kMaxBlurFactor = 40.0;
constexpr int kMaxSpotlightDarkness = 220;
// A production frame of another shape: how strongly the covering copy behind the canvas is blurred and dimmed.
constexpr double kFillBlurFactor = 40.0;
constexpr int kFillDimming = 90;
// Shadows fall down and right, as a share of the canvas's shorter side.
constexpr double kShadowOffsetX = 0.005;
constexpr double kShadowOffsetY = 0.008;

using Stroke = QVector<QPointF>;

QPointF unitVector(QPointF vector) {
    const double length = std::hypot(vector.x(), vector.y());
    return length > 0 ? vector / length : QPointF(1, 0);
}

QPointF rotated(QPointF vector, double radians) {
    return {vector.x() * std::cos(radians) - vector.y() * std::sin(radians),
            vector.x() * std::sin(radians) + vector.y() * std::cos(radians)};
}

// Hand-drawn strokes: a little wobble and overshoot so they look sketched, the same on every frame.
QVector<Stroke> sketchStrokes(CalloutShape shape, const QRectF& box, QPointF tail, QPointF tip) {
    QVector<Stroke> strokes;
    if (shape == CalloutShape::SketchCircle) {
        Stroke loop;
        constexpr int kPoints = 120;
        // Starts at the upper left and goes a bit past where it began, slightly spiralling, like a pen would.
        const double start = std::numbers::pi * 1.15;
        const double sweep = std::numbers::pi * 2.12;
        for (int i = 0; i < kPoints; ++i) {
            const double t = static_cast<double>(i) / (kPoints - 1);
            const double angle = start + t * sweep;
            const double radius = (0.95 + 0.08 * t) * (1.0 + 0.02 * std::sin(angle * 5.0));
            loop.append(box.center() + QPointF(std::cos(angle) * box.width() / 2 * radius, std::sin(angle) * box.height() / 2 * radius));
        }
        strokes.append(loop);
    } else if (shape == CalloutShape::SketchRectangle) {
        const double overshoot = std::min(box.width(), box.height()) * 0.06;
        const QPointF corners[4] = {box.topLeft(), box.topRight(), box.bottomRight(), box.bottomLeft()};
        for (int side = 0; side < 4; ++side) {
            const QPointF from = corners[side];
            const QPointF to = corners[(side + 1) % 4];
            const QPointF along = unitVector(to - from);
            const QPointF across(-along.y(), along.x());
            // Each side runs a little past the corners and leans a touch.
            const double lean = (side % 2 == 0 ? 1.0 : -1.0) * overshoot * 0.25;
            strokes.append({from - along * overshoot + across * lean, to + along * overshoot - across * lean});
        }
    } else {
        // A gently curved shaft, then the two strokes of the head.
        const QPointF direction = tip - tail;
        const double length = std::hypot(direction.x(), direction.y());
        const QPointF across = QPointF(-direction.y(), direction.x()) / std::max(length, 1.0);
        const QPointF control = (tail + tip) / 2 + across * length * 0.08;
        Stroke shaft;
        constexpr int kPoints = 40;
        for (int i = 0; i < kPoints; ++i) {
            const double t = static_cast<double>(i) / (kPoints - 1);
            shaft.append(tail * (1 - t) * (1 - t) + control * 2 * (1 - t) * t + tip * t * t);
        }
        strokes.append(shaft);
        const QPointF back = unitVector(control - tip) * std::max(length * 0.22, 6.0);
        strokes.append({tip, tip + rotated(back, 0.5)});
        strokes.append({tip, tip + rotated(back, -0.5)});
    }
    return strokes;
}

// The first share of the strokes' total length, so a sketch draws itself on.
QVector<Stroke> drawnPart(const QVector<Stroke>& strokes, double progress) {
    double total = 0;
    for (const Stroke& stroke : strokes) {
        for (int i = 1; i < stroke.size(); ++i) {
            total += QLineF(stroke[i - 1], stroke[i]).length();
        }
    }
    double left = total * std::clamp(progress, 0.0, 1.0);
    QVector<Stroke> drawn;
    for (const Stroke& stroke : strokes) {
        if (left <= 0) {
            break;
        }
        Stroke part{stroke.first()};
        for (int i = 1; i < stroke.size() && left > 0; ++i) {
            const QLineF segment(stroke[i - 1], stroke[i]);
            if (segment.length() <= left) {
                part.append(stroke[i]);
                left -= segment.length();
            } else {
                part.append(segment.pointAt(left / segment.length()));
                left = 0;
            }
        }
        drawn.append(part);
    }
    return drawn;
}

} // namespace

void Compositor::paint(QPainter& painter, const QRectF& canvas, const QImage& frame, const QVector<Clip>& callouts,
                       std::int64_t positionUs, const QColor& background) {
    painter.save();
    painter.fillRect(canvas, background);
    QRectF frameRect;
    if (!frame.isNull()) {
        frameRect = fit(frame.size(), canvas);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(frameRect, frame);
    }
    painter.setClipRect(canvas);
    for (const Clip& callout : callouts) {
        paintCallout(painter, canvas, frame, frameRect, callout, positionUs);
    }
    painter.restore();
}

QImage Compositor::render(QSize canvasSize, const QImage& frame, const QVector<Clip>& callouts, std::int64_t positionUs,
                          const QColor& background) {
    QImage image(canvasSize, QImage::Format_RGBA8888);
    QPainter painter(&image);
    paint(painter, QRectF(QPointF(0, 0), QSizeF(canvasSize)), frame, callouts, positionUs, background);
    return image;
}

QRectF Compositor::fit(QSizeF frameSize, const QRectF& canvas) {
    const QSizeF fitted = frameSize.scaled(canvas.size(), Qt::KeepAspectRatio);
    return {QPointF(canvas.center().x() - fitted.width() / 2, canvas.center().y() - fitted.height() / 2), fitted};
}

QRectF Compositor::calloutRect(const CalloutStyle& style, const QRectF& canvas) {
    return {canvas.left() + style.rect.x() * canvas.width(), canvas.top() + style.rect.y() * canvas.height(),
            style.rect.width() * canvas.width(), style.rect.height() * canvas.height()};
}

std::pair<QPointF, QPointF> Compositor::arrowEnds(const CalloutStyle& style, const QRectF& canvas) {
    const QRectF box = calloutRect(style, canvas);
    const QPointF tail(style.flipX ? box.right() : box.left(), style.flipY ? box.top() : box.bottom());
    const QPointF tip(style.flipX ? box.left() : box.right(), style.flipY ? box.bottom() : box.top());
    return {tail, tip};
}

QPointF Compositor::tailPoint(const CalloutStyle& style, const QRectF& canvas) {
    const QRectF box = calloutRect(style, canvas);
    return box.topLeft() + QPointF(style.tail.x() * box.width(), style.tail.y() * box.height());
}

void Compositor::paintCallout(QPainter& painter, const QRectF& canvas, const QImage& frame, const QRectF& frameRect,
                              const Clip& callout, std::int64_t positionUs) {
    const double opacity = Callouts::opacityAt(callout, positionUs);
    if (opacity <= 0.0) {
        return;
    }
    const CalloutStyle& style = callout.callout;
    const QRectF box = calloutRect(style, canvas);
    const double unit = std::min(canvas.width(), canvas.height());
    const QLineF vertical(box.topLeft(), box.bottomLeft());
    painter.save();
    painter.setOpacity(opacity);
    painter.setRenderHint(QPainter::Antialiasing);

    switch (style.shape) {
    case CalloutShape::Text: {
        // Text alone; a box only when it was given a fill or an outline.
        if (style.fillColor.alpha() > 0 || (style.borderWidth > 0 && style.borderColor.alpha() > 0)) {
            QPainterPath path;
            const double corner = box.height() * kCornerShare / 2;
            path.addRoundedRect(box, corner, corner);
            paintShape(painter, path, style, unit, vertical);
        }
        paintText(painter, box, canvas, callout);
        break;
    }
    case CalloutShape::Rectangle: {
        QPainterPath path;
        const double corner = std::min(box.width(), box.height()) * kCornerShare / 2;
        path.addRoundedRect(box, corner, corner);
        paintShape(painter, path, style, unit, vertical);
        paintText(painter, box, canvas, callout);
        break;
    }
    case CalloutShape::Ellipse: {
        QPainterPath path;
        path.addEllipse(box);
        paintShape(painter, path, style, unit, vertical);
        // The text stays inside the ellipse's inscribed rectangle.
        const double inset = (1.0 - std::numbers::sqrt2 / 2) / 2;
        paintText(painter, box.adjusted(box.width() * inset, box.height() * inset, -box.width() * inset, -box.height() * inset),
                  canvas, callout);
        break;
    }
    case CalloutShape::SpeechBubble:
        paintShape(painter, speechBubble(box, tailPoint(style, canvas)), style, unit, vertical);
        paintText(painter, box, canvas, callout);
        break;
    case CalloutShape::ThoughtBubble:
        paintShape(painter, thoughtBubble(box, tailPoint(style, canvas)), style, unit, vertical);
        paintText(painter, box.adjusted(box.width() * 0.12, box.height() * 0.15, -box.width() * 0.12, -box.height() * 0.15),
                  canvas, callout);
        break;
    case CalloutShape::Arrow:
        paintArrow(painter, canvas, style, unit);
        break;
    case CalloutShape::SketchArrow:
    case CalloutShape::SketchCircle:
    case CalloutShape::SketchRectangle:
        paintSketch(painter, canvas, callout, unit, Callouts::drawProgress(callout, positionUs));
        break;
    case CalloutShape::Highlight:
        painter.setPen(Qt::NoPen);
        painter.setBrush(style.fillColor);
        painter.drawRect(box);
        break;
    case CalloutShape::Spotlight: {
        // Everything but the spot gets darker.
        QPainterPath shade;
        shade.addRect(canvas);
        QPainterPath spot;
        spot.addEllipse(box);
        painter.fillPath(shade.subtracted(spot), QColor(0, 0, 0, static_cast<int>(kMaxSpotlightDarkness * style.strength)));
        break;
    }
    case CalloutShape::Blur:
        paintBlur(painter, box, frame, frameRect, style.strength);
        break;
    case CalloutShape::Keystroke:
        paintKeys(painter, box, canvas, callout, unit);
        break;
    }
    painter.restore();
}

void Compositor::paintShadow(QPainter& painter, const QPainterPath& path, double unit) {
    const QPainterPath shadow = path.translated(unit * kShadowOffsetX, unit * kShadowOffsetY);
    painter.save();
    // Layers of widening, faint outlines make a soft edge without an image blur.
    for (int layer = 3; layer >= 1; --layer) {
        painter.setPen(QPen(QColor(0, 0, 0, 30), layer * unit * 0.005, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(QColor(0, 0, 0, 30));
        painter.drawPath(shadow);
    }
    painter.restore();
}

void Compositor::paintShape(QPainter& painter, const QPainterPath& path, const CalloutStyle& style, double unit,
                            const QLineF& gradientAxis) {
    if (style.shadow) {
        paintShadow(painter, path, unit);
    }
    const QColor& fill = style.fillColor;
    QBrush brush(fill);
    if (style.gradient && fill.alpha() > 0) {
        QLinearGradient gradient(gradientAxis.p1(), gradientAxis.p2());
        gradient.setColorAt(0, fill.lighter(125));
        gradient.setColorAt(0.55, fill);
        gradient.setColorAt(1, fill.darker(120));
        brush = gradient;
    }
    const bool border = style.borderWidth > 0 && style.borderColor.alpha() > 0;
    painter.setPen(border ? QPen(style.borderColor, std::max(1.0, style.borderWidth * unit), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)
                          : QPen(Qt::NoPen));
    painter.setBrush(brush);
    painter.drawPath(path);
    if (style.gradient && fill.alpha() > 0) {
        // The gloss: a light sheen over the upper half.
        painter.save();
        painter.setClipPath(path, Qt::IntersectClip);
        QLinearGradient gloss(gradientAxis.p1(), gradientAxis.pointAt(0.5));
        gloss.setColorAt(0, QColor(255, 255, 255, 80 * fill.alpha() / 255));
        gloss.setColorAt(1, QColor(255, 255, 255, 0));
        painter.fillRect(path.boundingRect(), gloss);
        painter.restore();
    }
}

void Compositor::paintText(QPainter& painter, const QRectF& box, const QRectF& canvas, const Clip& callout) {
    if (callout.text.isEmpty()) {
        return;
    }
    const CalloutStyle& style = callout.callout;
    QFont font(style.fontFamily);
    font.setPixelSize(std::max(1, static_cast<int>(std::lround(style.fontSize * canvas.height()))));
    font.setBold(style.bold);
    font.setItalic(style.italic);
    painter.setFont(font);
    const double padding = font.pixelSize() * kTextPadding;
    const QRectF area = box.adjusted(padding, padding / 2, -padding, -padding / 2);
    constexpr int kFlags = Qt::AlignCenter | Qt::TextWordWrap;
    // Text with no box under it gets a shadow so it reads over any picture.
    if (style.shadow && style.fillColor.alpha() < 40) {
        const double offset = std::max(1.0, font.pixelSize() * 0.06);
        painter.setPen(QColor(0, 0, 0, 170));
        painter.drawText(area.translated(offset, offset), kFlags, callout.text);
    }
    painter.setPen(style.textColor);
    painter.drawText(area, kFlags, callout.text);
}

void Compositor::paintArrow(QPainter& painter, const QRectF& canvas, const CalloutStyle& style, double unit) {
    const auto [tail, tip] = arrowEnds(style, canvas);
    const double length = QLineF(tail, tip).length();
    if (length < 2) {
        return;
    }
    // A block arrow: a shaft widening towards a broad head, drawn along the x axis and turned into place.
    const double thick = std::max(2.0, style.borderWidth * unit);
    const double headLength = std::min(length * 0.5, thick * 2.4);
    const double headHalf = thick * 1.2;
    const double shaftEnd = length - headLength;
    QPainterPath local;
    local.moveTo(0, -thick * 0.3);
    local.lineTo(shaftEnd, -thick * 0.5);
    local.lineTo(shaftEnd, -headHalf);
    local.lineTo(length, 0);
    local.lineTo(shaftEnd, headHalf);
    local.lineTo(shaftEnd, thick * 0.5);
    local.lineTo(0, thick * 0.3);
    local.closeSubpath();
    QPainterPath end;
    end.addEllipse(QPointF(0, 0), thick * 0.3, thick * 0.3);
    QTransform place;
    place.translate(tail.x(), tail.y());
    place.rotateRadians(std::atan2(tip.y() - tail.y(), tip.x() - tail.x()));
    const QPainterPath path = place.map(local.united(end));
    // Light falls on the upper side of the arrow whichever way it points.
    QLineF axis(place.map(QPointF(0, -headHalf)), place.map(QPointF(0, headHalf)));
    if (axis.p1().y() > axis.p2().y()) {
        axis = QLineF(axis.p2(), axis.p1());
    }
    CalloutStyle outlined = style;
    outlined.borderWidth = style.borderColor.alpha() > 0 ? thick * 0.11 / unit : 0.0;
    paintShape(painter, path, outlined, unit, axis);
}

void Compositor::paintSketch(QPainter& painter, const QRectF& canvas, const Clip& callout, double unit, double progress) {
    const CalloutStyle& style = callout.callout;
    const auto [tail, tip] = arrowEnds(style, canvas);
    const QVector<Stroke> strokes = drawnPart(sketchStrokes(style.shape, calloutRect(style, canvas), tail, tip), progress);
    const double width = std::max(1.5, style.borderWidth * unit);
    const auto draw = [&](const QColor& color, QPointF offset) {
        painter.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        for (const Stroke& stroke : strokes) {
            if (stroke.size() > 1) {
                QPainterPath path(stroke.first() + offset);
                for (int i = 1; i < stroke.size(); ++i) {
                    path.lineTo(stroke[i] + offset);
                }
                painter.drawPath(path);
            }
        }
    };
    if (style.shadow) {
        draw(QColor(0, 0, 0, 90), QPointF(unit * kShadowOffsetX * 0.6, unit * kShadowOffsetY * 0.6));
    }
    draw(style.fillColor, {});
}

void Compositor::paintKeys(QPainter& painter, const QRectF& box, const QRectF& canvas, const Clip& callout, double unit) {
    const CalloutStyle& style = callout.callout;
    QStringList keys;
    for (const QString& key : callout.text.split(QLatin1Char('+'), Qt::SkipEmptyParts)) {
        if (!key.trimmed().isEmpty()) {
            keys.append(key.trimmed());
        }
    }
    if (keys.isEmpty()) {
        return;
    }
    QFont font(style.fontFamily);
    font.setBold(true);
    font.setItalic(style.italic);
    double pixels = std::max(1.0, style.fontSize * canvas.height());
    // Measure at the chosen size, then shrink everything to fit the callout's box.
    const auto layout = [&](double size, QVector<double>* widths) {
        font.setPixelSize(std::max(1, static_cast<int>(std::lround(size))));
        const QFontMetricsF metrics(font);
        const double keyHeight = size * 1.9;
        double total = 0;
        for (const QString& key : keys) {
            const double width = std::max(metrics.horizontalAdvance(key) + size * 1.1, keyHeight * 1.05);
            if (widths != nullptr) {
                widths->append(width);
            }
            total += width;
        }
        return std::pair{total + size * 1.2 * (keys.size() - 1), keyHeight};
    };
    auto [total, keyHeight] = layout(pixels, nullptr);
    const double scale = std::min({1.0, box.width() / total, box.height() / keyHeight});
    pixels *= scale;
    QVector<double> widths;
    std::tie(total, keyHeight) = layout(pixels, &widths);

    double x = box.center().x() - total / 2;
    const double top = box.center().y() - keyHeight / 2;
    const double gap = pixels * 1.2;
    for (int index = 0; index < keys.size(); ++index) {
        const QRectF key(x, top, widths[index], keyHeight);
        QPainterPath cap;
        cap.addRoundedRect(key, keyHeight * 0.16, keyHeight * 0.16);
        paintShape(painter, cap, style, unit, QLineF(key.topLeft(), key.bottomLeft()));
        // The key's face, a little lighter, with the lower lip showing below it.
        const QRectF face = key.adjusted(keyHeight * 0.08, keyHeight * 0.06, -keyHeight * 0.08, -keyHeight * 0.2);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(255, 255, 255, 70 * style.fillColor.alpha() / 255));
        painter.drawRoundedRect(face, keyHeight * 0.12, keyHeight * 0.12);
        painter.setFont(font);
        painter.setPen(style.textColor);
        painter.drawText(face, Qt::AlignCenter, keys[index]);
        x += widths[index];
        if (index + 1 < keys.size()) {
            const QRectF plus(x, top, gap, keyHeight * 0.86);
            painter.setPen(QColor(0, 0, 0, 150));
            painter.drawText(plus.translated(1.5, 1.5), Qt::AlignCenter, QStringLiteral("+"));
            painter.setPen(Qt::white);
            painter.drawText(plus, Qt::AlignCenter, QStringLiteral("+"));
            x += gap;
        }
    }
}

QPainterPath Compositor::speechBubble(const QRectF& box, QPointF tail) {
    QPainterPath body;
    const double corner = std::min(box.width(), box.height()) * kCornerShare;
    body.addRoundedRect(box, corner, corner);
    if (box.contains(tail)) {
        return body;
    }
    // A wedge from inside the bubble out to the tail point; the union leaves its tapering part outside.
    const QPointF centre = box.center();
    const QPointF towards = tail - centre;
    const QPointF across = unitVector(QPointF(-towards.y(), towards.x()));
    const double base = std::min(box.width(), box.height()) * 0.16;
    const QPointF root = centre + towards * 0.25;
    QPainterPath wedge;
    wedge.addPolygon(QPolygonF{root + across * base, tail, root - across * base});
    wedge.closeSubpath();
    return body.united(wedge).simplified();
}

QPainterPath Compositor::thoughtBubble(const QRectF& box, QPointF tail) {
    const QPointF centre = box.center();
    const double rx = box.width() / 2;
    const double ry = box.height() / 2;
    QPainterPath cloud;
    cloud.addEllipse(centre, rx * 0.86, ry * 0.8);
    // Puffs around the edge make the cloud.
    constexpr int kPuffs = 9;
    for (int puff = 0; puff < kPuffs; ++puff) {
        const double angle = 2 * std::numbers::pi * puff / kPuffs + 0.3;
        const double size = 1.0 + 0.12 * std::sin(puff * 2.3);
        QPainterPath bump;
        bump.addEllipse(centre + QPointF(std::cos(angle) * rx * 0.72, std::sin(angle) * ry * 0.66), rx * 0.33 * size,
                        ry * 0.4 * size);
        cloud = cloud.united(bump);
    }
    cloud = cloud.simplified();
    // Thought dots shrink towards the tail point.
    const QPointF towards = tail - centre;
    const double reach = std::hypot(towards.x() / rx, towards.y() / ry);
    if (reach > 1.0) {
        const QPointF edge = centre + towards / reach;
        const double dot = std::min(box.width(), box.height()) * 0.1;
        const double steps[3] = {0.3, 0.62, 0.9};
        for (int index = 0; index < 3; ++index) {
            const QPointF at = edge + (tail - edge) * steps[index];
            cloud.addEllipse(at, dot * (1.0 - 0.28 * index), dot * (1.0 - 0.28 * index) * 0.85);
        }
    }
    return cloud;
}

void Compositor::paintBlur(QPainter& painter, const QRectF& box, const QImage& frame, const QRectF& frameRect,
                           double strength) {
    const QRectF area = box.intersected(frameRect);
    if (frame.isNull() || area.isEmpty()) {
        return;
    }
    // The part of the frame under the callout, in the frame's own pixels.
    const double scale = frame.width() / frameRect.width();
    const QRect source = QRectF((area.left() - frameRect.left()) * scale, (area.top() - frameRect.top()) * scale,
                                area.width() * scale, area.height() * scale)
                             .toAlignedRect()
                             .intersected(frame.rect());
    if (source.isEmpty()) {
        return;
    }
    const double factor = 2.0 + std::clamp(strength, 0.0, 1.0) * (kMaxBlurFactor - 2.0);
    QImage piece = frame.copy(source);
    // Shrinking and growing back twice with smooth scaling blurs without the blocks of a single pass.
    for (int pass = 0; pass < 2; ++pass) {
        const QSize small(std::max(1, static_cast<int>(piece.width() / factor)), std::max(1, static_cast<int>(piece.height() / factor)));
        piece = piece.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                    .scaled(source.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(area, piece);
}

QImage Compositor::fillFrame(const QImage& canvas, QSize output, const QImage& backdrop) {
    if (canvas.size() == output || canvas.isNull() || output.isEmpty()) {
        return canvas.size() == output ? canvas : QImage();
    }
    QImage frame(output, canvas.format());
    QPainter painter(&frame);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    // Behind: the canvas scaled to cover the whole frame, blurred and dimmed so the real picture stands out.
    // Callouts are left out of it: a blown-up, blurred bubble behind the picture only looks like a smudge.
    const QImage& source = backdrop.isNull() ? canvas : backdrop;
    const QSizeF covering = QSizeF(source.size()).scaled(QSizeF(output), Qt::KeepAspectRatioByExpanding);
    const QRectF cover((output.width() - covering.width()) / 2, (output.height() - covering.height()) / 2,
                       covering.width(), covering.height());
    // Shrunk to a few dozen pixels and stretched back over the frame: the smooth stretch is the blur, and it costs a
    // fraction of blurring at full size (this runs for every frame of a Short).
    const QSize small(std::max(1, static_cast<int>(source.width() / kFillBlurFactor)),
                      std::max(1, static_cast<int>(source.height() / kFillBlurFactor)));
    const QImage background = source.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    painter.drawImage(cover, background);
    painter.fillRect(frame.rect(), QColor(0, 0, 0, kFillDimming));

    // In front: the whole canvas, fitted and centred.
    painter.drawImage(fit(canvas.size(), QRectF(QPointF(0, 0), QSizeF(output))), canvas);
    return frame;
}

} // namespace clipforge
