#include "ui/PreviewPanel.h"

#include "core/Timecode.h"
#include "core/TimelineEditor.h"
#include "ui/FrameView.h"

#include <QAction>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QToolButton>
#include <QVBoxLayout>

namespace clipforge {

namespace {

// The seek bar works in milliseconds: QSlider is int-based and microseconds overflow it after ~35 minutes.
constexpr std::int64_t kMicrosecondsPerSliderStep = 1000;
constexpr int kTransportIconSize = 18;
constexpr int kPlayIconSize = 22;
// Index of the play/pause button among the transport buttons.
constexpr int kPlayButton = 2;

// A scrubber: a click anywhere on it jumps there (a plain slider only pages towards the click), then dragging
// carries on from that point.
class ScrubBar final : public QSlider {
public:
    using QSlider::QSlider;

protected:
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && maximum() > minimum()) {
            QStyleOptionSlider option;
            initStyleOption(&option);
            const QRect handle = style()->subControlRect(QStyle::CC_Slider, &option, QStyle::SC_SliderHandle, this);
            if (!handle.contains(event->position().toPoint())) {
                const int span = width() - handle.width();
                const int x = qRound(event->position().x()) - handle.width() / 2;
                setValue(QStyle::sliderValueFromPosition(minimum(), maximum(), x, span));
            }
        }
        QSlider::mousePressEvent(event);
    }
};

} // namespace

PreviewPanel::PreviewPanel(QWidget* parent)
    : QWidget(parent), m_title(new QLabel(this)), m_info(new QToolButton(this)), m_canvas(new FrameView(this)),
      m_seekBar(new ScrubBar(Qt::Horizontal, this)), m_timeLabel(new QLabel(this)) {
    m_title->setObjectName(QStringLiteral("previewTitle"));
    m_info->setObjectName(QStringLiteral("previewInfo"));
    m_info->setToolTip(tr("Editing dimensions: click to change the canvas size and background"));
    m_info->setFocusPolicy(Qt::NoFocus);
    m_info->setCursor(Qt::PointingHandCursor);
    connect(m_info, &QToolButton::clicked, this, &PreviewPanel::dimensionsRequested);
    m_timeLabel->setObjectName(QStringLiteral("timeDisplay"));
    m_timeLabel->setToolTip(tr("Playhead position / duration (hours:minutes:seconds;frames)"));
    m_seekBar->setRange(0, 0);
    m_seekBar->setFocusPolicy(Qt::NoFocus);
    m_seekBar->setObjectName(QStringLiteral("scrubber"));
    m_seekBar->setToolTip(tr("Scrubber: click or drag to move through the video"));

    auto* header = new QWidget(this);
    header->setObjectName(QStringLiteral("previewHeader"));
    header->setAttribute(Qt::WA_StyledBackground);
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(12, 6, 12, 6);
    headerLayout->addWidget(m_title);
    headerLayout->addStretch();
    headerLayout->addWidget(m_info);

    auto* transport = new QWidget(this);
    transport->setObjectName(QStringLiteral("transport"));
    transport->setAttribute(Qt::WA_StyledBackground);
    auto* controls = new QHBoxLayout(transport);
    controls->setContentsMargins(12, 4, 12, 6);
    controls->setSpacing(6);
    controls->addStretch();
    for (int index = 0; index < 5; ++index) {
        auto* button = new QToolButton(transport);
        const bool play = index == kPlayButton;
        button->setObjectName(play ? QStringLiteral("playButton") : QStringLiteral("transportButton"));
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        const int size = play ? kPlayIconSize : kTransportIconSize;
        button->setIconSize(QSize(size, size));
        button->setFixedSize(play ? QSize(40, 40) : QSize(30, 30));
        m_transportButtons.append(button);
        controls->addWidget(button);
    }
    controls->addStretch();
    controls->addWidget(m_timeLabel);

    auto* seekRow = new QWidget(this);
    seekRow->setObjectName(QStringLiteral("transport"));
    seekRow->setAttribute(Qt::WA_StyledBackground);
    auto* seekLayout = new QHBoxLayout(seekRow);
    seekLayout->setContentsMargins(12, 8, 12, 0);
    seekLayout->addWidget(m_seekBar);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(header);
    layout->addWidget(m_canvas, 1);
    layout->addWidget(seekRow);
    layout->addWidget(transport);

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

void PreviewPanel::setTitle(const QString& title, const QString& info) {
    m_title->setText(title);
    m_info->setText(info);
}

void PreviewPanel::updateTimeLabel() {
    constexpr int fps = TimelineEditor::kFramesPerSecond;
    m_timeLabel->setText(
        QStringLiteral("%1 / %2").arg(Timecode::format(m_positionUs, fps), Timecode::format(m_durationUs, fps)));
}

} // namespace clipforge
