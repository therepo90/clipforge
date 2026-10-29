#include "ui/PreviewPanel.h"

#include "core/Timecode.h"
#include "core/TimelineEditor.h"
#include "ui/FrameView.h"

#include <QAction>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>

namespace clipforge {

namespace {

// The seek bar works in milliseconds: QSlider is int-based and microseconds overflow it after ~35 minutes.
constexpr std::int64_t kMicrosecondsPerSliderStep = 1000;

} // namespace

PreviewPanel::PreviewPanel(QWidget* parent)
    : QWidget(parent), m_canvas(new FrameView(this)), m_seekBar(new QSlider(Qt::Horizontal, this)),
      m_timeLabel(new QLabel(this)) {
    m_seekBar->setRange(0, 0);
    m_seekBar->setFocusPolicy(Qt::NoFocus);

    auto* controls = new QHBoxLayout;
    controls->setContentsMargins(6, 0, 6, 4);
    controls->addStretch();
    for (int index = 0; index < 5; ++index) {
        auto* button = new QToolButton(this);
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        m_transportButtons.append(button);
        controls->addWidget(button);
    }
    controls->addStretch();
    controls->addWidget(m_timeLabel);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    layout->addWidget(m_canvas, 1);
    layout->addWidget(m_seekBar);
    layout->addLayout(controls);

    connect(m_seekBar, &QSlider::valueChanged, this,
            [this](int value) { emit seekRequested(value * kMicrosecondsPerSliderStep); });

    updateTimeLabel();
}

void PreviewPanel::setTransportActions(QAction* previousClip, QAction* stepBackward, QAction* playPause,
                                       QAction* stepForward, QAction* nextClip) {
    const QList<QAction*> actions{previousClip, stepBackward, playPause, stepForward, nextClip};
    for (int index = 0; index < actions.size(); ++index) {
        m_transportButtons[index]->setDefaultAction(actions[index]);
    }
}

void PreviewPanel::setPosition(std::int64_t positionUs) {
    m_positionUs = positionUs;
    const QSignalBlocker blocker(m_seekBar);
    m_seekBar->setValue(static_cast<int>(positionUs / kMicrosecondsPerSliderStep));
    updateTimeLabel();
}

void PreviewPanel::setDuration(std::int64_t durationUs) {
    m_durationUs = durationUs;
    const QSignalBlocker blocker(m_seekBar);
    m_seekBar->setRange(0, static_cast<int>(durationUs / kMicrosecondsPerSliderStep));
    updateTimeLabel();
}

void PreviewPanel::updateTimeLabel() {
    constexpr int fps = TimelineEditor::kFramesPerSecond;
    m_timeLabel->setText(
        QStringLiteral("%1 / %2").arg(Timecode::format(m_positionUs, fps), Timecode::format(m_durationUs, fps)));
}

} // namespace clipforge
