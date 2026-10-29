#include "ui/TimelinePanel.h"

#include "core/Timecode.h"
#include "core/TimelineEditor.h"
#include "ui/Icons.h"
#include "ui/TimelineView.h"

#include <QAction>
#include <QHBoxLayout>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace clipforge {

namespace {

// The zoom slider is logarithmic: equal slider steps multiply the scale by the same factor.
constexpr double kMinPixelsPerSecond = 1.0;
// At the maximum one editing frame is 10 px wide.
constexpr double kMaxPixelsPerSecond = 10.0 * TimelineEditor::kFramesPerSecond;
constexpr double kDefaultPixelsPerSecond = 12.0;
constexpr int kSliderSteps = 1000;
// One zoom step (key or wheel notch) multiplies the scale by this.
constexpr double kZoomStepFactor = 1.25;
// Zoom to fit shows at least this much time, so a short project does not fill the view.
constexpr std::int64_t kMinFitUs = 10 * Timecode::kMicrosecondsPerSecond;

int sliderValueFor(double pixelsPerSecond) {
    const double fraction = std::log(pixelsPerSecond / kMinPixelsPerSecond) / std::log(kMaxPixelsPerSecond / kMinPixelsPerSecond);
    return static_cast<int>(std::lround(fraction * kSliderSteps));
}

double pixelsPerSecondFor(int sliderValue) {
    return kMinPixelsPerSecond * std::pow(kMaxPixelsPerSecond / kMinPixelsPerSecond,
                                          static_cast<double>(sliderValue) / kSliderSteps);
}

} // namespace

TimelinePanel::TimelinePanel(TimelineEditor& editor, QWidget* parent)
    : QWidget(parent), m_editor(editor), m_view(new TimelineView(editor)), m_zoom(new QSlider(Qt::Horizontal, this)),
      m_horizontalScroll(new QScrollBar(Qt::Horizontal, this)), m_verticalScroll(new QScrollBar(Qt::Vertical, this)) {
    m_zoom->setRange(0, kSliderSteps);
    m_zoom->setFixedWidth(150);
    m_zoom->setToolTip(tr("Timeline zoom (Ctrl+Plus / Ctrl+Minus, Ctrl+mouse wheel)"));
    m_zoom->setFocusPolicy(Qt::NoFocus);

    const auto zoomButton = [this](IconKind icon, const QString& toolTip, auto handler) {
        auto* button = new QToolButton(this);
        button->setObjectName(QStringLiteral("editButton"));
        button->setIcon(Icons::icon(icon));
        button->setIconSize(QSize(16, 16));
        button->setToolTip(toolTip);
        button->setFocusPolicy(Qt::NoFocus);
        connect(button, &QToolButton::clicked, this, handler);
        return button;
    };

    auto* toolbarWidget = new QWidget(this);
    toolbarWidget->setObjectName(QStringLiteral("timelineToolbar"));
    toolbarWidget->setAttribute(Qt::WA_StyledBackground);
    auto* toolbar = new QHBoxLayout(toolbarWidget);
    toolbar->setContentsMargins(10, 4, 10, 4);
    toolbar->setSpacing(4);
    toolbar->addWidget(zoomButton(IconKind::ZoomOut, tr("Zoom out (Ctrl+Minus)"), [this] { zoomOut(); }));
    toolbar->addWidget(m_zoom);
    toolbar->addWidget(zoomButton(IconKind::ZoomIn, tr("Zoom in (Ctrl+Plus)"), [this] { zoomIn(); }));
    toolbar->addSpacing(18);
    for (int index = 0; index < 6; ++index) {
        auto* button = new QToolButton(this);
        button->setObjectName(QStringLiteral("editButton"));
        button->setIconSize(QSize(18, 18));
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setFocusPolicy(Qt::NoFocus);
        m_editButtons.append(button);
        toolbar->addWidget(button);
        if (index == 1) {
            toolbar->addSpacing(18);
        }
    }
    toolbar->addSpacing(18);
    m_snapButton = new QToolButton(this);
    m_snapButton->setObjectName(QStringLiteral("editButton"));
    m_snapButton->setIconSize(QSize(18, 18));
    m_snapButton->setFocusPolicy(Qt::NoFocus);
    toolbar->addWidget(m_snapButton);
    toolbar->addStretch();

    // The view scrolls its tracks itself, under a ruler that never scrolls away (the playhead handles stay in reach).
    m_view->setParent(this);
    m_horizontalScroll->setFocusPolicy(Qt::NoFocus);
    m_verticalScroll->setFocusPolicy(Qt::NoFocus);
    auto* tracks = new QHBoxLayout;
    tracks->setContentsMargins(0, 0, 0, 0);
    tracks->setSpacing(0);
    tracks->addWidget(m_view, 1);
    tracks->addWidget(m_verticalScroll);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(toolbarWidget);
    layout->addLayout(tracks, 1);
    layout->addWidget(m_horizontalScroll);

    // The bar's top is the top track; the view counts from the bottom track.
    const auto syncVertical = [this] {
        const QSignalBlocker blocker(m_verticalScroll);
        const int maximum = m_view->maxScrollY();
        m_verticalScroll->setRange(0, maximum);
        m_verticalScroll->setPageStep(std::max(m_view->height(), 1));
        m_verticalScroll->setValue(maximum - m_view->scrollY());
        m_verticalScroll->setVisible(maximum > 0);
    };
    connect(m_view, &TimelineView::verticalRangeChanged, this, syncVertical);
    connect(m_verticalScroll, &QScrollBar::valueChanged, this,
            [this](int value) { m_view->setScrollY(m_view->maxScrollY() - value); });
    connect(m_view, &TimelineView::verticalScrollRequested, this, [this, syncVertical](int pixels) {
        m_view->setScrollY(m_view->scrollY() + pixels);
        syncVertical();
    });

    connect(m_zoom, &QSlider::valueChanged, this, [this](int value) {
        const std::int64_t anchor = m_editor.playheadUs();
        const int anchorOffset = m_view->contentX(anchor) - m_horizontalScroll->value();
        m_view->setPixelsPerSecond(pixelsPerSecondFor(value));
        // Zooming keeps the playhead where it was on screen.
        m_horizontalScroll->setValue(m_view->contentX(anchor) - anchorOffset);
    });
    connect(m_horizontalScroll, &QScrollBar::valueChanged, m_view, &TimelineView::setScrollX);
    connect(m_view, &TimelineView::contentWidthChanged, this, &TimelinePanel::updateScrollRange);
    connect(m_view, &TimelineView::zoomRequested, this, &TimelinePanel::zoomBy);
    connect(m_view, &TimelineView::scrollRequested, this,
            [this](int pixels) { m_horizontalScroll->setValue(m_horizontalScroll->value() + pixels); });

    setPixelsPerSecond(kDefaultPixelsPerSecond);
}

