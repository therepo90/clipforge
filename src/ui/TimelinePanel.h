#pragma once

#include "core/TimelineModels.h"

#include <QWidget>

class QScrollBar;
class QSlider;
class QToolButton;

namespace clipforge {

class TimelineEditor;
class TimelineView;

// The timeline with its edit toolbar, the zoom slider and the horizontal scroll bar.
class TimelinePanel final : public QWidget {
    Q_OBJECT

public:
    explicit TimelinePanel(TimelineEditor& editor, QWidget* parent = nullptr);

    TimelineView* view() const { return m_view; }

    // Toolbar buttons trigger these window actions, so menus, keys and buttons share one behaviour.
    void setEditActions(QAction* undo, QAction* redo, QAction* cut, QAction* split, QAction* copy, QAction* paste);
    // The magnet button on the toolbar.
    void setSnapAction(QAction* snapping);
    // What right-clicking a clip offers; nullptr entries become separators.
    void setClipMenuActions(const QList<QAction*>& actions);

    void zoomIn();
    void zoomOut();
    void zoomBy(int steps);
    void zoomToFit();
    void zoomToMax();
    void zoomToRange(TimeRange range);
    // Scrolls so the position is on screen (used while playing).
    void ensureVisible(std::int64_t positionUs);

private:
    void setPixelsPerSecond(double pixelsPerSecond);
    void updateScrollRange();

    TimelineEditor& m_editor;
    TimelineView* m_view = nullptr;
    QSlider* m_zoom = nullptr;
    QScrollBar* m_horizontalScroll = nullptr;
    QScrollBar* m_verticalScroll = nullptr;
    QList<QToolButton*> m_editButtons;
    QToolButton* m_snapButton = nullptr;
};

} // namespace clipforge
