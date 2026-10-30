#pragma once

#include <QColor>
#include <QDialog>
#include <QSize>

class QCheckBox;
class QComboBox;
class QSpinBox;
class QToolButton;

namespace clipforge {

// Editing dimensions, as in the reference editor: a preset (Recording dimensions = the first video's size, HD sizes,
// vertical, square...) or a width and height of one's own with Keep aspect ratio, and the canvas background colour.
class EditingDimensionsDialog final : public QDialog {
    Q_OBJECT

public:
    // recording is the first video's size (empty when the timeline has no video: that preset is then disabled).
    EditingDimensionsDialog(QSize current, const QColor& background, QSize recording, QWidget* parent = nullptr);

    QSize dimensions() const;
    QColor background() const { return m_background; }

private:
    // Picks the preset that matches the width and height (or Custom).
    void syncPreset();
    void showBackground();

    QComboBox* m_preset = nullptr;
    QSpinBox* m_width = nullptr;
    QSpinBox* m_height = nullptr;
    QCheckBox* m_keepAspect = nullptr;
    QToolButton* m_colorButton = nullptr;
    QSize m_recording;
    // The shape Keep aspect ratio holds.
    QSize m_shape;
    QColor m_background;
    bool m_updating = false;
};

} // namespace clipforge
