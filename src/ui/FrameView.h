#pragma once

#include "core/TimelineModels.h"

#include <QImage>
#include <QWidget>

namespace clipforge {

// The preview canvas: the project's canvas fitted into the widget, with the current frame and callouts
// drawn by the Compositor (the same drawing Produce uses).
class FrameView final : public QWidget {
    Q_OBJECT

public:
    explicit FrameView(QWidget* parent = nullptr);

    void setFrame(const QImage& frame);
    void clear();
    void setCanvas(QSize canvasSize, const QVector<Clip>& callouts);
    bool hasFrame() const { return !m_frame.isNull(); }
    const QImage& frame() const { return m_frame; }
    // Size of the canvas on screen in device pixels, so decoded frames match the screen on high-DPI displays.
    QSize pixelSize() const;

signals:
    void resized();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    QRectF canvasRect() const;

    QImage m_frame;
    QSize m_canvasSize;
    QVector<Clip> m_callouts;
};

} // namespace clipforge
