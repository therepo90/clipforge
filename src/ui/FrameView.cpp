#include "ui/FrameView.h"

#include "core/Compositor.h"

#include <QPainter>

namespace clipforge {

namespace {

const QColor kBackground(0x18, 0x18, 0x1a);

} // namespace

FrameView::FrameView(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMinimumSize(320, 180);
}

void FrameView::setFrame(const QImage& frame) {
    m_frame = frame;
    update();
}

void FrameView::clear() {
    m_frame = QImage();
    update();
}

void FrameView::setCanvas(QSize canvasSize, const QVector<Clip>& callouts) {
    const bool resized = canvasSize != m_canvasSize;
    m_canvasSize = canvasSize;
    m_callouts = callouts;
    update();
    if (resized) {
        emit this->resized();
    }
}

QSize FrameView::pixelSize() const { return (canvasRect().size() * devicePixelRatioF()).toSize(); }

QRectF FrameView::canvasRect() const {
    // Before the first video sets the editing dimensions, the whole widget is the canvas.
    if (m_canvasSize.isEmpty()) {
        return rect();
    }
    return Compositor::fit(m_canvasSize, rect());
}

void FrameView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), m_canvasSize.isEmpty() ? QColor(Qt::black) : kBackground);
    Compositor::paint(painter, canvasRect(), m_canvasSize, m_frame, m_callouts);
}

void FrameView::resizeEvent(QResizeEvent*) { emit resized(); }

} // namespace clipforge
