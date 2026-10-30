#include "ui/FrameView.h"

#include "core/Callouts.h"
#include "core/Compositor.h"
#include "ui/Theme.h"

#include <QMouseEvent>
#include <QPainter>

#include <algorithm>
#include <cmath>

namespace clipforge {

namespace {

const QColor kBackground(0x18, 0x19, 0x1c);
constexpr double kHandleSize = 9.0;
constexpr double kArrowGrabPx = 8.0;
// The smallest callout, as a share of the canvas.
constexpr double kMinSize = 0.01;
// Handle numbers 0..7 are the resize handles; this one is a bubble's tail.
constexpr int kTailHandle = 8;

// Which edges a handle moves (clockwise from the top-left corner).
struct HandleEdges {
    bool left, top, right, bottom;
};
constexpr HandleEdges kHandleEdges[8] = {
    {true, true, false, false},  {false, true, false, false}, {false, true, true, false}, {false, false, true, false},
    {false, false, true, true},  {false, false, false, true}, {true, false, false, true}, {true, false, false, false},
};
const Qt::CursorShape kHandleCursors[8] = {Qt::SizeFDiagCursor, Qt::SizeVerCursor, Qt::SizeBDiagCursor, Qt::SizeHorCursor,
                                           Qt::SizeFDiagCursor, Qt::SizeVerCursor, Qt::SizeBDiagCursor, Qt::SizeHorCursor};

double distanceToSegment(QPointF p, QPointF a, QPointF b) {
    const QPointF ab = b - a;
    const double length = QPointF::dotProduct(ab, ab);
    const double t = length > 0 ? std::clamp(QPointF::dotProduct(p - a, ab) / length, 0.0, 1.0) : 0.0;
    const QPointF closest = a + ab * t;
    return std::hypot(p.x() - closest.x(), p.y() - closest.y());
}

} // namespace

FrameView::FrameView(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMinimumSize(320, 180);
    setMouseTracking(true);
}

void FrameView::setFrame(const QImage& frame) {
    m_frame = frame;
    update();
}

void FrameView::clear() {
    m_frame = QImage();
    update();
}

void FrameView::setCanvas(QSize canvasSize, const QVector<Clip>& callouts, std::int64_t positionUs, const QColor& background) {
    const bool resized = canvasSize != m_canvasSize;
    m_canvasSize = canvasSize;
    m_background = background;
    m_callouts = callouts;
    m_positionUs = positionUs;
    update();
    if (resized) {
        emit this->resized();
    }
}

void FrameView::setSelectedCallout(ClipId id) {
    m_selected = id;
    update();
}

void FrameView::setEditable(bool editable) {
    m_editable = editable;
    update();
}

QSize FrameView::pixelSize() const { return (canvasRect().size() * devicePixelRatioF()).toSize(); }

QPoint FrameView::canvasPoint(QPointF fraction) const {
    const QRectF canvas = canvasRect();
    return QPointF(canvas.left() + fraction.x() * canvas.width(), canvas.top() + fraction.y() * canvas.height()).toPoint();
}

QRectF FrameView::canvasRect() const {
    // Before the first video sets the editing dimensions, the whole widget is the canvas.
    if (m_canvasSize.isEmpty()) {
        return rect();
    }
    return Compositor::fit(m_canvasSize, rect());
}

QVector<Clip> FrameView::shownCallouts() const {
    QVector<Clip> callouts = m_callouts;
    if (m_preview) {
        for (Clip& c : callouts) {
            if (c.id == m_selected) {
                c.callout = *m_preview;
            }
        }
    }
    return callouts;
}

const Clip* FrameView::callout(ClipId id) const {
    const auto found = std::find_if(m_callouts.begin(), m_callouts.end(), [id](const Clip& c) { return c.id == id; });
    return found == m_callouts.end() ? nullptr : &*found;
}

void FrameView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), m_canvasSize.isEmpty() ? QColor(Qt::black) : kBackground);
    const QRectF canvas = canvasRect();
    const QVector<Clip> callouts = shownCallouts();
    Compositor::paint(painter, canvas, m_frame, callouts, m_positionUs, m_background);

    // The selected callout: a dashed frame and its handles.
    const auto selected = std::find_if(callouts.begin(), callouts.end(), [this](const Clip& c) { return c.id == m_selected; });
    if (!m_editable || selected == callouts.end()) {
        return;
    }
    const QRectF box = Compositor::calloutRect(selected->callout, canvas);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(Colors::selection, 1.2, Qt::DashLine));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(box);
    painter.setPen(QPen(Colors::shadow, 1));
    painter.setBrush(Colors::selection);
    for (const QRectF& handle : handles(box)) {
        painter.drawRect(handle);
    }
    // A bubble's tail end: a round handle.
    if (Callouts::hasTail(selected->callout.shape)) {
        painter.setBrush(QColor(0xff, 0xd4, 0x2a));
        painter.drawEllipse(Compositor::tailPoint(selected->callout, canvas), kHandleSize * 0.7, kHandleSize * 0.7);
    }
}

void FrameView::resizeEvent(QResizeEvent*) { emit resized(); }

