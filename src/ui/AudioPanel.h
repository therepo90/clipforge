#pragma once

#include "ui/Icons.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QSlider;
class QToolButton;

namespace clipforge {

class TimelineEditor;

// The Audio tab, as in the reference editor: Volume up / Volume down / Fade in / Fade out / Silence on the playhead
// selection or the selected clips, Remove all audio points, Enable volume leveling and Enable noise removal for the
// selected clips, and Export audio as. While the tab is shown the timeline edits volume lines (audio points).
class AudioPanel final : public QWidget {
    Q_OBJECT

public:
    explicit AudioPanel(TimelineEditor& editor, QWidget* parent = nullptr);

signals:
    void exportAudioRequested();

private:
    // Enables what applies to the current selection and shows the selected clips' enhancements.
    void refresh();
    QToolButton* actionButton(const QString& text, IconKind icon, const QString& toolTip);

    TimelineEditor& m_editor;
    QLabel* m_target = nullptr;
    QList<QToolButton*> m_edits;
    QToolButton* m_removePoints = nullptr;
    QCheckBox* m_leveling = nullptr;
    QComboBox* m_levelingStrength = nullptr;
    QCheckBox* m_noise = nullptr;
    QSlider* m_sensitivity = nullptr;
    bool m_updating = false;
};

} // namespace clipforge
