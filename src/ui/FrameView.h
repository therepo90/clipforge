#pragma once

#include "core/TimelineModels.h"

#include <QImage>
#include <QWidget>

#include <optional>

namespace clipforge {

// The preview canvas: the project's canvas fitted into the widget, with the current frame and callouts drawn by the
// Compositor (the same drawing Produce uses). Callouts can be picked, moved and resized on it.
class FrameView final : public QWidget {
    Q_OBJECT

public:
    explicit FrameView(QWidget* parent = nullptr);

    void setFrame(const QImage& frame);
    void clear();
    void setCanvas(QSize canvasSize, const QVector<Clip>& callouts, std::int64_t positionUs, const QColor& background = Qt::black);
    // The callout shown with handles (0 for none); editing is off while a Clip Bin clip is previewed.
    void setSelectedCallout(ClipId id);
    void setEditable(bool editable);
    bool hasFrame() const { return !m_frame.isNull(); }
    const QImage& frame() const { return m_frame; }
    // Size of the canvas on screen in device pixels, so decoded frames match the screen on high-DPI displays.
    QSize pixelSize() const;
    // Widget coordinates of a point given in canvas fractions (tests aim with this).
    QPoint canvasPoint(QPointF fraction) const;

signals:
    void resized();
    void calloutClicked(ClipId id);
    // A move or resize on the canvas finished; one undo step.
    void calloutChanged(ClipId id, const CalloutStyle& style);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    QRectF canvasRect() const;
    QVector<Clip> shownCallouts() const;
    const Clip* callout(ClipId id) const;
    ClipId calloutAt(QPointF position) const;
    // The eight resize handles of a rectangle: corners and edge middles, clockwise from top-left.
    QVector<QRectF> handles(const QRectF& box) const;
    int handleAt(QPointF position) const;
    CalloutStyle dragged(QPointF position) const;

    QImage m_frame;
    QSize m_canvasSize;
    QColor m_background{Qt::black};
    QVector<Clip> m_callouts;
    std::int64_t m_positionUs = 0;
    ClipId m_selected = 0;
    bool m_editable = true;

    // -1 = moving the callout, 0..7 = dragging that handle; nullopt = no drag.
    std::optional<int> m_drag;
    QPointF m_pressPosition;
    CalloutStyle m_pressStyle;
    std::optional<CalloutStyle> m_preview;
};

} // namespace clipforge