QVector<QRectF> FrameView::handles(const QRectF& box) const {
    const QPointF points[8] = {box.topLeft(),     QPointF(box.center().x(), box.top()),    box.topRight(),
                               QPointF(box.right(), box.center().y()), box.bottomRight(), QPointF(box.center().x(), box.bottom()),
                               box.bottomLeft(),  QPointF(box.left(), box.center().y())};
    QVector<QRectF> result;
    for (const QPointF& point : points) {
        result.append(QRectF(point.x() - kHandleSize / 2, point.y() - kHandleSize / 2, kHandleSize, kHandleSize));
    }
    return result;
}

int FrameView::handleAt(QPointF position) const {
    const Clip* selected = callout(m_selected);
    if (selected == nullptr) {
        return -1;
    }
    if (Callouts::hasTail(selected->callout.shape)) {
        const QPointF tail = Compositor::tailPoint(selected->callout, canvasRect());
        if (std::hypot(position.x() - tail.x(), position.y() - tail.y()) <= kHandleSize) {
            return kTailHandle;
        }
    }
    const QVector<QRectF> boxes = handles(Compositor::calloutRect(selected->callout, canvasRect()));
    for (int index = 0; index < boxes.size(); ++index) {
        if (boxes.at(index).adjusted(-3, -3, 3, 3).contains(position)) {
            return index;
        }
    }
    return -1;
}

ClipId FrameView::calloutAt(QPointF position) const {
    const QRectF canvas = canvasRect();
    // The last drawn is on top.
    for (auto it = m_callouts.rbegin(); it != m_callouts.rend(); ++it) {
        if (Callouts::isLine(it->callout.shape)) {
            const auto [tail, tip] = Compositor::arrowEnds(it->callout, canvas);
            if (distanceToSegment(position, tail, tip) <= kArrowGrabPx) {
                return it->id;
            }
        } else if (Compositor::calloutRect(it->callout, canvas).contains(position)) {
            return it->id;
        }
    }
    return 0;
}

CalloutStyle FrameView::dragged(QPointF position) const {
    const QRectF canvas = canvasRect();
    const QPointF delta((position.x() - m_pressPosition.x()) / canvas.width(), (position.y() - m_pressPosition.y()) / canvas.height());
    CalloutStyle style = m_pressStyle;
    if (*m_drag < 0) {
        style.rect.translate(delta);
        return style;
    }
    if (*m_drag == kTailHandle) {
        // The tail is kept in units of the callout's own size, so it follows moves and resizes.
        const QRectF box = Compositor::calloutRect(style, canvas);
        style.tail = QPointF((position.x() - box.left()) / std::max(box.width(), 1.0), (position.y() - box.top()) / std::max(box.height(), 1.0));
        return style;
    }
    const HandleEdges edges = kHandleEdges[*m_drag];
    double left = style.rect.left() + (edges.left ? delta.x() : 0);
    double right = style.rect.right() + (edges.right ? delta.x() : 0);
    double top = style.rect.top() + (edges.top ? delta.y() : 0);
    double bottom = style.rect.bottom() + (edges.bottom ? delta.y() : 0);
    // Dragging an edge past the opposite one turns the callout over; an arrow then points the other way.
    if (right < left) {
        std::swap(left, right);
        style.flipX = !style.flipX;
    }
    if (bottom < top) {
        std::swap(top, bottom);
        style.flipY = !style.flipY;
    }
    style.rect = QRectF(QPointF(left, top), QPointF(std::max(right, left + kMinSize), std::max(bottom, top + kMinSize)));
    return style;
}

void FrameView::mousePressEvent(QMouseEvent* event) {
    if (!m_editable || event->button() != Qt::LeftButton) {
        return;
    }
    const QPointF position = event->position();
    int handle = handleAt(position);
    ClipId id = handle >= 0 ? m_selected : calloutAt(position);
    if (id == 0) {
        return;
    }
    if (id != m_selected) {
        m_selected = id;
        handle = -1;
        emit calloutClicked(id);
    }
    const Clip* picked = callout(id);
    if (picked == nullptr) {
        return;
    }
    m_drag = handle;
    m_pressPosition = position;
    m_pressStyle = picked->callout;
    update();
}

void FrameView::mouseMoveEvent(QMouseEvent* event) {
    const QPointF position = event->position();
    if (!m_drag) {
        if (!m_editable) {
            unsetCursor();
            return;
        }
        const int handle = handleAt(position);
        if (handle == kTailHandle) {
            setCursor(Qt::CrossCursor);
        } else if (handle >= 0) {
            setCursor(kHandleCursors[handle]);
        } else {
            setCursor(calloutAt(position) != 0 ? Qt::SizeAllCursor : Qt::ArrowCursor);
        }
        return;
    }
    m_preview = dragged(position);
    update();
}

void FrameView::mouseReleaseEvent(QMouseEvent* event) {
    if (!m_drag || event->button() != Qt::LeftButton) {
        return;
    }
    const CalloutStyle result = dragged(event->position());
    const bool moved = (event->position() - m_pressPosition).manhattanLength() >= 2;
    m_drag.reset();
    m_preview.reset();
    if (moved) {
        emit calloutChanged(m_selected, result);
    }
    update();
}

} // namespace clipforge
