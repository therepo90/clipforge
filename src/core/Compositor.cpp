#include "core/Compositor.h"

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>

namespace clipforge {

namespace {

// Callout look, in canvas pixels per 1000 px of the canvas's shorter side.
constexpr double kFontSizePer1000 = 64.0;
constexpr double kPaddingPer1000 = 28.0;
constexpr double kCornerPer1000 = 18.0;
// Text wraps at this share of the canvas width.
constexpr double kMaxTextWidth = 0.84;
const QColor kCalloutBackground(0, 0, 0, 170);

} // namespace

void Compositor::paint(QPainter& painter, const QRectF& canvas, QSize canvasSize, const QImage& frame,
                       const QVector<Clip>& callouts) {
    painter.save();
    painter.fillRect(canvas, Qt::black);
    if (!frame.isNull()) {
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(fit(frame.size(), canvas), frame);
    }
    const double scale = canvasSize.isEmpty() ? 1.0 : canvas.width() / canvasSize.width();
    const double shorterSide = canvasSize.isEmpty() ? std::min(canvas.width(), canvas.height())
                                                    : std::min(canvasSize.width(), canvasSize.height());
    for (const Clip& callout : callouts) {
        paintCallout(painter, canvas, scale * shorterSide / 1000.0, callout.text);
    }
    painter.restore();
}

QImage Compositor::render(QSize canvasSize, const QImage& frame, const QVector<Clip>& callouts) {
    QImage image(canvasSize, QImage::Format_RGBA8888);
    QPainter painter(&image);
    paint(painter, QRectF(QPointF(0, 0), QSizeF(canvasSize)), canvasSize, frame, callouts);
    return image;
}

QRectF Compositor::fit(QSizeF frameSize, const QRectF& canvas) {
    const QSizeF fitted = frameSize.scaled(canvas.size(), Qt::KeepAspectRatio);
    return {QPointF(canvas.center().x() - fitted.width() / 2, canvas.center().y() - fitted.height() / 2), fitted};
}

void Compositor::paintCallout(QPainter& painter, const QRectF& canvas, double unit, const QString& text) {
    if (text.isEmpty()) {
        return;
    }
    QFont font = painter.font();
    font.setBold(true);
    font.setPixelSize(std::max(1, qRound(kFontSizePer1000 * unit)));
    painter.setFont(font);

    const double padding = kPaddingPer1000 * unit;
    const QFontMetricsF metrics(font);
    const QRectF textBounds = metrics.boundingRect(QRectF(0, 0, canvas.width() * kMaxTextWidth, canvas.height()),
                                                   Qt::AlignCenter | Qt::TextWordWrap, text);
    // Centred on the canvas, like a new callout in the reference editor.
    QRectF box(0, 0, textBounds.width() + 2 * padding, textBounds.height() + 2 * padding);
    box.moveCenter(canvas.center());

    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(kCalloutBackground);
    painter.drawRoundedRect(box, kCornerPer1000 * unit, kCornerPer1000 * unit);
    painter.setPen(Qt::white);
    painter.drawText(box, Qt::AlignCenter | Qt::TextWordWrap, text);
}

} // namespace clipforge
