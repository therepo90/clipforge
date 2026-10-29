#pragma once

#include <QWidget>

#include <cstdint>

class QAction;
class QLabel;
class QSlider;
class QToolButton;

namespace clipforge {

class FrameView;

// Canvas with the scrubber, the transport buttons and the time display under it.
class PreviewPanel final : public QWidget {
    Q_OBJECT

public:
    explicit PreviewPanel(QWidget* parent = nullptr);

    FrameView* canvas() const { return m_canvas; }
    // The transport buttons trigger the window's Play menu actions.
    void setTransportActions(QAction* previousClip, QAction* stepBackward, QAction* playPause, QAction* stepForward,
                             QAction* nextClip);
    void setPosition(std::int64_t positionUs);
    void setDuration(std::int64_t durationUs);

signals:
    void seekRequested(std::int64_t positionUs);

private:
    void updateTimeLabel();

    FrameView* m_canvas = nullptr;
    QSlider* m_seekBar = nullptr;
    QLabel* m_timeLabel = nullptr;
    QList<QToolButton*> m_transportButtons;
    std::int64_t m_positionUs = 0;
    std::int64_t m_durationUs = 0;
};

} // namespace clipforge
