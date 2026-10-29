#include "core/Compositor.h"

#include "core/Callouts.h"

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace clipforge {

namespace {

// Text boxes get this much room around the text, as a share of the text height.
constexpr double kTextPadding = 0.35;
constexpr double kCornerShare = 0.12;
// Blur: the picture under the callout is shrunk by up to this factor and scaled back up, twice.
constexpr double kMaxBlurFactor = 40.0;
constexpr int kMaxSpotlightDarkness = 220;

} // namespace

void Compositor::paint(QPainter& painter, const QRectF& canvas, const QImage& frame, const QVector<Clip>& callouts,
                       std::int64_t positionUs) {
    painter.save();
    painter.fillRect(canvas, Qt::black);
    QRectF frameRect;
    if (!frame.isNull()) {
        frameRect = fit(frame.size(), canvas);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(frameRect, frame);
    }
    painter.setClipRect(canvas);
    for (const Clip& callout : callouts) {
        const double opacity = Callouts::opacityAt(callout, positionUs);
        if (opacity > 0.0) {
            paintCallout(painter, canvas, frame, frameRect, callout, opacity);
        }
    }
    painter.restore();
}

QImage Compositor::render(QSize canvasSize, const QImage& frame, const QVector<Clip>& callouts, std::int64_t positionUs) {
    QImage image(canvasSize, QImage::Format_RGBA8888);
    QPainter painter(&image);
    paint(painter, QRectF(QPointF(0, 0), QSizeF(canvasSize)), frame, callouts, positionUs);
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

void Compositor::paintCallout(QPainter& painter, const QRectF& canvas, const QImage& frame, const QRectF& frameRect,
                              const Clip& callout, double opacity) {
    const CalloutStyle& style = callout.callout;
    const QRectF box = calloutRect(style, canvas);
    const double unit = std::min(canvas.width(), canvas.height());
    painter.save();
    painter.setOpacity(opacity);
    painter.setRenderHint(QPainter::Antialiasing);
    const QPen border = style.borderWidth > 0 && style.borderColor.alpha() > 0
                            ? QPen(style.borderColor, style.borderWidth * unit, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)
                            : QPen(Qt::NoPen);

    switch (style.shape) {
    case CalloutShape::Text: {
        const double corner = box.height() * kCornerShare;
        painter.setPen(border);
        painter.setBrush(style.fillColor);
        painter.drawRoundedRect(box, corner, corner);
        paintText(painter, box, canvas, callout);
        break;
    }
    case CalloutShape::Rectangle: {
        const double corner = std::min(box.width(), box.height()) * kCornerShare;
        painter.setPen(border);
        painter.setBrush(style.fillColor);
        painter.drawRoundedRect(box, corner, corner);
        paintText(painter, box, canvas, callout);
        break;
    }
    case CalloutShape::Ellipse:
        painter.setPen(border);
        painter.setBrush(style.fillColor);
        painter.drawEllipse(box);
        paintText(painter, box, canvas, callout);
        break;
    case CalloutShape::Arrow: {
        const auto [tail, tip] = arrowEnds(style, canvas);
        const double width = std::max(1.0, style.borderWidth * unit);
        const double headLength = width * 4.0;
        const double angle = std::atan2(tip.y() - tail.y(), tip.x() - tail.x());
        const QPointF back = tip - QPointF(std::cos(angle), std::sin(angle)) * headLength;
        painter.setPen(QPen(style.fillColor, width, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(tail, back);
        QPainterPath head(tip);
        head.lineTo(back + QPointF(std::sin(angle), -std::cos(angle)) * headLength * 0.6);
        head.lineTo(back - QPointF(std::sin(angle), -std::cos(angle)) * headLength * 0.6);
        head.closeSubpath();
        painter.setPen(Qt::NoPen);
        painter.fillPath(head, style.fillColor);
        break;
    }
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
    }
    painter.restore();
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
    painter.setPen(style.textColor);
    const double padding = font.pixelSize() * kTextPadding;
    painter.drawText(box.adjusted(padding, padding / 2, -padding, -padding / 2), Qt::AlignCenter | Qt::TextWordWrap,
                     callout.text);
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

} // namespace clipforge
