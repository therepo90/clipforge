#pragma once

#include <QImage>
#include <QWidget>

namespace clipforge {

// The preview canvas: black, with the current frame fitted and centred.
class FrameView final : public QWidget {
    Q_OBJECT

public:
    explicit FrameView(QWidget* parent = nullptr);

    void setFrame(const QImage& frame);
    void clear();
    bool hasFrame() const { return !m_frame.isNull(); }
    const QImage& frame() const { return m_frame; }
    // Size in device pixels, so decoded frames match the screen on high-DPI displays.
    QSize pixelSize() const;

signals:
    void resized();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    QImage m_frame;
};

} // namespace clipforge
