#pragma once

#include "core/TimelineModels.h"

#include <QWidget>

#include <functional>

class QCheckBox;
class QDoubleSpinBox;
class QFontComboBox;
class QFormLayout;
class QLabel;
class QPlainTextEdit;
class QSlider;
class QSpinBox;
class QTimer;
class QToolButton;

namespace clipforge {

class ColorButton;
class TimelineEditor;

// The Callouts task tab: a gallery of the tools (text, shapes, arrow, highlight, spotlight, blur) that adds one at
// the playhead, and the properties of the selected callout. Position and size are also edited on the preview.
class CalloutsPanel final : public QWidget {
    Q_OBJECT

public:
    explicit CalloutsPanel(TimelineEditor& editor, QWidget* parent = nullptr);

    // What key C does: a text callout.
    void addCallout();
    void addCallout(CalloutShape shape);

private:
    void onEditorChanged();
    // The one selected callout, or nullptr.
    const Clip* selectedCallout() const;
    void showProperties(const Clip& callout);
    // Applies a change to the selected callout's look as one undo step.
    void changeStyle(const std::function<void(CalloutStyle&)>& change);

    TimelineEditor& m_editor;
    QWidget* m_properties = nullptr;
    QLabel* m_hint = nullptr;
    QLabel* m_title = nullptr;
    QWidget* m_textGroup = nullptr;
    QPlainTextEdit* m_text = nullptr;
    QTimer* m_textCommit = nullptr;
    QFontComboBox* m_font = nullptr;
    QSpinBox* m_fontSize = nullptr;
    QToolButton* m_bold = nullptr;
    QToolButton* m_italic = nullptr;
    ColorButton* m_textColor = nullptr;
    ColorButton* m_fillColor = nullptr;
    ColorButton* m_borderColor = nullptr;
    QSlider* m_borderWidth = nullptr;
    QSlider* m_strength = nullptr;
    // Holds the property rows; rows a tool does not use are hidden.
    QFormLayout* m_form = nullptr;
    // One click colour sets, and the reference editor's shadow and glossy fill.
    QWidget* m_themes = nullptr;
    QCheckBox* m_shadow = nullptr;
    QCheckBox* m_gradient = nullptr;
    QDoubleSpinBox* m_fadeIn = nullptr;
    QDoubleSpinBox* m_fadeOut = nullptr;
    ClipId m_shown = 0;
    bool m_updating = false;
};

} // namespace clipforge
