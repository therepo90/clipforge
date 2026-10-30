#pragma once

#include "media/MediaModels.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QSpinBox;
class QLineEdit;

namespace clipforge {

// The Production Wizard's essentials: a preset, the production name and the folder; Finish produces.
class ProduceDialog final : public QDialog {
    Q_OBJECT

public:
    // The production is named after the project and goes to the Clipforge folder unless changed.
    // canvas is the editing dimensions (named in the presets; the custom size starts from it).
    ProduceDialog(const QString& projectName, QSize canvas, QWidget* parent = nullptr);

    QString outputPath() const;
    ProducePreset preset() const;
    // The frame size for the Custom preset.
    QSize customSize() const;

private:
    QComboBox* m_preset = nullptr;
    QWidget* m_customRow = nullptr;
    QSpinBox* m_width = nullptr;
    QSpinBox* m_height = nullptr;
    QCheckBox* m_keepAspect = nullptr;
    QSize m_canvas;
    QLineEdit* m_name = nullptr;
    QLineEdit* m_folder = nullptr;
};

} // namespace clipforge
