#include "ui/PreviewPanel.h"

#include "core/Timecode.h"
#include "core/TimelineEditor.h"
#include "ui/FrameView.h"

#include <QAction>
#include <QCloseEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QScreen>
#include <QTimer>
#include <functional>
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

// The full screen window: black, the canvas in the middle; Esc, a double-click or closing it leaves full screen.
class FullScreenWindow final : public QWidget {
public:
    explicit FullScreenWindow(std::function<void()> leave) : m_leave(std::move(leave)) {
        setWindowTitle(QObject::tr("SillyClipforge preview"));
        setAutoFillBackground(true);
        QPalette black = palette();
        black.setColor(QPalette::Window, Qt::black);
        setPalette(black);
        setFocusPolicy(Qt::StrongFocus);
    }

protected:
    void keyPressEvent(QKeyEvent* event) override {
        if (event->key() == Qt::Key_Escape) {
            m_leave();
            return;
        }
        QWidget::keyPressEvent(event);
    }
    void mouseDoubleClickEvent(QMouseEvent*) override { m_leave(); }
    void closeEvent(QCloseEvent* event) override {
        event->ignore();
        m_leave();
    }

private:
    std::function<void()> m_leave;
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
    m_fullScreenButton = new QToolButton(header);
    m_fullScreenButton->setObjectName(QStringLiteral("previewInfo"));
    m_fullScreenButton->setFocusPolicy(Qt::NoFocus);
    m_fullScreenButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_fullScreenButton->setIconSize(QSize(16, 16));
    m_fullScreenButton->hide();
    headerLayout->addWidget(m_fullScreenButton);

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

    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);
    m_layout->addWidget(header);
    m_layout->addWidget(m_canvas, 1);
    m_layout->addWidget(seekRow);
    m_layout->addWidget(transport);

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

PreviewPanel::~PreviewPanel() {
    // The full screen window has no parent; the canvas comes home before it goes.
    if (m_fullScreenWindow != nullptr) {
        if (m_fullScreen) {
            m_fullScreenWindow->layout()->removeWidget(m_canvas);
            m_canvas->setParent(this);
        }
        delete m_fullScreenWindow;
    }
}

void PreviewPanel::setFullScreenAction(QAction* action) {
    m_fullScreenButton->setDefaultAction(action);
    m_fullScreenButton->show();
}

void PreviewPanel::setFullScreen(bool on) {
    if (on == m_fullScreen) {
        return;
    }
    m_fullScreen = on;
    if (on) {
        if (m_fullScreenWindow == nullptr) {
            m_fullScreenWindow = new FullScreenWindow([this] { setFullScreen(false); });
            auto* layout = new QVBoxLayout(m_fullScreenWindow);
            layout->setContentsMargins(0, 0, 0, 0);
        }
        // The main window's keys (Space, arrows, Alt+Enter...) work in full screen too.
        for (QAction* action : window()->actions()) {
            if (!m_fullScreenWindow->actions().contains(action)) {
                m_fullScreenWindow->addAction(action);
            }
        }
        m_layout->removeWidget(m_canvas);
        m_fullScreenWindow->layout()->addWidget(m_canvas);
        // On the screen the editor is on.
        if (QScreen* screen = window()->screen()) {
            m_fullScreenWindow->setGeometry(screen->geometry());
        }
        m_fullScreenWindow->showFullScreen();
        m_fullScreenWindow->raise();
        m_fullScreenWindow->activateWindow();
        m_fullScreenWindow->setFocus();
    } else {
        m_fullScreenWindow->layout()->removeWidget(m_canvas);
        m_layout->insertWidget(1, m_canvas, 1);
        m_canvas->show();
        m_fullScreenWindow->hide();
        window()->activateWindow();
    }
    emit fullScreenChanged(on);
}

void PreviewPanel::updateTimeLabel() {
    constexpr int fps = TimelineEditor::kFramesPerSecond;
    m_timeLabel->setText(
        QStringLiteral("%1 / %2").arg(Timecode::format(m_positionUs, fps), Timecode::format(m_durationUs, fps)));
}

} // namespace clipforge
