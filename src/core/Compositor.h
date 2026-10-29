#pragma once

#include "core/TimelineModels.h"

#include <QImage>
#include <QRectF>
#include <QSize>

class QPainter;

namespace clipforge {

// Draws one frame of the canvas: the video frame fitted and centred on black, callouts on top. The preview
// and Produce both draw with this, so what is produced is what was previewed.
class Compositor final {
public:
    // canvas is where the canvas lands on the painter's device; canvasSize its size in canvas pixels, which
    // callout text is measured against so it keeps its proportions at any scale.
    static void paint(QPainter& painter, const QRectF& canvas, QSize canvasSize, const QImage& frame,
                      const QVector<Clip>& callouts);
    static QImage render(QSize canvasSize, const QImage& frame, const QVector<Clip>& callouts);
    // Where a frame of frameSize is drawn on canvas (fitted, centred).
    static QRectF fit(QSizeF frameSize, const QRectF& canvas);

private:
    static void paintCallout(QPainter& painter, const QRectF& canvas, double scale, const QString& text);
};

} // namespace clipforge