void TimelinePanel::setEditActions(QAction* undo, QAction* redo, QAction* cut, QAction* split, QAction* copy,
                                   QAction* paste) {
    const QList<QAction*> actions{undo, redo, cut, split, copy, paste};
    for (int index = 0; index < actions.size(); ++index) {
        m_editButtons[index]->setDefaultAction(actions[index]);
    }
}

void TimelinePanel::setSnapAction(QAction* snapping) { m_snapButton->setDefaultAction(snapping); }

void TimelinePanel::setClipMenuActions(const QList<QAction*>& actions) { m_view->setClipMenuActions(actions); }

void TimelinePanel::zoomIn() { zoomBy(1); }

void TimelinePanel::zoomOut() { zoomBy(-1); }

void TimelinePanel::zoomBy(int steps) {
    setPixelsPerSecond(m_view->pixelsPerSecond() * std::pow(kZoomStepFactor, steps));
}

void TimelinePanel::zoomToFit() {
    const std::int64_t shown = std::max(m_editor.timeline().durationUs(), kMinFitUs);
    setPixelsPerSecond(m_view->visibleContentWidth() / (static_cast<double>(shown) / Timecode::kMicrosecondsPerSecond));
    m_horizontalScroll->setValue(0);
}

void TimelinePanel::zoomToMax() { setPixelsPerSecond(kMaxPixelsPerSecond); }

void TimelinePanel::zoomToRange(TimeRange range) {
    if (range.isEmpty()) {
        return;
    }
    setPixelsPerSecond(m_view->visibleContentWidth() /
                       (static_cast<double>(range.durationUs()) / Timecode::kMicrosecondsPerSecond));
    m_horizontalScroll->setValue(m_view->contentX(range.startUs));
}

void TimelinePanel::ensureVisible(std::int64_t positionUs) {
    const int x = m_view->contentX(positionUs);
    const int visible = m_view->visibleContentWidth();
    if (x < m_horizontalScroll->value() || x > m_horizontalScroll->value() + visible) {
        // Page forward like the reference editor: the playhead continues from the left edge.
        m_horizontalScroll->setValue(x - visible / 10);
    }
}

void TimelinePanel::setPixelsPerSecond(double pixelsPerSecond) {
    const double clamped = std::clamp(pixelsPerSecond, kMinPixelsPerSecond, kMaxPixelsPerSecond);
    {
        const QSignalBlocker blocker(m_zoom);
        m_zoom->setValue(sliderValueFor(clamped));
    }
    const std::int64_t anchor = m_editor.playheadUs();
    const int anchorOffset = m_view->contentX(anchor) - m_horizontalScroll->value();
    m_view->setPixelsPerSecond(clamped);
    m_horizontalScroll->setValue(m_view->contentX(anchor) - anchorOffset);
}

void TimelinePanel::updateScrollRange() {
    const int visible = m_view->visibleContentWidth();
    m_horizontalScroll->setRange(0, std::max(m_view->contentWidth() - visible, 0));
    m_horizontalScroll->setPageStep(std::max(visible, 1));
}

} // namespace clipforge
