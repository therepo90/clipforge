#include "ui/FrameView.h"

#include <QPainter>

namespace clipforge {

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

QSize FrameView::pixelSize() const { return size() * devicePixelRatioF(); }

void FrameView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), Qt::black);
    if (m_frame.isNull()) {
        return;
    }
    const QSizeF fitted = QSizeF(m_frame.size()).scaled(QSizeF(size()), Qt::KeepAspectRatio);
    const QRectF target(QPointF((width() - fitted.width()) / 2, (height() - fitted.height()) / 2), fitted);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(target, m_frame);
}

void FrameView::resizeEvent(QResizeEvent*) { emit resized(); }

} // namespace clipforge
