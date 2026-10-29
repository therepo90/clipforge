#pragma once

#include "core/TimelineModels.h"

#include <QImage>
#include <QRectF>
#include <QSize>

class QPainter;

namespace clipforge {

// Draws one frame of the canvas: the video frame fitted and centred on black, callouts on top (shapes, text,
// highlight, spotlight, blur). The preview and Produce both draw with this, so what is produced is what was
// previewed.
class Compositor final {
public:
    // canvas is where the canvas lands on the painter's device; positionUs is the time shown (for fades).
    static void paint(QPainter& painter, const QRectF& canvas, const QImage& frame, const QVector<Clip>& callouts,
                      std::int64_t positionUs);
    static QImage render(QSize canvasSize, const QImage& frame, const QVector<Clip>& callouts, std::int64_t positionUs);
    // Where a frame of frameSize is drawn on canvas (fitted, centred).
    static QRectF fit(QSizeF frameSize, const QRectF& canvas);
    // A callout's rectangle on the device, from its canvas fractions.
    static QRectF calloutRect(const CalloutStyle& style, const QRectF& canvas);
    // The arrow's tail and tip on the device.
    static std::pair<QPointF, QPointF> arrowEnds(const CalloutStyle& style, const QRectF& canvas);

private:
    static void paintCallout(QPainter& painter, const QRectF& canvas, const QImage& frame, const QRectF& frameRect,
                             const Clip& callout, double opacity);
    static void paintText(QPainter& painter, const QRectF& box, const QRectF& canvas, const Clip& callout);
    static void paintBlur(QPainter& painter, const QRectF& box, const QImage& frame, const QRectF& frameRect,
                          double strength);
};

} // namespace clipforge
