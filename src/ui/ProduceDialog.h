#pragma once

#include "media/MediaModels.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QSpinBox;
class QLineEdit;

namespace clipforge {

// The Production Wizard's essentials: a preset, the video and audio quality, the frame rate, the production name and
// the folder; Finish produces.
class ProduceDialog final : public QDialog {
    Q_OBJECT

public:
    // The production is named after the project and goes to the SillyClipforge folder unless changed.
    // canvas is the editing dimensions (named in the presets; the custom size starts from it).
    ProduceDialog(const QString& projectName, QSize canvas, QWidget* parent = nullptr);

    QString outputPath() const;
    ProducePreset preset() const;
    // The frame size for the Custom preset.
    QSize customSize() const;
    // Puts the chosen video bit rate (Automatic keeps the preset's), frame rate and audio bit rate into settings.
    void applyQuality(ExportSettings& settings) const;

private:
    // The Automatic entry names the bit rate the preset would use.
    void updateAutomaticQuality();

    QComboBox* m_preset = nullptr;
    QWidget* m_customRow = nullptr;
    QSpinBox* m_width = nullptr;
    QSpinBox* m_height = nullptr;
    QCheckBox* m_keepAspect = nullptr;
    QSize m_canvas;
    QLineEdit* m_name = nullptr;
    QLineEdit* m_folder = nullptr;
    QComboBox* m_videoQuality = nullptr;
    QComboBox* m_frameRate = nullptr;
    QComboBox* m_audioQuality = nullptr;
};

} // namespace clipforge
