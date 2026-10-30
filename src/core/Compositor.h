#pragma once

#include "core/TimelineModels.h"

#include <QImage>
#include <QLineF>
#include <QPainterPath>
#include <QRectF>
#include <QSize>

class QPainter;

namespace clipforge {

// Draws one frame of the canvas: the video frame fitted and centred on the background colour, callouts on top (shapes with text,
// bubbles, arrows, sketch motion, keystrokes, highlight, spotlight, blur). The preview, the Callouts gallery and
// Produce all draw with this, so what is produced is what was previewed.
class Compositor final {
public:
    // canvas is where the canvas lands on the painter's device; positionUs is the time shown (fades, sketches).
    static void paint(QPainter& painter, const QRectF& canvas, const QImage& frame, const QVector<Clip>& callouts,
                      std::int64_t positionUs, const QColor& background = Qt::black);
    static QImage render(QSize canvasSize, const QImage& frame, const QVector<Clip>& callouts, std::int64_t positionUs,
                         const QColor& background = Qt::black);
    // Where a frame of frameSize is drawn on canvas (fitted, centred).
    static QRectF fit(QSizeF frameSize, const QRectF& canvas);
    // A callout's rectangle on the device, from its canvas fractions.
    static QRectF calloutRect(const CalloutStyle& style, const QRectF& canvas);
    // An arrow's tail and tip on the device.
    static std::pair<QPointF, QPointF> arrowEnds(const CalloutStyle& style, const QRectF& canvas);
    // Where a bubble's tail points on the device.
    static QPointF tailPoint(const CalloutStyle& style, const QRectF& canvas);
    // A rendered canvas placed in a production frame of another shape (a vertical Short from a 16:9 project): the
    // canvas fitted and centred over a blurred, dimmed copy of backdrop (the video without callouts; the canvas when
    // null) that covers the frame. The canvas itself when sizes match.
    static QImage fillFrame(const QImage& canvas, QSize output, const QImage& backdrop = {});

private:
    static void paintCallout(QPainter& painter, const QRectF& canvas, const QImage& frame, const QRectF& frameRect,
                             const Clip& callout, std::int64_t positionUs);
    // Fills a shape the reference editor's way: soft shadow, glossy gradient, outline.
    static void paintShape(QPainter& painter, const QPainterPath& path, const CalloutStyle& style, double unit,
                           const QLineF& gradientAxis);
    static void paintShadow(QPainter& painter, const QPainterPath& path, double unit);
    static void paintText(QPainter& painter, const QRectF& box, const QRectF& canvas, const Clip& callout);
    static void paintArrow(QPainter& painter, const QRectF& canvas, const CalloutStyle& style, double unit);
    static void paintSketch(QPainter& painter, const QRectF& canvas, const Clip& callout, double unit, double progress);
    static void paintKeys(QPainter& painter, const QRectF& box, const QRectF& canvas, const Clip& callout, double unit);
    static void paintBlur(QPainter& painter, const QRectF& box, const QImage& frame, const QRectF& frameRect,
                          double strength);
    static QPainterPath speechBubble(const QRectF& box, QPointF tail);
    static QPainterPath thoughtBubble(const QRectF& box, QPointF tail);
};

} // namespace clipforge
